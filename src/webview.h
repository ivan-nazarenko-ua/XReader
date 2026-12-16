#ifndef WEBVIEW_H
#define WEBVIEW_H

#include <QByteArray>
#include <QColor>
#include <QObject>
#include <QSize>
#include <QString>
#include <qwindowdefs.h>

#include <memory>

// Thin wrapper around Microsoft Edge WebView2 that shows one in-memory HTML
// page inside a native window. The page can load files only from the
// "resources" folder of the application; everything else is blocked.
class WebView : public QObject
{
    Q_OBJECT

public:
    struct Page
    {
        QByteArray html;    // UTF-8
        QString script;     // runs before the page is parsed
        QColor background;  // shown until the page is rendered
        QString appDir;
    };

    explicit WebView(QObject *parent = nullptr);
    ~WebView() override;

    // Checks that both the loader DLL and the Edge runtime are present.
    static bool isAvailable(QString *error);

    // Waits for the browser process and deletes its temporary data. Call once
    // before the application exits.
    static void cleanUp();

    // Creation is asynchronous; failed() is emitted if it does not succeed.
    void open(WId window, const QSize &size, const Page &page);

    void resize(const QSize &size); // in physical pixels
    void setFocus();
    void notifyMoved();

signals:
    void messageReceived(const QString &message);
    void failed(const QString &error);

private:
    struct Private;
    std::unique_ptr<Private> d;
};

#endif // WEBVIEW_H
