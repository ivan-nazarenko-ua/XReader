#include "backgroundstore.h"
#include "language.h"
#include "mainwindow.h"
#include "pagebuilder.h"
#include "settings.h"
#include "webview.h"

#include <QApplication>
#include <QDir>
#include <QFile>
#include <QImageReader>
#include <QMessageBox>
#include <QPushButton>

namespace {

// Gives the startup messages a translation context.
class Startup
{
    Q_DECLARE_TR_FUNCTIONS(Startup)

public:
    static bool loadSettings(Settings &settings, Language &language);
    static bool prepareBackgrounds(BackgroundStore &backgrounds);
};

// Returns false if the program cannot or should not continue.
bool Startup::loadSettings(Settings &settings, Language &language)
{
    const QString path = QDir::toNativeSeparators(settings.filePath());
    const Settings::LoadResult loaded = settings.load();

    // Must be known before the first message. The detected language is not
    // saved: until the user picks one, it follows the computer.
    language.apply(Language::isSupported(settings.language()) ? settings.language()
                                                              : Language::detect());

    switch (loaded) {
    case Settings::LoadResult::Ok:
        return true;

    case Settings::LoadResult::Created:
        break;

    case Settings::LoadResult::Unreadable:
        QMessageBox::critical(nullptr, QStringLiteral("XReader"), tr("Cannot open the settings file:\n%1").arg(path));
        return false;

    case Settings::LoadResult::Broken: {
        QMessageBox box(QMessageBox::Critical, QStringLiteral("XReader"),
                        tr("The settings file is damaged and cannot be read:\n%1").arg(path));
        QPushButton *recreate = box.addButton(tr("Delete and create a new one"), QMessageBox::DestructiveRole);
        QPushButton *quit = box.addButton(tr("Quit"), QMessageBox::RejectRole);
        box.setDefaultButton(quit);
        box.setEscapeButton(quit);
        box.exec();
        if (box.clickedButton() != recreate)
            return false;
        QFile::remove(settings.filePath());
        break;
    }

    case Settings::LoadResult::ActiveProfileMissing:
        QMessageBox::warning(nullptr, QStringLiteral("XReader"),
                             tr("The active profile from the settings file was not found.\nThe profile “%1” is used instead.")
                                 .arg(settings.active().name));
        break;
    }

    QString error;
    if (!settings.save(&error)) {
        QMessageBox::warning(nullptr, QStringLiteral("XReader"),
                             tr("Cannot save the settings to the file\n%1\n%2").arg(path, error));
    }
    return true;
}

bool Startup::prepareBackgrounds(BackgroundStore &backgrounds)
{
    if (backgrounds.prepare())
        return true;
    QMessageBox::warning(nullptr, QStringLiteral("XReader"),
                         tr("Cannot create the resources folder next to the program or write to it.\n"
                            "Background images cannot be changed."));
    return false;
}

} // namespace

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    QCoreApplication::setApplicationVersion(QStringLiteral(XREADER_VERSION));
    QImageReader::setAllocationLimit(1024); // MB, large photos are fine as a background

    const QString appDir = QCoreApplication::applicationDirPath();
    Settings settings(appDir);
    settings.setDefaults(PageBuilder::loadDefaultProfile(appDir));
    Language language;
    if (!Startup::loadSettings(settings, language))
        return 0;

    BackgroundStore backgrounds(appDir);
    const bool imagesEditable = Startup::prepareBackgrounds(backgrounds);

    int result = 0;
    {
        MainWindow window(settings, language, backgrounds, imagesEditable);
        window.show();
        result = QApplication::exec();
    }
    WebView::cleanUp();
    return result;
}
