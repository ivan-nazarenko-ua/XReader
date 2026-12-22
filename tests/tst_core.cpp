#include "backgroundstore.h"
#include "pagebuilder.h"
#include "settings.h"
#include "textparser.h"

#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QTest>

namespace {

void writeFile(const QString &path, const QByteArray &data)
{
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(data);
}

QByteArray readFile(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

// Without line breaks and heading ids, which have a test of their own.
QString compact(QString html)
{
    static const QRegularExpression noise(" id=\"heading-\\d+\"|\n");
    return html.remove(noise);
}

QString content(const QString &text)
{
    return compact(TextParser::parse(text).contentHtml);
}

const QString Hl = QStringLiteral("<span class=\"highlight\">");
const QString Quote = QStringLiteral("<div class=\"quote\">");

} // namespace

class TestCore : public QObject
{
    Q_OBJECT

private slots:
    // --- parser ---

    void lineEndings()
    {
        QCOMPARE(content("a\r\nb\rc\nd"), "<p>a</p><p>b</p><p>c</p><p>d</p>");
        QCOMPARE(content("  a \t\n\n b"), "<p>a</p><p>b</p>");
    }

    void blankLines()
    {
        const ParsedText t = TextParser::parse("\n# T\na\n \t\n<br>\n## H\n\n**\nb\n'''\n\nc\n'''\n");
        QCOMPARE(compact(t.contentHtml), "<p>a</p><h2>H</h2><p>" + Hl + "b</span></p>"
                                             + Quote + "<p>" + Hl + "c</span></p></div>");
        // Before: blank, a, blank, blank, H, blank, blank, b, blank, c, blank.
        QCOMPARE(t.blankBlocks, QList<int>({0, 2, 3, 5, 6, 8, 10}));

        const auto converted = [&](int block) {
            ReadingPosition p{block, 0.5, false, 0.1, true};
            p.dropBlankLines(t.blankBlocks);
            return std::pair(p.block, p.offset);
        };
        QCOMPARE(converted(1), std::pair(0, 0.5));
        QCOMPARE(converted(3), std::pair(1, 0.0)); // a blank line: the next block
        QCOMPARE(converted(4), std::pair(1, 0.5));
        QCOMPARE(converted(9), std::pair(3, 0.5));

        ReadingPosition current{4, 0.5, false, 0.1};
        current.dropBlankLines(t.blankBlocks);
        QCOMPARE(current.block, 4);
    }

    void tableOfContents()
    {
        const ParsedText t = TextParser::parse("## A **B** & <x>\n# Title\n##\n# '''C'''\ntext");
        QCOMPARE(t.tocHtml, "<ul class=\"toc\">\n"
                            "<li><a href=\"#heading-1\">A B &amp; &lt;x&gt;</a></li>\n"
                            "<li><a href=\"#heading-2\">C</a></li>\n</ul>\n");
        QCOMPARE(t.contentHtml, "<h2 id=\"heading-1\">A " + Hl + "B</span> &amp; &lt;x&gt;</h2>\n"
                                "<h2></h2>\n<h2 id=\"heading-2\">C</h2>\n<p>text</p>\n");
        QCOMPARE(TextParser::parse("# Title\ntext").tocHtml, "");
    }

    void headings()
    {
        const ParsedText t = TextParser::parse("intro\n  ## Sub \n # Title  \n# Second\n### Deep\na # b");
        QCOMPARE(t.headerHtml, "Title");
        QCOMPARE(compact(t.contentHtml),
                 "<p>intro</p><h2>Sub</h2><h2>Second</h2><h2>Deep</h2><p>a # b</p>");
    }

    void emptyHeading()
    {
        const ParsedText t = TextParser::parse("#\n# Next");
        QCOMPARE(t.headerHtml, "");
        QCOMPARE(compact(t.contentHtml), "<h2>Next</h2>");
    }

    void fallbackHeader()
    {
        const QString name = "Vol. 1 **A** & <b>";
        const ParsedText t = TextParser::parse("text\n## Sub", name);
        QCOMPARE(t.headerHtml, "Vol. 1 **A** &amp; &lt;b&gt;"); // a name is not markup
        QCOMPARE(t.headerPlain, t.headerHtml);
        QCOMPARE(compact(t.contentHtml), "<p>text</p><h2>Sub</h2>");
        QCOMPARE(TextParser::parse("# Own", name).headerHtml, "Own");
        QCOMPARE(TextParser::parse("#\ntext", name).headerHtml, "");
    }

