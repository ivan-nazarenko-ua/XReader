#include "dialogs.h"

#include <QColorDialog>
#include <QCoreApplication>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QLineEdit>
#include <QPointer>
#include <QPushButton>
#include <QUrl>

namespace {

// An empty fileName means that an existing file is to be opened.
QString runFileDialog(QWidget *parent, const QString &title, const QString &directory,
                      const QString &fileName, const QString &filter)
{
    // The system dialog writes the selected file to the registry, so the Qt one
    // is used. That one saves its history to the registry too, but only in the
    // destructor. Therefore a single dialog is reused and deliberately never
    // deleted: it must have no parent whenever it is not on the screen.
    static QPointer<QFileDialog> dialog;
    if (!dialog) {
        dialog = new QFileDialog;
        dialog->setOption(QFileDialog::DontUseNativeDialog);
        dialog->setOption(QFileDialog::DontConfirmOverwrite);
        dialog->setSidebarUrls({QUrl(QStringLiteral("file:")), // the list of drives
                                QUrl::fromLocalFile(QDir::homePath()),
                                QUrl::fromLocalFile(QCoreApplication::applicationDirPath())});
        dialog->resize(800, 500);
    }

    dialog->setParent(parent, dialog->windowFlags());
    dialog->setWindowTitle(title);
    dialog->setAcceptMode(fileName.isEmpty() ? QFileDialog::AcceptOpen : QFileDialog::AcceptSave);
    dialog->setFileMode(fileName.isEmpty() ? QFileDialog::ExistingFile : QFileDialog::AnyFile);
    dialog->setNameFilter(filter);
    dialog->setDirectory(directory);
    // Forget the file picked last time; selectFile() cannot do that.
    const QList<QLineEdit *> edits = dialog->findChildren<QLineEdit *>(QStringLiteral("fileNameEdit"));
    for (QLineEdit *edit : edits)
        edit->clear();
    if (!fileName.isEmpty())
        dialog->selectFile(fileName);

    const bool accepted = dialog->exec() == QDialog::Accepted;
    if (!dialog)
        return {};
    const QStringList files = dialog->selectedFiles();
    dialog->setParent(nullptr, dialog->windowFlags());
    return accepted && !files.isEmpty() ? files.first() : QString();
}

} // namespace

QString Dialogs::pickFile(QWidget *parent, const QString &title, const QString &directory,
                          const QString &filter)
{
    return runFileDialog(parent, title, directory, {}, filter);
}

QString Dialogs::pickSaveFile(QWidget *parent, const QString &title, const QString &suggested,
                              const QString &filter)
{
    const QFileInfo info(suggested);
    return runFileDialog(parent, title, info.path(), info.fileName(), filter);
}

QColor Dialogs::pickColor(QWidget *parent, const QColor &initial)
{
    QColorDialog dialog(initial, parent);
    dialog.setOption(QColorDialog::DontUseNativeDialog);

    // Qt saves custom colors to the registry at exit. Close both ways to add
    // one: the button and dropping a color onto the palette.
    // A variable hides this string from lupdate: the translation belongs to Qt.
    const char *const addText = "&Add to Custom Colors";
    const QString addButton = QCoreApplication::translate("QColorDialog", addText);
    const QList<QWidget *> children = dialog.findChildren<QWidget *>();
    for (QWidget *child : children) {
        child->setAcceptDrops(false);
        const auto button = qobject_cast<QPushButton *>(child);
        if (button && button->text() == addButton)
            button->hide();
    }
    return dialog.exec() == QDialog::Accepted ? dialog.selectedColor() : QColor();
}
