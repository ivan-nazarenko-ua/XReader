#include "webview.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLockFile>
#include <QMimeDatabase>
#include <QPointer>
#include <QUrl>

#include <atomic>
#include <functional>

#include <windows.h>
#include <shlwapi.h>
#include <wrl/client.h>

#include <WebView2.h>

using Microsoft::WRL::ComPtr;

namespace {

// All requests to this host are answered by the application itself. The
// ".invalid" zone is reserved and never resolves, so nothing can leak out.
const QString Origin = QStringLiteral("https://xreader.invalid/");

const QString DataDirPrefix = QStringLiteral("xreader-cache-");
const QString LockSuffix = QStringLiteral(".lock");

// Implements any WebView2 callback interface on top of a std::function.
template<typename Interface, typename... Args>
class Callback final : public Interface
{
public:
    using Function = std::function<HRESULT(Args...)>;

    Callback(REFIID iid, Function function)
        : m_iid(iid)
        , m_function(std::move(function))
    {
    }

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, void **object) override
    {
        if (!object)
            return E_POINTER;
        if (IsEqualIID(iid, IID_IUnknown) || IsEqualIID(iid, m_iid)) {
            *object = static_cast<Interface *>(this);
            AddRef();
            return S_OK;
        }
        *object = nullptr;
        return E_NOINTERFACE;
    }

    ULONG STDMETHODCALLTYPE AddRef() override { return ++m_references; }

    ULONG STDMETHODCALLTYPE Release() override
    {
        const ULONG left = --m_references;
        if (left == 0)
            delete this;
        return left;
    }

    HRESULT STDMETHODCALLTYPE Invoke(Args... args) override { return m_function(args...); }

private:
    std::atomic<ULONG> m_references{0};
    const IID m_iid;
    Function m_function;
};

using EnvironmentCallback = Callback<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler,
                                     HRESULT, ICoreWebView2Environment *>;
using ControllerCallback = Callback<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler,
                                    HRESULT, ICoreWebView2Controller *>;
using ScriptCallback = Callback<ICoreWebView2AddScriptToExecuteOnDocumentCreatedCompletedHandler,
                                HRESULT, LPCWSTR>;
using ResourceCallback = Callback<ICoreWebView2WebResourceRequestedEventHandler,
                                  ICoreWebView2 *, ICoreWebView2WebResourceRequestedEventArgs *>;
using NavigationCallback = Callback<ICoreWebView2NavigationStartingEventHandler,
                                    ICoreWebView2 *, ICoreWebView2NavigationStartingEventArgs *>;
using NewWindowCallback = Callback<ICoreWebView2NewWindowRequestedEventHandler,
                                   ICoreWebView2 *, ICoreWebView2NewWindowRequestedEventArgs *>;
using MessageCallback = Callback<ICoreWebView2WebMessageReceivedEventHandler,
                                 ICoreWebView2 *, ICoreWebView2WebMessageReceivedEventArgs *>;
using ProcessFailedCallback = Callback<ICoreWebView2ProcessFailedEventHandler,
                                       ICoreWebView2 *, ICoreWebView2ProcessFailedEventArgs *>;

LPCWSTR wide(const QString &text)
{
    return reinterpret_cast<LPCWSTR>(text.utf16());
}

// Takes ownership of a string allocated by WebView2.
QString takeString(LPWSTR text)
{
    const QString result = QString::fromWCharArray(text ? text : L"");
    CoTaskMemFree(text);
    return result;
}

QString errorText(HRESULT result)
{
    return QStringLiteral("HRESULT 0x%1").arg(quint32(result), 8, 16, QLatin1Char('0'));
}

// The DLL is loaded by hand, so a missing file is reported instead of
// preventing the application from starting.
struct Loader
{
    decltype(&CreateCoreWebView2EnvironmentWithOptions) createEnvironment = nullptr;
    decltype(&GetAvailableCoreWebView2BrowserVersionString) browserVersion = nullptr;

    Loader()
    {
        const QString path = QDir::toNativeSeparators(
            QCoreApplication::applicationDirPath() + QStringLiteral("/WebView2Loader.dll"));
        const HMODULE module = LoadLibraryW(wide(path));
        if (!module)
            return;
        createEnvironment = reinterpret_cast<decltype(createEnvironment)>(
            reinterpret_cast<void *>(GetProcAddress(module, "CreateCoreWebView2EnvironmentWithOptions")));
        browserVersion = reinterpret_cast<decltype(browserVersion)>(
            reinterpret_cast<void *>(GetProcAddress(module, "GetAvailableCoreWebView2BrowserVersionString")));
    }

