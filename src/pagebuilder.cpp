#include "pagebuilder.h"

#include <QColor>
#include <QFile>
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

struct Declaration
{
    qsizetype start; // of the property name
    qsizetype valueStart;
    qsizetype valueEnd; // without the spaces before ";" or "}"
};

QList<Declaration> findDeclarations(const QString &css, const QString &masked,
                                    const QList<Rule> &rules, const QString &property)
{
    const QRegularExpression re(
        QStringLiteral("(?:^|;)\\s*(%1)\\s*:([^;]*)").arg(QRegularExpression::escape(property)),
        QRegularExpression::CaseInsensitiveOption);

    QList<Declaration> declarations;
    for (const Rule &rule : rules) {
        const QString body = masked.mid(rule.bodyStart, rule.bodyEnd - rule.bodyStart);
        for (auto it = re.globalMatch(body); it.hasNext();) {
            const auto match = it.next();
            Declaration found{rule.bodyStart + match.capturedStart(1),
                              rule.bodyStart + match.capturedStart(2),
                              rule.bodyStart + match.capturedEnd(2)};
            // Keep the line break before "}" if the final semicolon is missing.
            while (found.valueEnd > found.valueStart && css.at(found.valueEnd - 1).isSpace())
                --found.valueEnd;
            declarations.append(found);
        }
    }
    return declarations;
}

// Converts a CSS color to "#rrggbb", ignoring the opacity.
QString parseColor(const QString &value, const QString &fallback)
{
    static const QRegularExpression hex(
        QStringLiteral("\\A#(?:([0-9a-f]{3})[0-9a-f]?|([0-9a-f]{6})(?:[0-9a-f]{2})?)\\z"),
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression rgb(
        QStringLiteral("\\Argba?\\(\\s*(\\d{1,3})[\\s,]+(\\d{1,3})[\\s,]+(\\d{1,3})\\s*(?:[,/][^)]*)?\\)\\z"),
        QRegularExpression::CaseInsensitiveOption);

    QColor color;
    if (const auto match = hex.match(value); match.hasMatch())
        color = QColor::fromString(u'#' + match.captured(1) + match.captured(2));
    else if (const auto match = rgb.match(value); match.hasMatch())
        color = QColor(match.captured(1).toInt(), match.captured(2).toInt(), match.captured(3).toInt());
    else if (!value.startsWith(u'#'))
        color = QColor::fromString(value); // a name
    return color.isValid() && color.alpha() > 0 ? color.name() : fallback;
}

// Converts a CSS size to rem. parentSize is what "em" is relative to.
double parseSize(const QString &value, double parentSize, double fallback)
{
    static const QRegularExpression re(QStringLiteral("\\A(\\d*\\.?\\d+)(rem|em|px)\\z"),
                                       QRegularExpression::CaseInsensitiveOption);
    const auto match = re.match(value);
    if (!match.hasMatch())
        return fallback;
    double size = match.captured(1).toDouble();
    const QString unit = match.captured(2).toLower();
    if (unit == QLatin1String("em"))
        size *= parentSize;
    else if (unit == QLatin1String("px"))
        size /= 16.0; // the browser default
    // The settings window shows two decimals.
    return qBound(Profile::MinFontSize, qRound(size * 100) / 100.0, Profile::MaxFontSize);
}

} // namespace

QString PageBuilder::cssProperty(const QString &css, const QString &selector, const QString &property)
{
    const QString masked = maskCss(css);
    const QList<Declaration> declarations =
        findDeclarations(css, masked, findRules(masked, selector), property);
    if (declarations.isEmpty())
        return {};
    // Masked, because a comment may be next to the value.
    const Declaration &last = declarations.last();
    return masked.mid(last.valueStart, last.valueEnd - last.valueStart).trimmed();
}

Profile PageBuilder::defaultProfile(const QString &css)
{
    const auto color = [&css](const char *selector, const char *property, QString &field) {
        field = parseColor(cssProperty(css, QLatin1String(selector), QLatin1String(property)), field);
    };
    const auto size = [&css](const char *selector, double parentSize, double &field) {
        field = parseSize(cssProperty(css, QLatin1String(selector), QStringLiteral("font-size")),
                          parentSize, field);
    };

    Profile p;
    color("body", "background-color", p.backgroundColor);
    color("body", "color", p.textColor);
    color("h1", "color", p.headerColor);
    color(".quote", "color", p.quoteColor);
    color(".highlight", "color", p.highlightColor);
    size(".text-content", 1.0, p.textFontSize);
    size("h1", 1.0, p.headerFontSize);
    // These are inside .text-content.
    size("h2", p.textFontSize, p.subheaderFontSize);
    size(".quote", p.textFontSize, p.quoteFontSize);
    return p;
}