    void firstLineHeader()
    {
        const auto parse = [](const QString &text) { return TextParser::parse(text, "file", true); };
        const auto body = [&](const QString &text) { return compact(parse(text).contentHtml); };

        // Lines without letters and digits are skipped, but stay in the text.
        ParsedText t = parse(QString::fromUtf8("\n * * *\n## — Розділ 1: «Що?» \ntext\n# One\n## Two"));
        QCOMPARE(t.headerHtml, QString::fromUtf8("— Розділ 1: «Що?»"));
        QCOMPARE(t.headerPlain, t.headerHtml);
        QCOMPARE(compact(t.contentHtml), "<p>* * *</p><p>text</p><h2>One</h2><h2>Two</h2>");

        QCOMPARE(parse("# Title\n# Next").headerHtml, "Title");
        QCOMPARE(body("# Title\n# Next"), "<h2>Next</h2>");
        QCOMPARE(body("#\nTitle"), "<h2></h2>");
        QCOMPARE(parse("Dogs' & <sigh>").headerHtml, "Dogs' &amp; &lt;sigh&gt;");
        QCOMPARE(parse("## C# ").headerHtml, "C#"); // the end is not markup
        QCOMPARE(parse("*** Title ***").headerHtml, "*** Title ***");
        QCOMPARE(parse("***\n---\n#").headerHtml, "file"); // no text at all

        // Markers are not shown, but keep their pairs balanced.
        QCOMPARE(parse("**Title**\na").headerHtml, "Title");
        QCOMPARE(body("**Title**\na"), "<p>a</p>");
        QCOMPARE(body("**Title\na** b"), "<p>" + Hl + "a</span> b</p>");
        QCOMPARE(parse("**A** B").headerHtml, Hl + "A</span> B");
        QCOMPARE(parse("'''Title'''\na").headerHtml, "Title");
        QCOMPARE(body("'''Title'''\na"), "<p>a</p>");
        QCOMPARE(body("'''Title\na'''"), Quote + "<p>a</p></div>");
    }

    void highlight()
    {
        QCOMPARE(content("a **b** c **d**"),
                 "<p>a " + Hl + "b</span> c " + Hl + "d</span></p>");
        // Reopened in every paragraph and heading until the closing marker.
        QCOMPARE(content("a **b\n\n## c\nd** e"),
                 "<p>a " + Hl + "b</span></p><h2>" + Hl + "c</span></h2><p>"
                     + Hl + "d</span> e</p>");
        QCOMPARE(content("***\n****\n* * *"), "<p>***</p><p>****</p><p>* * *</p>");
    }

    void highlightInHeader()
    {
        const ParsedText t = TextParser::parse("# A **B** & C");
        QCOMPARE(t.headerHtml, "A " + Hl + "B</span> &amp; C");
        QCOMPARE(t.headerPlain, "A B &amp; C");
    }

    void quotes()
    {
        QCOMPARE(content("'''\na\nb\n'''\nc"), Quote + "<p>a</p><p>b</p></div><p>c</p>");
        QCOMPARE(content("a '''b''' c"), "<p>a</p>" + Quote + "<p>b</p></div><p>c</p>");
        QCOMPARE(content("'''a"), Quote + "<p>a</p></div>");
        QCOMPARE(content("it's ''x''"), "<p>it's ''x''</p>");
        QCOMPARE(content("## '''T\na'''"), Quote + "<h2>T</h2><p>a</p></div>");
        QCOMPARE(content("**a '''b** c'''"),
                 "<p>" + Hl + "a</span></p>" + Quote + "<p>" + Hl + "b</span> c</p></div>");
    }

    void tags_data()
    {
        QTest::addColumn<QString>("source");
        QTest::addColumn<QString>("expected");
        QTest::newRow("simple") << "<b>a</b> <I>b</I><br/>" << "a b";
        QTest::newRow("attributes") << "<a href=\"x>y\" target=_blank>link</a>" << "link";
        QTest::newRow("cyrillic") << QString::fromUtf8("<понт>") << QString::fromUtf8("<понт>");
        QTest::newRow("unknown") << "<Enter> <sigh>" << "<Enter> <sigh>";
        QTest::newRow("sentence") << "<a wise man said>" << "<a wise man said>";
        QTest::newRow("math") << "1 < 2 and 3 > 2" << "1 < 2 and 3 > 2";
        QTest::newRow("lone word tag") << "<menu> <time>" << "<menu> <time>";
        QTest::newRow("paired word tag") << "<code>x</code>" << "x";
        QTest::newRow("comment") << "a<!-- x\ny -->b" << "ab";
        QTest::newRow("script") << "a<script>evil()</script>b" << "ab";
        QTest::newRow("multiline") << "a<img\n src='x'\n>b" << "ab";
    }