    bool isValid() const { return createEnvironment && browserVersion; }
};

const Loader &loader()
{
    static const Loader instance;
    return instance;
}

// The browser needs a writable profile folder. It is kept on our own drive, in
// "resources", to leave nothing on the computer the program is run on.
class DataDir
{
public:
    QString path(const QString &appDir)
    {
        // If the drive is write-protected, the temporary folder is the only
        // option left; it is cleaned in the same way.
        if (m_path.isEmpty() && !create(appDir + QStringLiteral("/resources")))
            create(QDir::tempPath());
        return m_path;
    }

    void remove()
    {
        if (m_path.isEmpty())
            return;
        // The browser may hold its files for a moment after it has exited.
        for (int attempt = 0; attempt < 20 && !QDir(m_path).removeRecursively(); ++attempt)
            Sleep(100);
        m_lock.reset();
        m_path.clear();
    }

private:
    bool create(const QString &parent)
    {
        const QDir dir(parent);
        removeStale(dir);

        const QString path = dir.filePath(
            DataDirPrefix + QString::number(QCoreApplication::applicationPid()));
        auto lock = std::make_unique<QLockFile>(path + LockSuffix);
        if (!lock->tryLock() || !dir.mkpath(path))
            return false;
        m_lock = std::move(lock);
        m_path = path;
        return true;
    }

    // Folders left after a crash or an unplugged drive, possibly by another
    // computer. Windows does not let anyone delete the lock file of a running
    // instance, which is more reliable here than the process id stored in it.
    static void removeStale(const QDir &dir)
    {
        const QStringList names = dir.entryList({DataDirPrefix + '*'}, QDir::Dirs | QDir::NoDotAndDotDot);
        for (const QString &name : names) {
            const QString lock = dir.filePath(name) + LockSuffix;
            if (!QFile::exists(lock) || QFile::remove(lock))
                QDir(dir.filePath(name)).removeRecursively();
        }
    }

    QString m_path;
    std::unique_ptr<QLockFile> m_lock;
};

DataDir dataDir;
HANDLE browserProcess = nullptr;

void rememberBrowserProcess(ICoreWebView2 *view)
{
    UINT32 id = 0;
    if (FAILED(view->get_BrowserProcessId(&id)))
        return;
    if (browserProcess)
        CloseHandle(browserProcess);
    browserProcess = OpenProcess(SYNCHRONIZE, FALSE, id);
}

} // namespace

struct WebView::Private
{
    Page page;
    WId window = 0;
    QSize size;
    ComPtr<ICoreWebView2Environment> environment;
    ComPtr<ICoreWebView2Controller> controller;
    ComPtr<ICoreWebView2> view;

    // Returns the first error, S_OK if the page is being loaded.
    HRESULT setUp(WebView *owner);
    void applySize();
    HRESULT answerRequest(ICoreWebView2WebResourceRequestedEventArgs *args);
    HRESULT respond(ICoreWebView2WebResourceRequestedEventArgs *args, int status,
                    const QByteArray &body, const QString &contentType);
};

WebView::WebView(QObject *parent)
    : QObject(parent)
    , d(std::make_unique<Private>())
{
}

WebView::~WebView()
{
    if (d->controller)
        d->controller->Close();
}

bool WebView::isAvailable(QString *error)
{
    if (!loader().isValid()) {
        *error = tr("WebView2Loader.dll is missing next to the program or is damaged.");
        return false;
    }
    LPWSTR version = nullptr;
    const HRESULT result = loader().browserVersion(nullptr, &version);
    if (FAILED(result) || takeString(version).isEmpty()) {
        *error = tr("Microsoft Edge WebView2 Runtime is not installed on this computer.\n"
                    "It can be installed for free from the Microsoft website:\n"
                    "https://developer.microsoft.com/microsoft-edge/webview2/");
        return false;
    }
    return true;
}

void WebView::cleanUp()
{
    if (browserProcess) {
        WaitForSingleObject(browserProcess, 5000);
        CloseHandle(browserProcess);
        browserProcess = nullptr;
    }
    dataDir.remove();
}

