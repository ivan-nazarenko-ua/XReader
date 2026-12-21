#ifndef SETTINGS_H
#define SETTINGS_H

#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringList>

// One set of appearance settings. The colors and sizes below are used only if
// styles.css does not set them, see PageBuilder::defaultProfile().
struct Profile
{
    QString name = QStringLiteral("default");
    QString backgroundImage; // relative to the exe folder, empty = no image
    QString backgroundColor = QStringLiteral("#e0c9a6");
    QString textColor = QStringLiteral("#000000");
    QString headerColor = QStringLiteral("#000000");
    QString quoteColor = QStringLiteral("#000000");
    QString highlightColor = QStringLiteral("#000000");
    // A solid layer between the background image and the text.
    bool overlayEnabled = false;
    QString overlayColor = QStringLiteral("#000000");
    int overlayOpacity = 50; // percent
    double textFontSize = 1.5; // all sizes are in rem
    double headerFontSize = 2.5;
    double subheaderFontSize = 2.0;
    double quoteFontSize = 1.8;
    // Whether the shadows set in styles.css are used.
    bool headerShadow = false;
    bool textShadow = false;

    static constexpr double MinFontSize = 0.1;
    static constexpr double MaxFontSize = 20.0;

    bool hasColorsOf(const Profile &other) const;
    bool hasSizesOf(const Profile &other) const;
    void copyColors(const Profile &other);
    void copySizes(const Profile &other);

    QJsonObject toJson() const;
    // Missing and invalid values are taken from the defaults.
    static Profile fromJson(const QJsonObject &json, const Profile &defaults);
};

// A place in a book. It is tied to a paragraph rather than to pixels, so it
// survives font and window size changes.
struct ReadingPosition
{
    int block = 0;       // index of the paragraph at the top of the window
    double offset = 0.0; // how much of that paragraph is scrolled away, 0..1
    bool finished = false;
    double progress = 0.0; // how much of the book is scrolled, 0..1

    // Versions before 1.2 showed blank lines as blocks and counted them.
    bool countsBlankLines = false;

    // Converts such a position; blankBlocks is ParsedText::blankBlocks.
    void dropBlankLines(const QList<int> &blankBlocks);

    // Entries saved by versions that did not measure the progress.
    static constexpr double UnknownProgress = -1.0;
};

// An entry of the library: a book that was opened at least once.
struct Book
{
    QString path; // absolute
    ReadingPosition position;
    bool firstLineAsHeader = false;
    QString profile; // name of the attached profile, empty if there is none
};

// Contents of settings.json. The file lives next to the executable.
class Settings
{
public:
    enum class LoadResult {
        Ok,
        Created,              // there was no file, defaults are in use
        ActiveProfileMissing, // the first available profile is in use
        Broken,               // the file is not a JSON object, nothing was loaded
        Unreadable            // the file exists but cannot be opened
    };

    explicit Settings(const QString &appDir);

    // Colors and sizes for a new profile and for missing values. Existing
    // profiles do not change. Call it before load().
    void setDefaults(const Profile &defaults) { m_defaults = defaults; }
    const Profile &defaults() const { return m_defaults; }

    LoadResult load();
    void resetToDefault();
    bool save(QString *error = nullptr) const;

    QString filePath() const;
    QString appDir() const { return m_appDir; }

    // Interface language code, empty until the user chooses one.
    QString language() const { return m_language; }
    void setLanguage(const QString &code) { m_language = code; }

    const QList<Profile> &profiles() const { return m_profiles; }
    int activeIndex() const { return m_active; }
    void setActiveIndex(int index);
    Profile &active() { return m_profiles[m_active]; }
    const Profile &active() const { return m_profiles.at(m_active); }

    bool hasProfile(const QString &name) const;
    QString uniqueProfileName(const QString &base) const;
    void addProfile(const Profile &profile); // becomes active
    void renameActiveProfile(const QString &name); // books attached to it stay attached
    void removeActiveProfile(); // the last profile is never removed; its books are detached

    // Absolute path, empty if no book was ever selected.
    QString currentBook() const;
    void setCurrentBook(const QString &absolutePath);

    // Options of the current book. They are remembered even before the book gets
    // into the library.
    bool firstLineAsHeader() const;
    void setFirstLineAsHeader(bool on);
    QString attachedProfile() const; // empty if there is none or it does not exist
    void attachActiveProfile();
    void detachProfile(); // the book follows the active profile again

    // Use the active profile for the current book until another one is selected.
    // This is never saved.
    void applyActiveProfileOnce();
    bool isProfileAppliedOnce() const { return !m_onceProfile.isEmpty(); }

    // The profile to open the current book with: the one applied once, the
    // attached one or the active one.
    const Profile &readingProfile() const;

    // The library, most recently read first.
    QList<Book> books() const;
    bool hasBook(const QString &absolutePath) const;
    void addBook(const QString &absolutePath); // a known book keeps its position and moves to the top
    // Adds books that are not in the library yet, in the order of their names.
    // Known ones stay where they are: the order shows what was read recently.
    // The first book becomes current.
    void addBooks(QStringList absolutePaths);
    void removeBook(const QString &absolutePath); // forgets the book, the file is not touched
    ReadingPosition position(const QString &absolutePath) const;
    void setPosition(const QString &absolutePath, const ReadingPosition &position);

private:
    // Paths are stored relative to the exe folder when they share a drive, so
    // a changed drive letter of a flash drive does not break them.
    QString toStored(const QString &absolutePath) const;
    QString fromStored(const QString &storedPath) const;
    int findBook(const QString &absolutePath) const;
    const Book &currentEntry() const;
    Book &currentEntry();
    void replaceProfileName(const QString &from, const QString &to);

    QString m_appDir;
    QString m_language;
    Profile m_defaults;
    QList<Profile> m_profiles;
    int m_active = 0;
    QString m_currentBook; // in the stored form
    Book m_newBook;        // options of the current book while it is not in the library
    QString m_onceProfile;
    QList<Book> m_books;   // paths are in the stored form
};

#endif // SETTINGS_H