    void tags()
    {
        QFETCH(QString, source);
        QFETCH(QString, expected);
        QCOMPARE(TextParser::stripTags(source), expected);
    }

    void escaping()
    {
        QCOMPARE(content("<sigh> a & b &amp; &#171; &nope"),
                 "<p>&lt;sigh&gt; a &amp; b &amp; &#171; &amp;nope</p>");
        // Tags assembled from the remains of removed ones must stay inert.
        QVERIFY(!content("<scr<b>ipt>x</scr<b>ipt>").contains("<script"));
        QVERIFY(!content("<img src=x onerror=alert(1) <b>").contains("<img"));
    }

    void encodings()
    {
        const QString text = QString::fromUtf8("Привіт, їжаче");
        QCOMPARE(TextParser::decode(text.toUtf8()), text);
        QCOMPARE(TextParser::decode("\xEF\xBB\xBF" + text.toUtf8()), text);
        QCOMPARE(TextParser::decode(QByteArray("\xCF\xF0\xE8\xE2\xB3\xF2, \xBF\xE6\xE0\xF7\xE5")), text);
        const QByteArray utf16 = "\xFF\xFE"
            + QByteArray(reinterpret_cast<const char *>(text.utf16()), text.size() * 2);
        QCOMPARE(TextParser::decode(utf16), text);
        QVERIFY(TextParser::decode(text.repeated(20).toUtf8() + '\xD0').startsWith(text));
        QCOMPARE(TextParser::decode(""), "");
    }

    void largeBook()
    {
        const QString text = QString("Some **line** of <i>text</i> with 'quotes'.\n").repeated(100000);
        QElapsedTimer timer;
        timer.start();
        QCOMPARE(TextParser::parse(text).contentHtml.count("<p>"), 100000);
        QVERIFY2(timer.elapsed() < 10000, qPrintable(QString::number(timer.elapsed())));
    }

    // --- page ---

    void cssProperty()
    {
        using PageBuilder::setCssProperty;
        QCOMPARE(setCssProperty("h1 { color: red; }", "h1", "color", "#fff"), "h1 { color: #fff; }");
        QCOMPARE(setCssProperty("a{background-color:red}", "a", "color", "x"),
                 "a{background-color:red;\tcolor: x;\n}");
        QCOMPARE(setCssProperty("/* h1 { color: a; } */ h1 { color: b }", "h1", "color", "c"),
                 "/* h1 { color: a; } */ h1 { color: c }");
        QCOMPARE(setCssProperty(".q p { color: a; } .q { color: b; }", ".q", "color", "c"),
                 ".q p { color: a; } .q { color: c; }");
        QCOMPARE(setCssProperty("@media print { h1 { color: a; } }", "h1", "color", "c"),
                 "@media print { h1 { color: a; } }\nh1 {\n\tcolor: c;\n}\n");
        QCOMPARE(setCssProperty("b{background-image: url('a;}b'); color: d}", "b", "color", "c"),
                 "b{background-image: url('a;}b'); color: c}");
    }

    void cssRemoveProperty()
    {
        using PageBuilder::removeCssProperty;
        QCOMPARE(removeCssProperty("a {\n\tb: c;\n\tx: 1px rgba(0, 0, 0);\n\td: e;\n}", "a", "x"),
                 "a {\n\tb: c;\n\td: e;\n}");
        QCOMPARE(removeCssProperty("a {\n\tb: c;\n\tx: 1\n}", "a", "x"), "a {\n\tb: c;\n}");
        QCOMPARE(removeCssProperty("a{x:1;x:2;b:c}a{x:3 ;}", "a", "x"), "a{b:c}a{}");
        QCOMPARE(removeCssProperty("a { --x: 1; /* x: 2; */ } b { x: 3; }", "a", "x"),
                 "a { --x: 1; /* x: 2; */ } b { x: 3; }");
    }