void WebView::open(WId window, const QSize &size, const Page &page)
{
    d->window = window;
    d->size = size;
    d->page = page;

    // The view may be destroyed before the browser answers.
    const QPointer<WebView> self(this);

    const auto onController = [self](HRESULT result, ICoreWebView2Controller *controller) {
        if (!self) {
            if (controller)
                controller->Close();
            return S_OK;
        }
        if (SUCCEEDED(result) && controller) {
            self->d->controller = controller;
            result = self->d->setUp(self);
        }
        if (FAILED(result))
            emit self->failed(errorText(result));
        return S_OK;
    };

    const auto onEnvironment = [self, onController](HRESULT result, ICoreWebView2Environment *environment) {
        if (!self)
            return S_OK;
        if (SUCCEEDED(result) && environment) {
            self->d->environment = environment;
            const ComPtr<ControllerCallback> callback(new ControllerCallback(
                IID_ICoreWebView2CreateCoreWebView2ControllerCompletedHandler, onController));
            result = environment->CreateCoreWebView2Controller(
                reinterpret_cast<HWND>(self->d->window), callback.Get());
        }
        if (FAILED(result))
            emit self->failed(errorText(result));
        return S_OK;
    };

    const ComPtr<EnvironmentCallback> callback(new EnvironmentCallback(
        IID_ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler, onEnvironment));
    const QString path = QDir::toNativeSeparators(dataDir.path(page.appDir));
    const HRESULT result = loader().createEnvironment(nullptr, wide(path), nullptr, callback.Get());
    if (FAILED(result)) {
        // Keep the contract: failures are always reported asynchronously.
        QMetaObject::invokeMethod(this, [this, result] { emit failed(errorText(result)); },
                                  Qt::QueuedConnection);
    }
}

HRESULT WebView::Private::setUp(WebView *owner)
{
    HRESULT result = controller->get_CoreWebView2(&view);
    if (FAILED(result))
        return result;
    rememberBrowserProcess(view.Get());

    ComPtr<ICoreWebView2Controller2> controller2;
    if (SUCCEEDED(controller->QueryInterface(IID_ICoreWebView2Controller2,
                                             reinterpret_cast<void **>(controller2.GetAddressOf())))) {
        const QColor c = page.background;
        controller2->put_DefaultBackgroundColor(
            {255, BYTE(c.red()), BYTE(c.green()), BYTE(c.blue())});
    }
    applySize();

    ComPtr<ICoreWebView2Settings> settings;
    if (SUCCEEDED(view->get_Settings(&settings))) {
        settings->put_AreDefaultContextMenusEnabled(FALSE);
        settings->put_AreDevToolsEnabled(FALSE);
        settings->put_IsStatusBarEnabled(FALSE);
        settings->put_AreDefaultScriptDialogsEnabled(FALSE);
        settings->put_AreHostObjectsAllowed(FALSE);
    }

    const QPointer<WebView> self(owner);
    EventRegistrationToken token;

    result = view->AddWebResourceRequestedFilter(L"*", COREWEBVIEW2_WEB_RESOURCE_CONTEXT_ALL);
    if (FAILED(result))
        return result;
    const ComPtr<ResourceCallback> onResource(new ResourceCallback(
        IID_ICoreWebView2WebResourceRequestedEventHandler,
        [self](ICoreWebView2 *, ICoreWebView2WebResourceRequestedEventArgs *args) {
            return self ? self->d->answerRequest(args) : S_OK;
        }));
    result = view->add_WebResourceRequested(onResource.Get(), &token);
    if (FAILED(result))
        return result;

    // Links lead nowhere: only the book page itself may be loaded.
    const ComPtr<NavigationCallback> onNavigation(new NavigationCallback(
        IID_ICoreWebView2NavigationStartingEventHandler,
        [](ICoreWebView2 *, ICoreWebView2NavigationStartingEventArgs *args) {
            LPWSTR uri = nullptr;
            args->get_Uri(&uri);
            if (takeString(uri) != Origin)
                args->put_Cancel(TRUE);
            return S_OK;
        }));
    view->add_NavigationStarting(onNavigation.Get(), &token);

    const ComPtr<NewWindowCallback> onNewWindow(new NewWindowCallback(
        IID_ICoreWebView2NewWindowRequestedEventHandler,
        [](ICoreWebView2 *, ICoreWebView2NewWindowRequestedEventArgs *args) {
            return args->put_Handled(TRUE);
        }));
    view->add_NewWindowRequested(onNewWindow.Get(), &token);

    const ComPtr<MessageCallback> onMessage(new MessageCallback(
        IID_ICoreWebView2WebMessageReceivedEventHandler,
        [self](ICoreWebView2 *, ICoreWebView2WebMessageReceivedEventArgs *args) {
            LPWSTR text = nullptr;
            if (SUCCEEDED(args->TryGetWebMessageAsString(&text))) {
                const QString message = takeString(text);
                if (self)
                    emit self->messageReceived(message);
            }
            return S_OK;
        }));
    view->add_WebMessageReceived(onMessage.Get(), &token);

    const ComPtr<ProcessFailedCallback> onProcessFailed(new ProcessFailedCallback(
        IID_ICoreWebView2ProcessFailedEventHandler,
        [self](ICoreWebView2 *, ICoreWebView2ProcessFailedEventArgs *args) {
            COREWEBVIEW2_PROCESS_FAILED_KIND kind;
            if (FAILED(args->get_ProcessFailedKind(&kind)))
                return S_OK;
            // Helper processes (GPU and so on) are restarted by the browser.
            const bool fatal = kind == COREWEBVIEW2_PROCESS_FAILED_KIND_BROWSER_PROCESS_EXITED
                               || kind == COREWEBVIEW2_PROCESS_FAILED_KIND_RENDER_PROCESS_EXITED;
            if (fatal && self) {
                QMetaObject::invokeMethod(self, [self] {
                    emit self->failed(WebView::tr("The WebView2 process has ended unexpectedly."));
                }, Qt::QueuedConnection);
            }
            return S_OK;
        }));
    view->add_ProcessFailed(onProcessFailed.Get(), &token);

    // The page must not start before its script is registered.
    const ComPtr<ScriptCallback> onScript(new ScriptCallback(
        IID_ICoreWebView2AddScriptToExecuteOnDocumentCreatedCompletedHandler,
        [self](HRESULT, LPCWSTR) {
            if (!self || !self->d->view)
                return S_OK;
            const HRESULT navigated = self->d->view->Navigate(wide(Origin));
            if (FAILED(navigated))
                emit self->failed(errorText(navigated));
            else
                self->setFocus();
            return S_OK;
        }));
    return view->AddScriptToExecuteOnDocumentCreated(wide(page.script), onScript.Get());
}

