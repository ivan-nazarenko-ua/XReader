#include "backgroundstore.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRandomGenerator>
#include <QTemporaryFile>

namespace {

bool samePath(const QString &a, const QString &b)
{
    return a.compare(b, Qt::CaseInsensitive) == 0;
}

// True if both paths lead to the same existing file.
bool sameFile(const QString &a, const QString &b)
{
    const QString canonicalA = QFileInfo(a).canonicalFilePath();
    return !canonicalA.isEmpty() && samePath(canonicalA, QFileInfo(b).canonicalFilePath());
}

QString imagePath(const QString &name, const QString &suffix)
{
    return QStringLiteral("resources/%1.%2").arg(name, suffix);
}

// A copy inherits the read-only attribute and could not be replaced later.
void makeWritable(QFile &file)
{
    file.setPermissions(file.permissions() | QFile::WriteOwner | QFile::WriteUser);
}

} // namespace

BackgroundStore::BackgroundStore(const QString &appDir)
    : m_appDir(QDir::cleanPath(appDir))
    , m_dir(m_appDir + QStringLiteral("/resources"))
{
}

bool BackgroundStore::prepare()
{
    if (!QDir().mkpath(m_dir))
        return false;
    // The folder may exist on a write-protected drive.
    QTemporaryFile probe(m_dir + QStringLiteral("/XXXXXX.tmp"));
    return probe.open();
}

QString BackgroundStore::absolutePath(const QString &image) const
{
    if (image.isEmpty())
        return {};
    const QString path = QDir::cleanPath(QDir(m_appDir).absoluteFilePath(image));
    const bool inside = samePath(QFileInfo(path).path(), m_dir);
    return inside ? path : QString();
}

QString BackgroundStore::randomName() const
{
    const QDir dir(m_dir);
    QString name;
    do {
        name.clear();
        for (int i = 0; i < 8; ++i)
            name += QChar(u'a' + QRandomGenerator::global()->bounded(26));
    } while (!dir.entryList({name + QStringLiteral(".*")}, QDir::Files).isEmpty());
    return name;
}

QString BackgroundStore::replace(const QString &sourceFile, const QString &current,
                                 const QStringList &inUse, QString *error) const
{
    const QString oldPath = absolutePath(current);
    if (!oldPath.isEmpty() && sameFile(sourceFile, oldPath))
        return current;

    const QString suffix = QFileInfo(sourceFile).suffix().toLower();

    // Keep the profile's file name unless that would overwrite a foreign file.
    QString name = oldPath.isEmpty() ? QString() : QFileInfo(oldPath).completeBaseName();
    if (!name.isEmpty()) {
        const QString candidate = m_appDir + '/' + imagePath(name, suffix);
        const bool shared = inUse.contains(current, Qt::CaseInsensitive);
        if (shared || (!samePath(candidate, oldPath) && QFile::exists(candidate)))
            name.clear();
    }
    if (name.isEmpty())
        name = randomName();

    const QString image = imagePath(name, suffix);
    const QString target = m_appDir + '/' + image;
    const QString temporary = target + QStringLiteral(".tmp");

    // Copy first, so that a failure leaves the old image in place.
    QFile::remove(temporary);
    QFile source(sourceFile);
    if (!source.copy(temporary)) {
        if (error)
            *error = source.errorString();
        QFile::remove(temporary);
        return {};
    }
    QFile copy(temporary);
    makeWritable(copy);

    remove(current, inUse);
    if (!copy.rename(target)) {
        if (error)
            *error = copy.errorString();
        QFile::remove(temporary);
        return {};
    }
    return image;
}

QString BackgroundStore::duplicate(const QString &image) const
{
    const QString path = absolutePath(image);
    if (path.isEmpty())
        return {};
    const QString copy = imagePath(randomName(), QFileInfo(path).suffix().toLower());
    return QFile::copy(path, m_appDir + '/' + copy) ? copy : QString();
}

void BackgroundStore::remove(const QString &image, const QStringList &inUse) const
{
    const QString path = absolutePath(image);
    if (!path.isEmpty() && !inUse.contains(image, Qt::CaseInsensitive))
        QFile::remove(path);
}