    void cssBorderColor()
    {
        const auto set = [](const QString &css) {
            return PageBuilder::setCssBorderColor(css, "q", "border-left", "#123456");
        };
        QCOMPARE(set("q { border-left: 4px solid #fff; }"), "q { border-left: 4px solid #123456; }");
        QCOMPARE(set("q{border-left:0.5em  dashed rgba(0, 0, 0, 0.5)\n}"),
                 "q{border-left:0.5em  dashed #123456\n}");
        QCOMPARE(set("q { border-left: none; }"), "q { border-left: none; }");
        QCOMPARE(set("q { color: red; }"), "q { color: red; }");
    }

    void shadows()
    {
        const QString css = ".text-content { text-shadow: 1px; } .quote { text-shadow: 2px; } "
                            "h1 { text-shadow: 3px; } h2 { text-shadow: 4px; } "
                            ".toc { text-shadow: 5px; } .toc * { text-shadow: 6px; }";
        const auto shadow = [&css](bool header, bool text, const QString &selector) {
            Profile p;
            p.headerShadow = header;
            p.textShadow = text;
            return cssValue(PageBuilder::applyProfile(css, p), selector, "text-shadow");
        };
        for (const bool text : {false, true}) {
            QCOMPARE(shadow(true, text, "h1"), "3px");
            QCOMPARE(shadow(true, text, "h2"), "4px");
            QCOMPARE(shadow(false, text, "h1"), QString());
        }
        for (const bool header : {false, true}) {
            QCOMPARE(shadow(header, true, ".text-content"), "1px");
            QCOMPARE(shadow(header, true, ".quote"), "2px");
            QCOMPARE(shadow(header, false, ".text-content"), QString());
            QCOMPARE(shadow(header, false, ".quote"), QString());
            QCOMPARE(shadow(header, true, ".toc *"), "6px");
            QCOMPARE(shadow(header, false, ".toc *"), QString());
        }
        QCOMPARE(shadow(false, false, "h2"), QString());
        // Otherwise it would inherit the shadow of the text.
        QCOMPARE(shadow(false, true, "h2"), "none");

        QVERIFY(!PageBuilder::applyProfile(css, Profile()).contains("text-shadow"));
    }

    void defaultsFromCss()
    {
        using PageBuilder::defaultProfile;
        // The built-in defaults match the template.
        const QString css = QString::fromUtf8(readFile(SOURCE_RESOURCES "/styles.css"));
        QCOMPARE(defaultProfile(css).toJson(), Profile().toJson());
        QCOMPARE(defaultProfile("").toJson(), Profile().toJson());

        Profile p = defaultProfile("body { color: Red; background-color: #ABC; } h1 { color: rgb(1, 2, 3); }"
                                   ".quote { color: #01020380; } .highlight { color: /* x */ rgba(4 5 6 / 50%); }");
        QCOMPARE(p.textColor, "#ff0000");
        QCOMPARE(p.backgroundColor, "#aabbcc");
        QCOMPARE(p.headerColor, "#010203");
        QCOMPARE(p.quoteColor, "#010203");
        QCOMPARE(p.highlightColor, "#040506");
        p = defaultProfile("body { color: var(--x); background-color: transparent; }");
        QCOMPARE(p.toJson(), Profile().toJson());

        p = defaultProfile(".text-content { font-size: 2em; } h1 { font-size: 40px; }"
                           "h2 { font-size: .75rem; } .quote { font-size: 1.2em; }");
        QCOMPARE(p.textFontSize, 2.0);
        QCOMPARE(p.headerFontSize, 2.5);
        QCOMPARE(p.subheaderFontSize, 0.75);
        QCOMPARE(p.quoteFontSize, 2.4);
        QCOMPARE(defaultProfile("h1 { font-size: large; }").headerFontSize, Profile().headerFontSize);
    }

