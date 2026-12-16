#ifndef LANGUAGE_H
#define LANGUAGE_H

#include <QList>
#include <QString>
#include <QTranslator>

// Interface language. Strings in the code are English; the other languages are
// translations embedded in the executable.
class Language
{
public:
    struct Info
    {
        QString code; // also the name of the flag and translation files
        QString name; // in the language itself
    };

    static const QList<Info> &supported();
    static bool isSupported(const QString &code);

    // Language of the system interface, English if it is not supported.
    static QString detect();

    // Takes effect at once: all windows receive QEvent::LanguageChange.
    void apply(const QString &code);
    QString current() const { return m_current; }

private:
    QString m_current;
    QTranslator m_application;
    QTranslator m_qt; // buttons of the standard dialogs
};

#endif // LANGUAGE_H
