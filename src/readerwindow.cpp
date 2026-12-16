#include "readerwindow.h"

#include <QApplication>
#include <QCloseEvent>
#include <QCursor>
#include <QFile>
#include <QMenu>

#include <windows.h>

namespace {

QString pageScript(const ReadingPosition &start)
{
    QFile file(QStringLiteral(":/reader.js"));
    if (!file.open(QIODevice::ReadOnly))
        return {};
    QString script = QString::fromUtf8(file.readAll());
    return script.replace(QStringLiteral("/*START*/ {block: 0, offset: 0}"),
                          QStringLiteral("{block: %1, offset: %2}")
                              .arg(start.block)
                              .arg(start.offset, 0, 'f', 4));
}

} // namespace

ReaderWindow::ReaderWindow(const QString &title, const QString &html, const QColor &background,
                           const QString &appDir, const ReadingPosition &start)
    : m_view(new WebView(this))
    , m_menu(new QMenu(this))
{
    setWindowTitle(title);
    QPalette colors = palette();
    colors.setColor(QPalette::Window, background);
    setPalette(colors);
    resize(1000, 750);

    m_menu->addAction(tr("Export the book…"), this, &ReaderWindow::exportRequested);
    connect(m_menu, &QMenu::aboutToHide, m_view, &WebView::setFocus);

    connect(m_view, &WebView::messageReceived, this, &ReaderWindow::onMessage);
    connect(m_view, &WebView::failed, this, &ReaderWindow::failed);
    m_view->open(winId(), physicalSize(), {html.toUtf8(), pageScript(start), background, appDir});
}

QSize ReaderWindow::physicalSize() const
{
    return (QSizeF(size()) * devicePixelRatioF()).toSize();
}

void ReaderWindow::onMessage(const QString &message)
{
    // The page belongs to another process, so a modal dialog does not block it.
    if (QApplication::activeModalWidget())
        return;

    if (message == QLatin1String("context-menu")) {
        showMenu();
    } else if (message == QLatin1String("toggle-fullscreen")) {
        setFullScreen(!isFullScreen());
    } else if (message == QLatin1String("leave-fullscreen")) {
        setFullScreen(false);
    } else if (message.startsWith(QLatin1String("position "))) {
        const QStringList parts = message.split(u' ');
        if (parts.size() != 5)
            return;
        ReadingPosition position;
        position.block = parts.at(1).toInt();
        position.offset = parts.at(2).toDouble();
        position.finished = parts.at(3) == QLatin1String("1");
        position.progress = qBound(0.0, parts.at(4).toDouble(), 1.0);
        emit positionChanged(position);
    }
}

void ReaderWindow::setFullScreen(bool on)
{
    // Only this flag changes, so a maximized window is restored as maximized.
    setWindowState(windowState().setFlag(Qt::WindowFullScreen, on));
}

void ReaderWindow::showMenu()
{
    // The keyboard focus is in the browser; take it, so that Esc and the arrow
    // keys work in the menu.
    SetFocus(reinterpret_cast<HWND>(winId()));
    m_menu->popup(QCursor::pos());
}

void ReaderWindow::closeEvent(QCloseEvent *event)
{
    event->accept();
    emit closed();
}

void ReaderWindow::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    m_view->resize(physicalSize());
}

void ReaderWindow::moveEvent(QMoveEvent *event)
{
    QWidget::moveEvent(event);
    m_view->notifyMoved();
}

void ReaderWindow::changeEvent(QEvent *event)
{
    QWidget::changeEvent(event);
    if (event->type() == QEvent::ActivationChange && isActiveWindow())
        m_view->setFocus();
}