    void settingsDefaults()
    {
        QTemporaryDir dir;
        Settings s(dir.path());
        writeFile(dir.filePath("styles.css"), "body { color: #111111; } h2 { font-size: 3rem; }");
        s.setDefaults(PageBuilder::loadDefaultProfile(dir.path()));
        QCOMPARE(s.load(), Settings::LoadResult::Created);
        QCOMPARE(s.active().textColor, "#111111");
        QCOMPARE(s.active().subheaderFontSize, 3.0);

        // Version 1.0: no subheader size, the quote size is relative to the text.
        writeFile(s.filePath(), "{\"active\":\"a\",\"profiles\":[{\"name\":\"a\",\"headerColor\":\"#222222\","
                                "\"textFontSize\":2,\"headerFontSize\":2.5,\"quoteFontSize\":1.2}]}");
        for (int i = 0; i < 2; ++i) { // converted only once
            QCOMPARE(s.load(), Settings::LoadResult::Ok);
            QCOMPARE(s.active().textColor, "#111111");
            QCOMPARE(s.active().headerColor, "#222222");
            QCOMPARE(s.active().subheaderFontSize, 3.0);
            QCOMPARE(s.active().quoteFontSize, 2.4);
            QVERIFY(s.save());
        }
    }

    void masterStyles()
    {
        const QString css = QString::fromUtf8(readFile(SOURCE_RESOURCES "/styles.css"));
        QVERIFY(!css.isEmpty());

        Profile p;
        p.backgroundImage = "resources/abcdefgh.jpg";
        p.backgroundColor = "#010101";
        p.textColor = "#020202";
        p.headerColor = "#030303";
        p.quoteColor = "#040404";
        p.highlightColor = "#050505";
        p.textFontSize = 1.1;
        p.headerFontSize = 2.2;
        p.subheaderFontSize = 1.9;
        p.quoteFontSize = 3.3;
        p.headerShadow = p.textShadow = true;
        const QString result = PageBuilder::applyProfile(css, p);

        QCOMPARE(cssValue(result, "body", "background-image"), "url('./resources/abcdefgh.jpg')");
        QCOMPARE(cssValue(result, "body", "background-color"), "#010101");
        QCOMPARE(cssValue(result, "body", "color"), "#020202");
        QCOMPARE(cssValue(result, "h1", "color"), "#030303");
        QCOMPARE(cssValue(result, "h2", "color"), "#030303");
        QCOMPARE(cssValue(result, ".toc *", "color"), "#030303");
        QCOMPARE(cssValue(result, ".quote", "color"), "#040404");
        QVERIFY(cssValue(result, ".quote", "border-left").endsWith(" #040404"));
        QCOMPARE(cssValue(result, ".highlight", "color"), "#050505");
        QCOMPARE(cssValue(result, ".text-content", "font-size"), "1.1rem");
        QCOMPARE(cssValue(result, "h1", "font-size"), "2.2rem");
        QCOMPARE(cssValue(result, "h2", "font-size"), "1.9rem");
        QCOMPARE(cssValue(result, ".toc", "font-size"), "1.9rem");
        QCOMPARE(cssValue(result, ".quote", "font-size"), "3.3rem");

        // Only values are replaced, the rest of the template is intact.
        static const QRegularExpression values(":[^;{}]*;");
        QCOMPARE(QString(result).replace(values, ":;"), QString(css).replace(values, ":;"));

        p.overlayEnabled = true;
        p.overlayColor = "#a0b0c0";
        p.overlayOpacity = 40;
        QVERIFY(PageBuilder::applyProfile(css, p).contains(
            "background-image: linear-gradient(#a0b0c066, #a0b0c066), url('./resources/abcdefgh.jpg');"));
        p.overlayColor = "#abc";
        p.overlayOpacity = 1;
        QVERIFY(PageBuilder::applyProfile(css, p).contains("(#aabbcc03, #aabbcc03)"));

        // Without an image there is nothing to cover.
        p.backgroundImage.clear();
        QVERIFY(PageBuilder::applyProfile(css, p).contains("background-image: none;"));
    }

    void page()
    {
        const ParsedText text{"<span>H</span>", "H", "about %CSS% and %HEADER%", "<ul></ul>", {}};
        QCOMPARE(PageBuilder::buildPage("<title>%HEADER%</title>%CSS%<h1>%HEADER%</h1>%CONTENT%!", "css", text),
                 "<title>H</title>css<h1><span>H</span></h1><ul></ul>about %CSS% and %HEADER%!");
    }

    // --- settings ---