Profile PageBuilder::loadDefaultProfile(const QString &appDir)
{
    for (const QString &path : {appDir + QStringLiteral("/styles.css"), QStringLiteral(":/styles.css")}) {
        QFile file(path);
        if (file.open(QIODevice::ReadOnly))
            return defaultProfile(TextParser::decode(file.readAll()));
    }
    return {};
}

QString PageBuilder::setCssProperty(const QString &css, const QString &selector,
                                    const QString &property, const QString &value)
{
    const QString masked = maskCss(css);
    const QList<Rule> rules = findRules(masked, selector);
    const QList<Declaration> declarations = findDeclarations(css, masked, rules, property);

    QString result = css;
    if (!declarations.isEmpty()) {
        // The last declaration is the one that wins in the cascade.
        const Declaration &last = declarations.last();
        return result.replace(last.valueStart, last.valueEnd - last.valueStart, u' ' + value);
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

QString PageBuilder::removeCssProperty(const QString &css, const QString &selector,
                                       const QString &property)
{
    const QString masked = maskCss(css);
    const QList<Declaration> declarations =
        findDeclarations(css, masked, findRules(masked, selector), property);

    QString result = css;
    // From the end, so that the offsets of the remaining ones stay valid.
    for (auto it = declarations.crbegin(); it != declarations.crend(); ++it) {
        qsizetype start = it->start;
        while (start > 0 && css.at(start - 1).isSpace())
            --start;
        qsizetype end = it->valueEnd;
        while (end < masked.size() && masked.at(end).isSpace())
            ++end;
        end = end < masked.size() && masked.at(end) == u';' ? end + 1 : it->valueEnd;
        result.remove(start, end - start);
    }
    return result;
}

QString PageBuilder::setCssBorderColor(const QString &css, const QString &selector,
                                       const QString &property, const QString &color)
{
    const QString masked = maskCss(css);
    const QList<Declaration> declarations =
        findDeclarations(css, masked, findRules(masked, selector), property);
    if (declarations.isEmpty())
        return css;

    // The color is everything after the style: "rgb(0, 0, 0)" has spaces.
    static const QRegularExpression border(QStringLiteral("\\A(\\s*\\S+\\s+\\S+\\s+)\\S"));
    const Declaration &last = declarations.last();
    const auto match =
        border.match(masked.mid(last.valueStart, last.valueEnd - last.valueStart));
    if (!match.hasMatch())
        return css;
    const qsizetype start = last.valueStart + match.capturedEnd(1);
    return QString(css).replace(start, last.valueEnd - start, color);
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
    const auto rem = [](double size) { return QString::number(size, 'g', 4) + QStringLiteral("rem"); };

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
    css = setCssProperty(css, "h2", "color", profile.headerColor);
    css = setCssProperty(css, ".toc *", "color", profile.headerColor);
    css = setCssProperty(css, ".quote", "color", profile.quoteColor);
    css = setCssBorderColor(css, ".quote", "border-left", profile.quoteColor);
    css = setCssProperty(css, ".highlight", "color", profile.highlightColor);
    css = setCssProperty(css, ".text-content", "font-size", rem(profile.textFontSize));
    css = setCssProperty(css, "h1", "font-size", rem(profile.headerFontSize));
    css = setCssProperty(css, "h2", "font-size", rem(profile.subheaderFontSize));
    css = setCssProperty(css, ".toc", "font-size", rem(profile.subheaderFontSize));
    css = setCssProperty(css, ".quote", "font-size", rem(profile.quoteFontSize));
    if (!profile.textShadow) {
        css = removeCssProperty(css, ".text-content", "text-shadow");
        css = removeCssProperty(css, ".quote", "text-shadow");
        css = removeCssProperty(css, ".toc", "text-shadow");
        css = removeCssProperty(css, ".toc *", "text-shadow");
    }
    if (!profile.headerShadow) {
        css = removeCssProperty(css, "h1", "text-shadow");
        css = removeCssProperty(css, "h2", "text-shadow");
        // The shadow is inherited, and <h2> is inside .text-content.
        if (profile.textShadow)
            css = setCssProperty(css, "h2", "text-shadow", "none");
    }
    return css;
}

QString PageBuilder::buildPage(const QString &container, const QString &css, const ParsedText &text)
{
    // Everything is replaced in one pass: a book that mentions "%CSS%" must not
    // be treated as a template. The title cannot contain markup.
    static const QRegularExpression placeholder(
        QStringLiteral("%HEADER%|%CSS%|%CONTENT%|<title\\b[^>]*>|</title>"));

    QString result;
    result.reserve(container.size() + css.size() + text.tocHtml.size()
                   + text.contentHtml.size() + 256);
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
            // Not a placeholder of its own: a container.html edited by the user
            // would not have it.
            result += text.tocHtml;
            result += text.contentHtml;
        } else {
            inTitle = !token.startsWith(QLatin1String("</"));
            result += token;
        }
    }
    result += QStringView(container).mid(start);
    return result;
}