HRESULT WebView::Private::answerRequest(ICoreWebView2WebResourceRequestedEventArgs *args)
{
    ComPtr<ICoreWebView2WebResourceRequest> request;
    HRESULT result = args->get_Request(&request);
    if (FAILED(result))
        return result;
    LPWSTR rawUri = nullptr;
    request->get_Uri(&rawUri);
    const QString uri = takeString(rawUri);

    if (uri == Origin)
        return respond(args, 200, page.html, QStringLiteral("text/html; charset=utf-8"));

    if (uri.startsWith(QLatin1String("data:")))
        return S_OK;

    if (uri.startsWith(Origin)) {
        const QString resources = page.appDir + QStringLiteral("/resources/");
        const QString path = QDir::cleanPath(page.appDir + QUrl(uri).path(QUrl::FullyDecoded));
        QFile file(path);
        if (path.startsWith(resources, Qt::CaseInsensitive) && QFileInfo(path).isFile()
            && file.open(QIODevice::ReadOnly)) {
            const QString type = QMimeDatabase().mimeTypeForFile(path).name();
            return respond(args, 200, file.readAll(), type);
        }
    }
    return respond(args, 404, {}, QStringLiteral("text/plain"));
}

HRESULT WebView::Private::respond(ICoreWebView2WebResourceRequestedEventArgs *args, int status,
                                  const QByteArray &body, const QString &contentType)
{
    ComPtr<IStream> stream;
    if (!body.isEmpty()) {
        stream.Attach(SHCreateMemStream(reinterpret_cast<const BYTE *>(body.constData()),
                                        UINT(body.size())));
        if (!stream)
            return E_OUTOFMEMORY;
    }
    const QString headers = QStringLiteral("Content-Type: %1\r\nCache-Control: no-store").arg(contentType);
    ComPtr<ICoreWebView2WebResourceResponse> response;
    const HRESULT result = environment->CreateWebResourceResponse(
        stream.Get(), status, status == 200 ? L"OK" : L"Not Found", wide(headers), &response);
    return SUCCEEDED(result) ? args->put_Response(response.Get()) : result;
}

void WebView::Private::applySize()
{
    if (controller)
        controller->put_Bounds({0, 0, LONG(size.width()), LONG(size.height())});
}

void WebView::resize(const QSize &size)
{
    d->size = size;
    d->applySize();
}

void WebView::setFocus()
{
    if (d->controller)
        d->controller->MoveFocus(COREWEBVIEW2_MOVE_FOCUS_REASON_PROGRAMMATIC);
}

void WebView::notifyMoved()
{
    if (d->controller)
        d->controller->NotifyParentWindowPositionChanged();
}