    void settingsRoundTrip()
    {
        QTemporaryDir dir;
        Settings s(dir.path());
        QCOMPARE(s.load(), Settings::LoadResult::Created);
        QCOMPARE(s.active().name, "default");
        Profile p = s.active();
        p.name = "night";
        p.textColor = "#abcdef";
        p.highlightColor = "#123456";
        p.quoteFontSize = 1.75;
        p.headerShadow = true;
        s.addProfile(p);
        const QString book = dir.filePath("books/a.txt");
        s.setCurrentBook(book);
        QCOMPARE(s.language(), "");
        s.setLanguage("fr");
        s.setPosition(book, {12, 0.25, false, 0.4});
        QVERIFY(s.save());

        QVERIFY(!readFile(s.filePath()).contains(dir.path().toUtf8()));

        Settings loaded(dir.path());
        QCOMPARE(loaded.load(), Settings::LoadResult::Ok);
        QCOMPARE(loaded.profiles().size(), 2);
        QCOMPARE(loaded.active().name, "night");
        QCOMPARE(loaded.active().textColor, "#abcdef");
        QCOMPARE(loaded.active().highlightColor, "#123456");
        QCOMPARE(loaded.active().quoteFontSize, 1.75);
        QVERIFY(loaded.active().headerShadow && !loaded.active().textShadow);
        QCOMPARE(loaded.language(), "fr");
        QCOMPARE(loaded.currentBook(), QDir::cleanPath(book));
        QCOMPARE(loaded.position(book).block, 12);
        QVERIFY(!loaded.position(book).countsBlankLines);
        QCOMPARE(loaded.position(book).offset, 0.25);
        QCOMPARE(loaded.position(book).progress, 0.4);
        QVERIFY(!loaded.hasBook(dir.filePath("b.txt")));
    }

    void library()
    {
        QTemporaryDir dir;
        const QString a = QDir::cleanPath(dir.filePath("books/a.txt"));
        const QString b = QDir::cleanPath(dir.filePath("b.txt"));
        writeFile(b, "text");

        Settings s(dir.path());
        s.addBook(a);
        QCOMPARE(s.position(a).progress, 0.0);
        s.setPosition(a, {3, 0.5, false, 0.7});
        s.addBook(b);
        QCOMPARE(s.books().size(), 2);
        QCOMPARE(s.books().first().path, b);

        // Opening a known book moves it to the top and keeps the position.
        s.addBook(a.toUpper());
        QCOMPARE(s.books().size(), 2);
        QCOMPARE(s.books().first().position.block, 3);
        QCOMPARE(s.books().first().position.progress, 0.7);

        s.removeBook(b);
        QCOMPARE(s.books().size(), 1);
        QVERIFY(!s.hasBook(b));
        QCOMPARE(readFile(b), "text"); // only the entry is removed

        // Entries of older versions have no progress.
        writeFile(s.filePath(), R"({"books": [{"file": "b.txt", "block": 5}]})");
        s.load();
        QCOMPARE(s.position(b).block, 5);
        // The old numbering is remembered until a new position is set.
        QVERIFY(s.position(b).countsBlankLines);
        s.addBook(b);
        QVERIFY(s.save());
        s.load();
        QCOMPARE(s.position(b).block, 5);
        QVERIFY(s.position(b).countsBlankLines);
        QCOMPARE(s.position(b).progress, ReadingPosition::UnknownProgress);
    }

    void firstLineOption()
    {
        QTemporaryDir dir;
        const QString a = dir.filePath("a.txt");
        const QString b = dir.filePath("b.txt");
        Settings s(dir.path());
        s.setCurrentBook(a);
        QVERIFY(!s.firstLineAsHeader());
        s.setFirstLineAsHeader(true); // not in the library yet
        QVERIFY(s.save());
        s.load();
        QVERIFY(s.firstLineAsHeader());

        s.addBook(a);
        s.setPosition(a, {3, 0.0, false, 0.1});
        s.setCurrentBook(b);
        QVERIFY(!s.firstLineAsHeader());
        QVERIFY(s.save());
        s.load();
        s.setCurrentBook(a);
        QVERIFY(s.firstLineAsHeader());
        s.setFirstLineAsHeader(false);
        QVERIFY(!s.firstLineAsHeader());
        QCOMPARE(s.position(a).block, 3);
    }

