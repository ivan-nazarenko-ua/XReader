#include "textparser.h"

#include <QRegularExpression>
#include <QSet>
#include <QStringDecoder>
#include <QStringList>

#include <windows.h>

namespace {

const QString QuoteOpen = QStringLiteral("<div class=\"quote\">\n");
const QString QuoteClose = QStringLiteral("</div>\n");

// Tags that are dropped wherever they appear.
const QSet<QString> &commonTags()
{
    static const QSet<QString> tags{
        "a", "b", "i", "u", "s", "p", "q", "br", "hr", "wbr", "img", "em", "strong", "small", "big",
        "sub", "sup", "tt", "pre", "font", "center", "strike", "del", "ins", "div", "span", "h1",
        "h2", "h3", "h4", "h5", "h6", "ul", "ol", "li", "dl", "dt", "dd", "table", "thead", "tbody",
        "tfoot", "tr", "td", "th", "col", "colgroup", "caption", "blockquote", "html", "head",
        "body", "meta", "link", "base", "script", "style", "noscript", "iframe", "svg", "nobr",
        "abbr", "acronym", "cite", "kbd", "samp", "var", "dfn", "bdi", "bdo", "ruby", "rt", "rp",
        "input", "textarea", "param", "embed", "basefont"};
    return tags;
}

// Tags that are also ordinary words an author may put in angle brackets
// ("<menu>", "<time>"). They count as tags only with attributes or when both
// <x> and </x> occur in the text.
const QSet<QString> &wordTags()
{
    static const QSet<QString> tags{
        "address", "area", "article", "aside", "audio", "button", "canvas", "code", "data",
        "datalist", "details", "dialog", "dir", "fieldset", "figcaption", "figure", "footer",
        "form", "frame", "frameset", "header", "hgroup", "label", "legend", "main", "map", "mark",
        "marquee", "menu", "meter", "nav", "object", "optgroup", "option", "output", "picture",
        "progress", "search", "section", "select", "slot", "source", "summary", "template", "time",
        "title", "track", "video", "applet"};
    return tags;
}

const QRegularExpression &tagExpression()
{
    // Attributes need a value, except for a few well-known boolean ones.
    // Otherwise "<a wise man>" would be taken for a tag.
    static const QRegularExpression re(
        QString::fromLatin1(
            R"re(<(/?)([a-z][a-z0-9]*)((?:\s+(?:)re"
            R"re([a-z_:][-\w:.]*\s*=\s*(?:"[^"]*"|'[^']*'|[^\s"'<>=`]+))re"
            R"re(|(?:checked|disabled|hidden|selected|readonly|nowrap|noshade|compact|async|defer)\b)re"
            R"re())*)\s*/?>)re"),
        QRegularExpression::CaseInsensitiveOption);
    return re;
}

QString escapeHtml(const QString &text)
{
    static const QRegularExpression entity(
        QStringLiteral("&(?:#[0-9]{1,7}|#[xX][0-9a-fA-F]{1,6}|[a-zA-Z][a-zA-Z0-9]{1,31});"));
    QString result;
    result.reserve(text.size() + text.size() / 16);
    for (qsizetype i = 0; i < text.size(); ++i) {
        const QChar c = text.at(i);
        if (c == u'<') {
            result += QLatin1String("&lt;");
        } else if (c == u'>') {
            result += QLatin1String("&gt;");
        } else if (c == u'&'
                   && !entity.match(text, i, QRegularExpression::NormalMatch,
                                    QRegularExpression::AnchorAtOffsetMatchOption).hasMatch()) {
            result += QLatin1String("&amp;");
        } else {
            result += c;
        }
    }
    return result;
}

bool hasText(const QString &line)
{
    for (const QChar c : line) {
        // Surrogates: letters of rare scripts.
        if (c.isLetterOrNumber() || c.isSurrogate())
            return true;
    }
    return false;
}

// Converts lines to HTML. Highlight and quote markers are counted through the
// whole document, so their state outlives a single line. HTML does not allow
// an inline element to span paragraphs, therefore an open highlight is closed
// at the end of every block and reopened in the next one.
class Converter
{
public:
    explicit Converter(bool firstLineAsHeader)
        : m_firstLineAsHeader(firstLineAsHeader)
    {
    }

    ParsedText run(const QString &text, const QString &fallbackHeader)
    {
        const QStringList lines = text.split(u'\n');
        for (const QString &line : lines)
            processLine(line.trimmed());
        if (m_quote)
            m_content += QuoteClose;
        m_result.contentHtml = m_content;
        if (!m_toc.isEmpty())
            m_result.tocHtml = QLatin1String("<ul class=\"toc\">\n") + m_toc + QLatin1String("</ul>\n");
        if (!m_headerFound) {
            m_result.headerPlain = fallbackHeader.toHtmlEscaped();
            m_result.headerHtml = m_result.headerPlain;
        }
        return m_result;
    }

private:
    void processLine(const QString &line)
    {
        qsizetype hashes = 0;
        while (hashes < line.size() && line.at(hashes) == u'#')
            ++hashes;

        const bool isHeader = !m_headerFound
                              && (m_firstLineAsHeader ? hasText(line) : hashes == 1);
        if (hashes == 0 && !isHeader) {
            processParagraph(line);
            return;
        }

        QString plain;
        const QString html = processHeading(line.mid(hashes).trimmed(), plain);
        if (isHeader) {
            m_headerFound = true;
            m_result.headerPlain = plain;
            // The first line may be highlighted as a whole only to look like a title.
            m_result.headerHtml = m_firstLineAsHeader && html == highlighted(plain) ? plain : html;
        } else {
            addHeading(html, plain);
        }
    }

    void addHeading(const QString &html, const QString &plain)
    {
        ++m_blocks;
        // There is nothing to click in a link to an empty heading.
        if (plain.isEmpty()) {
            m_content += QLatin1String("<h2>") + html + QLatin1String("</h2>\n");
            return;
        }
        const QString id = QStringLiteral("heading-") + QString::number(++m_headings);
        m_content += QLatin1String("<h2 id=\"") + id + QLatin1String("\">") + html
                     + QLatin1String("</h2>\n");
        m_toc += QLatin1String("<li><a href=\"#") + id + QLatin1String("\">") + plain
                 + QLatin1String("</a></li>\n");
    }

    static QString highlighted(const QString &html)
    {
        return QLatin1String("<span class=\"highlight\">") + html + QLatin1String("</span>");
    }

    // A heading cannot contain a quote block: the markers are removed, but they
    // still switch the state, starting from the heading itself.
    QString processHeading(const QString &line, QString &plain)
    {
        QString html;
        const bool quoteBefore = m_quote;
        forEachSegment(line, [&](const QString &segment) {
            html += renderInline(segment, &plain);
        });
        if (m_quote != quoteBefore)
            m_content += m_quote ? QuoteOpen : QuoteClose;
        plain = plain.trimmed();
        return html.trimmed();
    }

    void processParagraph(const QString &line)
    {
        bool quote = m_quote;
        forEachSegment(line, [&](const QString &segment) {
            if (m_quote != quote) {
                quote = m_quote;
                m_content += quote ? QuoteOpen : QuoteClose;
            }
            const bool wholeLine = segment.size() == line.size();
            const QString html = renderInline(segment.trimmed(), nullptr);
            // Blank lines and empty text around quote markers need no paragraph.
            if (!html.isEmpty()) {
                m_content += QLatin1String("<p>") + html + QLatin1String("</p>\n");
                ++m_blocks;
            } else if (wholeLine) {
                m_result.blankBlocks.append(m_blocks++);
            }
        });
    }

    // Splits by runs of exactly three quotes, toggling m_quote between segments.
    template<typename Callback>
    void forEachSegment(const QString &line, Callback callback)
    {
        static const QRegularExpression marker(QStringLiteral("(?<!')'''(?!')"));
        qsizetype start = 0;
        for (auto it = marker.globalMatch(line); it.hasNext();) {
            const auto match = it.next();
            callback(line.mid(start, match.capturedStart() - start));
            m_quote = !m_quote;
            start = match.capturedEnd();
        }
        callback(line.mid(start));
    }

    // Splits by runs of exactly two asterisks. Longer runs such as "***" are
    // scene separators and stay as text.
    QString renderInline(const QString &text, QString *plain)
    {
        static const QRegularExpression marker(QStringLiteral("(?<!\\*)\\*\\*(?!\\*)"));
        QString html;
        const auto append = [&](const QString &part) {
            const QString escaped = escapeHtml(part);
            if (m_highlight && !part.trimmed().isEmpty())
                html += highlighted(escaped);
            else
                html += escaped;
            if (plain)
                *plain += escaped;
        };
        qsizetype start = 0;
        for (auto it = marker.globalMatch(text); it.hasNext();) {
            const auto match = it.next();
            append(text.mid(start, match.capturedStart() - start));
            m_highlight = !m_highlight;
            start = match.capturedEnd();
        }
        append(text.mid(start));
        return html;
    }

    const bool m_firstLineAsHeader;
    ParsedText m_result;
    QString m_content;
    QString m_toc;
    int m_headings = 0;
    int m_blocks = 0; // including the dropped blank ones
    bool m_headerFound = false;
    bool m_highlight = false;
    bool m_quote = false;
};

} // namespace

QString TextParser::decode(const QByteArray &data)
{
    if (data.isEmpty())
        return {};

    if (const auto encoding = QStringConverter::encodingForData(data)) {
        QStringDecoder decoder(*encoding);
        return decoder.decode(data);
    }

    QStringDecoder utf8(QStringDecoder::Utf8);
    const QString text = utf8.decode(data);
    if (!utf8.hasError())
        return text;

    // A few damaged bytes do not make a UTF-8 file a Windows-1251 one.
    qsizetype broken = 0;
    qsizetype valid = 0;
    for (const QChar c : text) {
        if (c == QChar::ReplacementCharacter)
            ++broken;
        else if (c.unicode() > 0x7f)
            ++valid;
    }
    if (broken * 20 < valid)
        return text;

    const int length = MultiByteToWideChar(1251, 0, data.constData(), int(data.size()), nullptr, 0);
    QString result(length, Qt::Uninitialized);
    MultiByteToWideChar(1251, 0, data.constData(), int(data.size()),
                        reinterpret_cast<wchar_t *>(result.data()), length);
    return result;
}

QString TextParser::stripTags(const QString &source)
{
    // Comments, declarations and code are markup together with their body.
    static const QRegularExpression invisible(
        QString::fromLatin1(R"re(<!--.*?-->|<!doctype\b[^>]*>|<\?xml\b[^>]*\?>)re"
                            R"re(|<(script|style)\b[^<>]*>.*?</\1\s*>)re"),
        QRegularExpression::CaseInsensitiveOption | QRegularExpression::DotMatchesEverythingOption);
    QString text = source;
    text.remove(invisible);

    QSet<QString> opened;
    QSet<QString> closed;
    for (auto it = tagExpression().globalMatch(text); it.hasNext();) {
        const auto match = it.next();
        (match.capturedLength(1) ? closed : opened).insert(match.captured(2).toLower());
    }

    QString result;
    result.reserve(text.size());
    qsizetype start = 0;
    for (auto it = tagExpression().globalMatch(text); it.hasNext();) {
        const auto match = it.next();
        const QString name = match.captured(2).toLower();
        const bool isTag = commonTags().contains(name)
                           || (wordTags().contains(name)
                               && (match.capturedLength(3)
                                   || (opened.contains(name) && closed.contains(name))));
        if (!isTag)
            continue;
        result += QStringView(text).mid(start, match.capturedStart() - start);
        start = match.capturedEnd();
    }
    result += QStringView(text).mid(start);
    return result;
}

ParsedText TextParser::parse(const QString &source, const QString &fallbackHeader,
                             bool firstLineAsHeader)
{
    QString text = stripTags(source);
    text.replace(QLatin1String("\r\n"), QLatin1String("\n"));
    text.replace(u'\r', u'\n');
    return Converter(firstLineAsHeader).run(text, fallbackHeader);
}
