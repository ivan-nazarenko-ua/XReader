#include "language.h"

#include <QCoreApplication>
#include <QLibraryInfo>
#include <QLocale>

const QList<Language::Info> &Language::supported()
{
    static const QList<Info> languages{
        {QStringLiteral("uk"), QStringLiteral("Українська")},
        {QStringLiteral("en"), QStringLiteral("English")},
        {QStringLiteral("fr"), QStringLiteral("Français")},
    };
    return languages;
}

bool Language::isSupported(const QString &code)
{
    for (const Info &language : supported()) {
        if (language.code == code)
            return true;
    }
    return false;
}

QString Language::detect()
{
    // The language of the system interface, not of the regional formats.
    const QString tag = QLocale::system().uiLanguages().value(0);
    const QString code = tag.section(u'-', 0, 0).toLower();
    return isSupported(code) ? code : QStringLiteral("en");
}

void Language::apply(const QString &code)
{
    QCoreApplication::removeTranslator(&m_application);
    QCoreApplication::removeTranslator(&m_qt);
    m_current = code;

    // The later a translator is installed, the higher its priority. There are
    // no files for English: that is what the code and Qt itself contain.
    const QString path = QLibraryInfo::path(QLibraryInfo::TranslationsPath);
    if (m_qt.load(QStringLiteral("qtbase_") + code, path) // Qt installation
        || m_qt.load(QStringLiteral("qt_") + code, path)) // made by windeployqt
        QCoreApplication::installTranslator(&m_qt);
    if (m_application.load(QStringLiteral(":/i18n/xreader_") + code))
        QCoreApplication::installTranslator(&m_application);
}