    void addSeveralBooks()
    {
        QTemporaryDir dir;
        const auto path = [&dir](const char *name) {
            return QDir::cleanPath(dir.filePath(QLatin1String(name)));
        };
        Settings s(dir.path());
        s.setPosition(path("part 1.txt"), {3, 0.5, false, 0.7});
        s.addBook(path("other.txt"));
        // The options of a chosen but not yet opened book go to the library with it.
        s.setCurrentBook(path("part 10.txt"));
        s.setFirstLineAsHeader(true);

        s.addBooks({});
        QCOMPARE(s.currentBook(), path("part 10.txt"));
        s.addBooks({path("part 10.txt"), path("part 3.txt"), path("Part 2.txt"), path("part 1.txt")});

        QStringList names;
        for (const Book &book : s.books())
            names += QFileInfo(book.path).fileName();
        QCOMPARE(names, QStringList({"Part 2.txt", "part 3.txt", "part 10.txt", "other.txt", "part 1.txt"}));
        QCOMPARE(s.currentBook(), path("part 1.txt"));
        QCOMPARE(s.position(path("part 1.txt")).block, 3);
        QVERIFY(!s.firstLineAsHeader());
        s.setCurrentBook(path("part 10.txt"));
        QVERIFY(s.firstLineAsHeader());
    }

    void profileReset()
    {
        Profile defaults;
        defaults.textColor = "#0a0b0c";
        defaults.subheaderFontSize = 3.5;
        Profile p = defaults;
        QVERIFY(p.hasColorsOf(defaults) && p.hasSizesOf(defaults));
        p.name = "night";
        p.backgroundImage = "resources/a.jpg";
        p.backgroundColor = p.textColor = p.headerColor = p.quoteColor = p.highlightColor = "#123456";
        p.overlayEnabled = true;
        p.overlayColor = "#123456";
        p.overlayOpacity = 70;
        p.textFontSize = p.headerFontSize = p.subheaderFontSize = p.quoteFontSize = 7.0;
        QCOMPARE(Profile::fromJson(p.toJson(), defaults).toJson(), p.toJson());
        QVERIFY(!p.hasColorsOf(defaults) && !p.hasSizesOf(defaults));

        p.copyColors(defaults);
        QVERIFY(p.hasColorsOf(defaults) && !p.hasSizesOf(defaults));
        p.copySizes(defaults);
        Profile expected = defaults;
        expected.name = "night";
        expected.backgroundImage = "resources/a.jpg";
        QCOMPARE(p.toJson(), expected.toJson());
    }

    void bookProfile()
    {
        QTemporaryDir dir;
        const QString a = dir.filePath("a.txt");
        const QString b = dir.filePath("b.txt");
        Settings s(dir.path());
        Profile night;
        night.name = "night";
        s.addProfile(night);
        s.setCurrentBook(a);

        // Without an attached profile the book follows the active one.
        QCOMPARE(s.attachedProfile(), "");
        QCOMPARE(s.readingProfile().name, "night");
        s.setActiveIndex(0);
        QCOMPARE(s.readingProfile().name, "default");

        // Attached before the book gets into the library.
        s.setActiveIndex(1);
        s.attachActiveProfile();
        s.setActiveIndex(0);
        QVERIFY(s.save());
        s.load();
        QCOMPARE(s.readingProfile().name, "night");
        s.addBook(a);
        s.setPosition(a, {3, 0.0, false, 0.1});
        QVERIFY(s.save());
        s.load();
        QCOMPARE(s.attachedProfile(), "night");
        QCOMPARE(s.active().name, "default");

        // Applied once: not saved, dropped when another book is selected.
        s.applyActiveProfileOnce();
        QCOMPARE(s.readingProfile().name, "default");
        QCOMPARE(s.attachedProfile(), "night");
        s.addBook(a);
        s.setCurrentBook(a);
        QVERIFY(s.isProfileAppliedOnce());
        s.setCurrentBook(b);
        QCOMPARE(s.attachedProfile(), "");
        s.setCurrentBook(a);
        QVERIFY(!s.isProfileAppliedOnce());
        QCOMPARE(s.readingProfile().name, "night");

        s.detachProfile();
        QCOMPARE(s.attachedProfile(), "");
        QCOMPARE(s.readingProfile().name, "default");
        QCOMPARE(s.position(a).block, 3);
        s.setActiveIndex(1);
        s.attachActiveProfile();

        // Renaming keeps the link, deleting drops it for good.
        s.setActiveIndex(1);
        s.renameActiveProfile("dark");
        QCOMPARE(s.attachedProfile(), "dark");
        s.removeActiveProfile();
        QCOMPARE(s.readingProfile().name, "default");
        night.name = "dark";
        s.addProfile(night);
        QCOMPARE(s.attachedProfile(), "");

        // A name that is not in the list of profiles.
        writeFile(s.filePath(), R"({"active": "x", "profiles": [{"name": "x"}], "currentBook": "a.txt",
                                    "books": [{"file": "a.txt", "profile": "gone"}]})");
        s.load();
        QCOMPARE(s.attachedProfile(), "");
        QCOMPARE(s.readingProfile().name, "x");
    }

