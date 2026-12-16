#ifndef BACKGROUNDSTORE_H
#define BACKGROUNDSTORE_H

#include <QString>
#include <QStringList>

// Manages copies of background images in the "resources" folder next to the
// executable. Only files inside that folder are ever modified or deleted; the
// user's original pictures stay untouched.
class BackgroundStore
{
public:
    explicit BackgroundStore(const QString &appDir);

    // Creates the folder if needed. Returns false if images cannot be stored.
    bool prepare();

    // Copies sourceFile into the store and removes the image it replaces.
    // current: the profile's present image, inUse: images of other profiles,
    // which must stay intact. Both are relative paths as kept in a profile.
    // Returns the new relative path or an empty string on failure.
    QString replace(const QString &sourceFile, const QString &current,
                    const QStringList &inUse, QString *error = nullptr) const;

    // Copies an image of the store under a new random name.
    QString duplicate(const QString &image) const;

    void remove(const QString &image, const QStringList &inUse) const;

    // Absolute path, or an empty string if the path points outside the store.
    QString absolutePath(const QString &image) const;

private:
    QString randomName() const;

    QString m_appDir;
    QString m_dir;
};

#endif // BACKGROUNDSTORE_H
