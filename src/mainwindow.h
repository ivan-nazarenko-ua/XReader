#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include "backgroundstore.h"
#include "settings.h"

#include <QMainWindow>
#include <QPointer>
#include <QTimer>

#include <functional>
#include <memory>

class Language;
class QCheckBox;
class QDoubleSpinBox;
class QPushButton;
class ReaderWindow;

QT_BEGIN_NAMESPACE
namespace Ui {
class MainWindow;
}
QT_END_NAMESPACE

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    // imagesEditable: false if the "resources" folder cannot be written.
    MainWindow(Settings &settings, Language &language, const BackgroundStore &backgrounds, bool imagesEditable);
    ~MainWindow() override;

protected:
    void closeEvent(QCloseEvent *event) override;
    void changeEvent(QEvent *event) override;

private:
    void createLanguageButtons();
    void bindColor(QPushButton *button, QString Profile::*field);
    void bindSize(QDoubleSpinBox *spin, double Profile::*field);
    void bindCheck(QCheckBox *check, bool Profile::*field);

    void showTexts(); // everything that depends on the language
    void updateProfiles();
    void showProfile();
    void showPreview();
    void updateResetButtons();
    void showLibrary(); // also calls showBook()
    void showBook();
    void showBookProfile();

    void createProfile();
    void renameProfile();
    void deleteProfile();
    void chooseImage();
    void removeImage();
    void chooseBook();
    void addBooks(); // several at once, without opening them
    void selectBook(); // the one highlighted in the library becomes current
    void deleteBook();

    QString bookDir() const; // where the dialogs look for books
    bool canRead() const;
    void read(); // from the saved position, if there is one
    void closeReader();
    // buildPage makes the page that is being read, but with another profile.
    void exportBook(const QString &book, const Profile &profile,
                    const std::function<QString(const Profile &)> &buildPage);
    bool loadTemplate(const QString &name, QString *text);

    void save();
    QStringList otherImages() const;

    std::unique_ptr<Ui::MainWindow> ui;
    Settings &m_settings;
    Language &m_language;
    const BackgroundStore &m_backgrounds;
    const bool m_imagesEditable;
    QString m_imageDir; // where the last image was picked, until exit
    QString m_exportDir; // where the last book was exported, until exit
    bool m_saveFailed = false;
    QPointer<ReaderWindow> m_reader;
    QTimer m_positionTimer; // limits the number of writes while reading
};

#endif // MAINWINDOW_H