    void settingsProblems()
    {
        QTemporaryDir dir;
        Settings s(dir.path());
        writeFile(s.filePath(), "{ broken");
        QCOMPARE(s.load(), Settings::LoadResult::Broken);
        QCOMPARE(readFile(s.filePath()), "{ broken");

        writeFile(s.filePath(), "{\"active\":\"x\",\"profiles\":["
                              "{\"name\":\"one\",\"textColor\":\"red;}\"},{\"name\":\"one\"}]}");
        QCOMPARE(s.load(), Settings::LoadResult::ActiveProfileMissing);
        QCOMPARE(s.active().name, "one");
        QCOMPARE(s.active().textColor, Profile().textColor);
        QCOMPARE(s.profiles().at(1).name, "one 2");

        writeFile(s.filePath(), "{}");
        QCOMPARE(s.load(), Settings::LoadResult::ActiveProfileMissing);
        QCOMPARE(s.active().name, "default");
    }

    // --- background images ---

    void backgrounds()
    {
        QTemporaryDir app;
        QTemporaryDir user;
        const QString png = user.filePath("pic.PNG");
        const QString jpg = user.filePath("pic.jpg");
        writeFile(png, "png");
        writeFile(jpg, "jpg");

        BackgroundStore store(app.path());
        QVERIFY(store.prepare());
        const QDir resources(app.filePath("resources"));
        QCOMPARE(resources.entryList(QDir::Files).size(), 0);

        const QString first = store.replace(png, {}, {});
        QVERIFY(QRegularExpression("^resources/[a-z]{8}\\.png$").match(first).hasMatch());
        QCOMPARE(readFile(store.absolutePath(first)), "png");

        // The same name with a new extension, the old copy is gone.
        const QString second = store.replace(jpg, first, {});
        QCOMPARE(second, QString(first).replace(".png", ".jpg"));
        QCOMPARE(resources.entryList(QDir::Files).size(), 1);
        QCOMPARE(readFile(store.absolutePath(second)), "jpg");

        // Selecting the current copy itself changes nothing.
        QCOMPARE(store.replace(store.absolutePath(second), second, {}), second);
        QCOMPARE(readFile(store.absolutePath(second)), "jpg");

        // Same extension, new contents.
        writeFile(user.filePath("other.jpg"), "other");
        QCOMPARE(store.replace(user.filePath("other.jpg"), second, {}), second);
        QCOMPARE(readFile(store.absolutePath(second)), "other");

        // An image that belongs to another profile is copied, not taken away.
        const QString foreign = store.replace(png, {}, {second});
        const QString mine = store.replace(store.absolutePath(foreign), second, {foreign});
        QVERIFY(mine != foreign);
        QCOMPARE(readFile(store.absolutePath(foreign)), "png");
        QCOMPARE(readFile(store.absolutePath(mine)), "png");

        // A failed copy keeps the old image.
        QCOMPARE(store.replace(user.filePath("missing.png"), mine, {}), "");
        QCOMPARE(readFile(store.absolutePath(mine)), "png");

        // Files outside the folder are never deleted, even if the config says so.
        store.remove(QDir(app.path()).relativeFilePath(png), {});
        store.remove(png, {});
        QCOMPARE(readFile(png), "png");
        QCOMPARE(readFile(jpg), "jpg");
    }

private:
    // The value of a property in simple CSS without comments.
    static QString cssValue(const QString &css, const QString &selector, const QString &property)
    {
        const QRegularExpression re(
            QString("(?:^|\\})\\s*%1\\s*\\{(?:[^}]*;)?\\s*%2:([^;}]*)")
                .arg(QRegularExpression::escape(selector), QRegularExpression::escape(property)));
        return re.match(css).captured(1).trimmed();
    }
};

QTEST_GUILESS_MAIN(TestCore)
#include "tst_core.moc"
