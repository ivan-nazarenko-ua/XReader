#ifndef TEXTPARSER_H
#define TEXTPARSER_H

#include <QByteArray>
#include <QString>

struct ParsedText
{
    QString headerHtml;  // may contain highlight spans
    QString headerPlain; // escaped text without markup, for <title>
    QString contentHtml;
};

namespace TextParser {

// Detects UTF-8 and UTF-16 (by BOM), falls back to Windows-1251.
QString decode(const QByteArray &data);

// Removes real HTML tags. Other text in angle brackets is kept.
QString stripTags(const QString &text);

// fallbackHeader is plain text used when the book has no header line at all. A
// header that is present but empty stays empty.
// With firstLineAsHeader the header is the first line with any letters or digits,
// with or without "#"; all other "#" lines are then ordinary headings.
ParsedText parse(const QString &text, const QString &fallbackHeader = {},
                 bool firstLineAsHeader = false);

} // namespace TextParser

#endif // TEXTPARSER_H
