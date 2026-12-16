#ifndef READERWINDOW_H
#define READERWINDOW_H

#include "settings.h"
#include "webview.h"

#include <QWidget>

class QMenu;

// Top-level window with a book. A double click or F11 toggles full screen, Esc
// leaves it. A right click opens a menu.
class ReaderWindow : public QWidget
{
    Q_OBJECT

public:
    ReaderWindow(const QString &title, const QString &html, const QColor &background,
                 const QString &appDir, const ReadingPosition &start);

signals:
    void positionChanged(const ReadingPosition &position);
    void exportRequested();
    void failed(const QString &error);
    void closed();

protected:
    void closeEvent(QCloseEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void moveEvent(QMoveEvent *event) override;
    void changeEvent(QEvent *event) override;

private:
    QSize physicalSize() const;
    void onMessage(const QString &message);
    void setFullScreen(bool on);
    void showMenu();

    WebView *m_view;
    QMenu *m_menu;
};

#endif // READERWINDOW_H
