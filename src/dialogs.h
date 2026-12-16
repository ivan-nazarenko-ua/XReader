#ifndef DIALOGS_H
#define DIALOGS_H

#include <QColor>
#include <QString>
#include <QStringList>

class QWidget;

// Standard dialogs that leave nothing in the registry of the host computer.
namespace Dialogs {

// Asks for an existing file. Returns an empty string if the user cancels.
QString pickFile(QWidget *parent, const QString &title, const QString &directory,
                 const QString &filter);

// The same for one or more files of one folder.
QStringList pickFiles(QWidget *parent, const QString &title, const QString &directory,
                      const QString &filter);

// Asks where to save a file; suggested is a full path. It does not ask about
// overwriting: the caller may change the name or write several files.
QString pickSaveFile(QWidget *parent, const QString &title, const QString &suggested,
                     const QString &filter);

// Returns an invalid color if the user cancels.
QColor pickColor(QWidget *parent, const QColor &initial);

} // namespace Dialogs

#endif // DIALOGS_H
