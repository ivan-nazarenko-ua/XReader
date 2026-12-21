#include "settings.h"

#include <QCollator>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSaveFile>

#include <algorithm>

namespace {

QString readColor(const QJsonObject &json, const QString &key, const QString &fallback)
{
    static const QRegularExpression hex(
        QStringLiteral("\\A#(?:[0-9a-fA-F]{3}|[0-9a-fA-F]{6})\\z"));
    const QString value = json.value(key).toString().trimmed();
    return hex.match(value).hasMatch() ? value.toLower() : fallback;
}

double readSize(const QJsonObject &json, const QString &key, double fallback)
{
    const double value = json.value(key).toDouble(fallback);
    return qBound(Profile::MinFontSize, value, Profile::MaxFontSize);
}

QString blockKey(const ReadingPosition &position)
{
    return position.countsBlankLines ? QStringLiteral("block") : QStringLiteral("paragraph");
}

} // namespace

void ReadingPosition::dropBlankLines(const QList<int> &blankBlocks)
{
    if (!countsBlankLines)
        return;
    const auto next = std::lower_bound(blankBlocks.cbegin(), blankBlocks.cend(), block);
    if (next != blankBlocks.cend() && *next == block)
        offset = 0.0; // the place was a blank line, go to the block after it
    block -= int(next - blankBlocks.cbegin());
    countsBlankLines = false;
}

bool Profile::hasColorsOf(const Profile &other) const
{
    Profile copy = *this;
    copy.copyColors(other);
    return copy.toJson() == toJson();
}

bool Profile::hasSizesOf(const Profile &other) const
{
    Profile copy = *this;
    copy.copySizes(other);
    return copy.toJson() == toJson();
}

void Profile::copyColors(const Profile &other)
{
    backgroundColor = other.backgroundColor;
    textColor = other.textColor;
    headerColor = other.headerColor;
    quoteColor = other.quoteColor;
    highlightColor = other.highlightColor;
    overlayEnabled = other.overlayEnabled;
    overlayColor = other.overlayColor;
    overlayOpacity = other.overlayOpacity;
}

void Profile::copySizes(const Profile &other)
{
    textFontSize = other.textFontSize;
    headerFontSize = other.headerFontSize;
    subheaderFontSize = other.subheaderFontSize;
    quoteFontSize = other.quoteFontSize;
}

QJsonObject Profile::toJson() const
{
    return {
        {"name", name},
        {"backgroundImage", backgroundImage},
        {"backgroundColor", backgroundColor},
        {"textColor", textColor},
        {"headerColor", headerColor},
        {"quoteColor", quoteColor},
        {"highlightColor", highlightColor},
        {"overlayEnabled", overlayEnabled},
        {"overlayColor", overlayColor},
        {"overlayOpacity", overlayOpacity},
        {"textFontSize", textFontSize},
        {"headerFontSize", headerFontSize},
        {"subheaderFontSize", subheaderFontSize},
        {"quoteFontSize", quoteFontSize},
        {"headerShadow", headerShadow},
        {"textShadow", textShadow},
    };
}

Profile Profile::fromJson(const QJsonObject &json, const Profile &defaults)
{
    Profile p = defaults;
    p.name = json.value("name").toString().trimmed();
    p.backgroundImage = json.value("backgroundImage").toString();
    p.backgroundColor = readColor(json, "backgroundColor", p.backgroundColor);
    p.textColor = readColor(json, "textColor", p.textColor);
    p.headerColor = readColor(json, "headerColor", p.headerColor);
    p.quoteColor = readColor(json, "quoteColor", p.quoteColor);
    p.highlightColor = readColor(json, "highlightColor", p.highlightColor);
    p.overlayEnabled = json.value("overlayEnabled").toBool(p.overlayEnabled);
    p.overlayColor = readColor(json, "overlayColor", p.overlayColor);
    p.overlayOpacity = qBound(0, json.value("overlayOpacity").toInt(p.overlayOpacity), 100);
    p.textFontSize = readSize(json, "textFontSize", p.textFontSize);
    p.headerFontSize = readSize(json, "headerFontSize", p.headerFontSize);
    p.quoteFontSize = readSize(json, "quoteFontSize", p.quoteFontSize);
    if (json.contains("subheaderFontSize")) {
        p.subheaderFontSize = readSize(json, "subheaderFontSize", p.subheaderFontSize);
    } else if (json.contains("quoteFontSize")) {
        // Version 1.0 had no such key and kept the quote size relative to the text.
        p.quoteFontSize = qBound(MinFontSize, qRound(p.quoteFontSize * p.textFontSize * 100) / 100.0,
                                 MaxFontSize);
    }
    p.headerShadow = json.value("headerShadow").toBool(p.headerShadow);
    p.textShadow = json.value("textShadow").toBool(p.textShadow);
    return p;
}

