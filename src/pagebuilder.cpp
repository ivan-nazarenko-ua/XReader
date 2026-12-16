#include "pagebuilder.h"

#include <QRegularExpression>
#include <QUrl>

namespace {

// Replaces comments, strings and URLs with spaces, keeping all offsets, so that
// the structure can be searched without hitting braces inside them.
QString maskCss(const QString &css)
{
    static const QRegularExpression re(
        QString::fromLatin1(
            R"re(/\*.*?(?:\*/|$)|"(?:[^"\\\n]|\\.)*"|'(?:[^'\\\n]|\\.)*'|url\([^)"']*\))re"),
        QRegularExpression::DotMatchesEverythingOption);
    QString masked = css;
    for (auto it = re.globalMatch(css); it.hasNext();) {
        const auto match = it.next();
        for (qsizetype i = match.capturedStart(); i < match.capturedEnd(); ++i)
            masked[i] = u' ';
    }
    return masked;
}

struct Rule
{
    qsizetype bodyStart;
    qsizetype bodyEnd;
};

// Finds top-level rules; nested ones (@media and so on) are skipped.
QList<Rule> findRules(const QString &masked, const QString &selector)
{
    QList<Rule> rules;
    qsizetype preludeStart = 0;
    qsizetype bodyStart = 0;
    bool matches = false;
    int depth = 0;
    for (qsizetype i = 0; i < masked.size(); ++i) {
        const QChar c = masked.at(i);
        if (c == u'{') {
            if (depth++ == 0) {
                matches = masked.mid(preludeStart, i - preludeStart).simplified() == selector;
                bodyStart = i + 1;
            }
        } else if (c == u'}' && depth > 0) {
            if (--depth == 0) {
                if (matches)
                    rules.append({bodyStart, i});
                preludeStart = i + 1;
            }
        } else if (c == u';' && depth == 0) {
            preludeStart = i + 1; // end of @import, @charset
        }
    }
    return rules;
}

} // namespace

QString PageBuilder::setCssProperty(const QString &css, const QString &selector,
                                    const QString &property, const QString &value)
{
    const QString masked = maskCss(css);
    const QList<Rule> rules = findRules(masked, selector);
    const QRegularExpression declaration(
        QStringLiteral("(?:^|;)\\s*%1\\s*:([^;]*)").arg(QRegularExpression::escape(property)),
        QRegularExpression::CaseInsensitiveOption);

    QString result = css;

    // The last declaration is the one that wins in the cascade.
    for (auto rule = rules.crbegin(); rule != rules.crend(); ++rule) {
        const QString body = masked.mid(rule->bodyStart, rule->bodyEnd - rule->bodyStart);
        QRegularExpressionMatch last;
        for (auto it = declaration.globalMatch(body); it.hasNext();)
            last = it.next();
        if (!last.hasMatch())
            continue;
        // Keep the line break before "}" if the final semicolon is missing.
        const qsizetype start = rule->bodyStart + last.capturedStart(1);
        qsizetype end = rule->bodyStart + last.capturedEnd(1);
        while (end > start && css.at(end - 1).isSpace())
            --end;
        return result.replace(start, end - start, u' ' + value);
    }

    if (!rules.isEmpty()) {
        const Rule &rule = rules.last();
        const QString body = masked.mid(rule.bodyStart, rule.bodyEnd - rule.bodyStart).trimmed();
        const QString separator = body.isEmpty() || body.endsWith(u';') ? QString()
                                                                        : QStringLiteral(";");
        return result.insert(rule.bodyEnd,
                             QStringLiteral("%1\t%2: %3;\n").arg(separator, property, value));
    }
    return result + QStringLiteral("\n%1 {\n\t%2: %3;\n}\n").arg(selector, property, value);
}

// "#rgb" or "#rrggbb" to "#rrggbbaa".
static QString withOpacity(const QString &color, int percent)
{
    QString result = color;
    if (color.size() == 4) {
        result = QStringLiteral("#");
        for (const QChar digit : color.mid(1))
            result += QString(2, digit);
    }
    return result + QStringLiteral("%1").arg(qRound(percent * 2.55), 2, 16, QLatin1Char('0'));
}

QString PageBuilder::applyProfile(const QString &source, const Profile &profile)
{
    const auto em = [](double size) { return QString::number(size, 'g', 4) + QStringLiteral("em"); };

    QString image = QStringLiteral("none");
    if (!profile.backgroundImage.isEmpty()) {
        const QByteArray path = QUrl::toPercentEncoding(profile.backgroundImage, "/", "'()");
        image = QStringLiteral("url('./%1')").arg(QString::fromLatin1(path));
        // The first background is the topmost one. A gradient has no size of its
        // own, so it covers the whole window whatever the size of the image is.
        if (profile.overlayEnabled) {
            image = QStringLiteral("linear-gradient(%1, %1), %2")
                        .arg(withOpacity(profile.overlayColor, profile.overlayOpacity), image);
        }
    }

    QString css = source;
    css = setCssProperty(css, "body", "background-image", image);
    css = setCssProperty(css, "body", "background-color", profile.backgroundColor);
    css = setCssProperty(css, "body", "color", profile.textColor);
    css = setCssProperty(css, "h1", "color", profile.headerColor);
    css = setCssProperty(css, ".quote", "color", profile.quoteColor);
    css = setCssProperty(css, ".highlight", "color", profile.highlightColor);
    css = setCssProperty(css, ".text-content", "font-size", em(profile.textFontSize));
    css = setCssProperty(css, "h1", "font-size", em(profile.headerFontSize));
    css = setCssProperty(css, ".quote", "font-size", em(profile.quoteFontSize));
    return css;
}

QString PageBuilder::buildPage(const QString &container, const QString &css, const ParsedText &text)
{
    // Everything is replaced in one pass: a book that mentions "%CSS%" must not
    // be treated as a template. The title cannot contain markup.
    static const QRegularExpression placeholder(
        QStringLiteral("%HEADER%|%CSS%|%CONTENT%|<title\\b[^>]*>|</title>"));

    QString result;
    result.reserve(container.size() + css.size() + text.contentHtml.size() + 256);
    bool inTitle = false;
    qsizetype start = 0;
    for (auto it = placeholder.globalMatch(container); it.hasNext();) {
        const auto match = it.next();
        result += QStringView(container).mid(start, match.capturedStart() - start);
        start = match.capturedEnd();
        const QString token = match.captured();
        if (token == QLatin1String("%HEADER%")) {
            result += inTitle ? text.headerPlain : text.headerHtml;
        } else if (token == QLatin1String("%CSS%")) {
            result += css;
        } else if (token == QLatin1String("%CONTENT%")) {
            result += text.contentHtml;
        } else {
            inTitle = !token.startsWith(QLatin1String("</"));
            result += token;
        }
    }
    result += QStringView(container).mid(start);
    return result;
}