Settings::Settings(const QString &appDir)
    : m_appDir(QDir::cleanPath(appDir))
{
    resetToDefault();
}

QString Settings::filePath() const
{
    return m_appDir + QStringLiteral("/settings.json");
}

void Settings::resetToDefault()
{
    m_profiles = {m_defaults};
    m_active = 0;
    m_language.clear();
    m_currentBook.clear();
    m_newBook = {};
    m_onceProfile.clear();
    m_books.clear();
}

Settings::LoadResult Settings::load()
{
    resetToDefault();

    QFile file(filePath());
    if (!file.exists())
        return LoadResult::Created;
    if (!file.open(QIODevice::ReadOnly))
        return LoadResult::Unreadable;

    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
    if (!doc.isObject())
        return LoadResult::Broken;
    const QJsonObject root = doc.object();

    m_profiles.clear();
    const QJsonArray profiles = root.value("profiles").toArray();
    for (const QJsonValue &value : profiles) {
        if (!value.isObject())
            continue;
        Profile profile = Profile::fromJson(value.toObject(), m_defaults);
        if (profile.name.isEmpty())
            profile.name = QStringLiteral("profile");
        profile.name = uniqueProfileName(profile.name);
        m_profiles.append(profile);
    }
    if (m_profiles.isEmpty())
        m_profiles.append(m_defaults);

    m_language = root.value("language").toString();
    m_currentBook = root.value("currentBook").toString();
    m_newBook.firstLineAsHeader = root.value("firstLineAsHeader").toBool();
    m_newBook.profile = root.value("bookProfile").toString();

    const QJsonArray books = root.value("books").toArray();
    for (const QJsonValue &value : books) {
        const QJsonObject json = value.toObject();
        Book book;
        book.path = json.value("file").toString();
        if (book.path.isEmpty())
            continue;
        // The key was renamed when blank lines were no longer counted. An old
        // entry keeps the old key until the book is scrolled again.
        book.position.countsBlankLines = !json.contains("paragraph") && json.contains("block");
        book.position.block = qMax(0, json.value(blockKey(book.position)).toInt());
        book.position.offset = qBound(0.0, json.value("offset").toDouble(), 1.0);
        book.position.finished = json.value("finished").toBool();
        const double progress = json.value("progress").toDouble(ReadingPosition::UnknownProgress);
        book.position.progress = progress < 0.0 ? ReadingPosition::UnknownProgress : qMin(progress, 1.0);
        book.firstLineAsHeader = json.value("firstLineAsHeader").toBool();
        book.profile = json.value("profile").toString();
        m_books.append(book);
    }

    const QString active = root.value("active").toString();
    for (int i = 0; i < m_profiles.size(); ++i) {
        if (m_profiles.at(i).name == active) {
            m_active = i;
            return LoadResult::Ok;
        }
    }
    m_active = 0;
    return LoadResult::ActiveProfileMissing;
}

bool Settings::save(QString *error) const
{
    QJsonArray profiles;
    for (const Profile &profile : m_profiles)
        profiles.append(profile.toJson());

    QJsonArray books;
    for (const Book &book : m_books) {
        books.append(QJsonObject{
            {"file", book.path},
            {blockKey(book.position), book.position.block},
            {"offset", book.position.offset},
            {"finished", book.position.finished},
            {"progress", book.position.progress},
            {"firstLineAsHeader", book.firstLineAsHeader},
            {"profile", book.profile},
        });
    }

    const QJsonObject root{
        {"active", active().name},
        {"language", m_language},
        {"profiles", profiles},
        {"currentBook", m_currentBook},
        {"firstLineAsHeader", m_newBook.firstLineAsHeader},
        {"bookProfile", m_newBook.profile},
        {"books", books},
    };

    // QSaveFile replaces the target atomically: unplugging the drive in the
    // middle of a write does not leave a truncated config.
    QSaveFile file(filePath());
    if (file.open(QIODevice::WriteOnly)) {
        file.write(QJsonDocument(root).toJson());
        if (file.commit())
            return true;
    }
    if (error)
        *error = file.errorString();
    return false;
}

void Settings::setActiveIndex(int index)
{
    if (index >= 0 && index < m_profiles.size())
        m_active = index;
}

bool Settings::hasProfile(const QString &name) const
{
    for (const Profile &profile : m_profiles) {
        if (profile.name == name)
            return true;
    }
    return false;
}

QString Settings::uniqueProfileName(const QString &base) const
{
    QString name = base;
    for (int i = 2; hasProfile(name); ++i)
        name = QStringLiteral("%1 %2").arg(base).arg(i);
    return name;
}

void Settings::addProfile(const Profile &profile)
{
    m_profiles.append(profile);
    m_active = int(m_profiles.size()) - 1;
}

void Settings::renameActiveProfile(const QString &name)
{
    replaceProfileName(active().name, name);
    active().name = name;
}

void Settings::replaceProfileName(const QString &from, const QString &to)
{
    for (Book &book : m_books) {
        if (book.profile == from)
            book.profile = to;
    }
    if (m_newBook.profile == from)
        m_newBook.profile = to;
    if (m_onceProfile == from)
        m_onceProfile = to;
}

void Settings::removeActiveProfile()
{
    if (m_profiles.size() < 2)
        return;
    // Otherwise a new profile with the same name would get these books.
    replaceProfileName(active().name, {});
    m_profiles.removeAt(m_active);
    m_active = qMin(m_active, int(m_profiles.size()) - 1);
}

QString Settings::toStored(const QString &absolutePath) const
{
    // For a file on another drive relativeFilePath() returns the absolute path.
    return absolutePath.isEmpty() ? QString()
                                  : QDir(m_appDir).relativeFilePath(QDir::cleanPath(absolutePath));
}

QString Settings::fromStored(const QString &storedPath) const
{
    return storedPath.isEmpty() ? QString()
                                : QDir::cleanPath(QDir(m_appDir).absoluteFilePath(storedPath));
}

QString Settings::currentBook() const
{
    return fromStored(m_currentBook);
}

void Settings::setCurrentBook(const QString &absolutePath)
{
    const QString stored = toStored(absolutePath);
    if (stored.compare(m_currentBook, Qt::CaseInsensitive) != 0) {
        m_newBook = {};
        m_onceProfile.clear();
    }
    m_currentBook = stored;
}

const Book &Settings::currentEntry() const
{
    const int index = findBook(currentBook());
    return index >= 0 ? m_books.at(index) : m_newBook;
}

Book &Settings::currentEntry()
{
    const int index = findBook(currentBook());
    return index >= 0 ? m_books[index] : m_newBook;
}

bool Settings::firstLineAsHeader() const
{
    return currentEntry().firstLineAsHeader;
}

void Settings::setFirstLineAsHeader(bool on)
{
    currentEntry().firstLineAsHeader = on;
}

QString Settings::attachedProfile() const
{
    const QString name = currentEntry().profile;
    return hasProfile(name) ? name : QString();
}

void Settings::attachActiveProfile()
{
    currentEntry().profile = active().name;
    m_onceProfile.clear();
}

void Settings::detachProfile()
{
    currentEntry().profile.clear();
    m_onceProfile.clear();
}

void Settings::applyActiveProfileOnce()
{
    m_onceProfile = active().name;
}

const Profile &Settings::readingProfile() const
{
    const QString name = isProfileAppliedOnce() ? m_onceProfile : attachedProfile();
    for (const Profile &profile : m_profiles) {
        if (profile.name == name)
            return profile;
    }
    return active();
}

int Settings::findBook(const QString &absolutePath) const
{
    const QString path = QDir::cleanPath(absolutePath);
    for (int i = 0; i < m_books.size(); ++i) {
        if (fromStored(m_books.at(i).path).compare(path, Qt::CaseInsensitive) == 0)
            return i;
    }
    return -1;
}

QList<Book> Settings::books() const
{
    QList<Book> books = m_books;
    for (Book &book : books)
        book.path = fromStored(book.path);
    return books;
}

bool Settings::hasBook(const QString &absolutePath) const
{
    return findBook(absolutePath) >= 0;
}

void Settings::addBook(const QString &absolutePath)
{
    setPosition(absolutePath, position(absolutePath));
}

void Settings::addBooks(QStringList absolutePaths)
{
    if (absolutePaths.isEmpty())
        return;
    QCollator collator;
    collator.setNumericMode(true); // "Part 2" before "Part 10"
    collator.setCaseSensitivity(Qt::CaseInsensitive);
    std::sort(absolutePaths.begin(), absolutePaths.end(), collator);

    // Every new book goes to the top, so the first one is added last.
    for (auto path = absolutePaths.crbegin(); path != absolutePaths.crend(); ++path) {
        if (!hasBook(*path))
            addBook(*path);
    }
    setCurrentBook(absolutePaths.first());
}

void Settings::removeBook(const QString &absolutePath)
{
    const int index = findBook(absolutePath);
    if (index >= 0)
        m_books.removeAt(index);
}

ReadingPosition Settings::position(const QString &absolutePath) const
{
    const int index = findBook(absolutePath);
    return index >= 0 ? m_books.at(index).position : ReadingPosition();
}

void Settings::setPosition(const QString &absolutePath, const ReadingPosition &position)
{
    Book book;
    const int index = findBook(absolutePath);
    if (index >= 0) {
        book = m_books.takeAt(index);
    } else if (toStored(absolutePath).compare(m_currentBook, Qt::CaseInsensitive) == 0) {
        book = m_newBook;
        m_newBook = {}; // from now on the options are kept in the library
    }
    book.path = toStored(absolutePath);
    book.position = position;
    m_books.prepend(book);
}
