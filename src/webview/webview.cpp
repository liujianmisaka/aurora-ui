// Aurora UI: WebView2 widget implementation (optional SDK).
module;

#include <windows.h>
#include <objbase.h>
#include <rpc.h>
#include <wrl/client.h>

#if defined(AURORA_HAS_WEBVIEW2)
#ifndef interface
#define interface struct
#endif
#include <WebView2.h>
#endif

module aurora.webview;

import std;
import aurora.core;
import aurora.ui;

namespace aurora {

struct WebView::Impl {
    WebView* owner = nullptr;
    bool available = false;
    std::atomic<bool> ready{false};
    std::atomic<bool> environment_creating{false};
    std::atomic<bool> controller_creating{false};
    std::string pending_url;
    std::string pending_html;
    std::string url;
#if defined(AURORA_HAS_WEBVIEW2)
    ICoreWebView2Environment* environment = nullptr;
    ICoreWebView2Controller* controller = nullptr;
    ICoreWebView2* webview = nullptr;
    ICoreWebView2EnvironmentOptions* options = nullptr;
#endif
};

namespace {

#if defined(AURORA_HAS_WEBVIEW2)

// Resolve the optional loader from the application directory. Keeping this
// handle for the process lifetime also covers outstanding COM callbacks.
struct BrowserLoader {
    HMODULE module = ::LoadLibraryExW(L"WebView2Loader.dll", nullptr, LOAD_LIBRARY_SEARCH_APPLICATION_DIR);
    template <typename Function>
    Function resolve(const char* name) const noexcept {
        return module ? std::bit_cast<Function>(::GetProcAddress(module, name)) : nullptr;
    }
    decltype(&::GetAvailableCoreWebView2BrowserVersionString) version =
        resolve<decltype(version)>("GetAvailableCoreWebView2BrowserVersionString");
    decltype(&::CreateCoreWebView2EnvironmentWithOptions) create =
        resolve<decltype(create)>("CreateCoreWebView2EnvironmentWithOptions");
};

const BrowserLoader& browserLoader() {
    static const BrowserLoader loader;
    return loader;
}

void updateBounds(WebView& view, ICoreWebView2Controller& controller) {
    const Point origin = view.mapToWindow({0.0f, 0.0f});
    const float scale = view.window()->scale();
    RECT bounds{static_cast<LONG>(origin.x * scale), static_cast<LONG>(origin.y * scale),
                static_cast<LONG>((origin.x + view.rect().width) * scale),
                static_cast<LONG>((origin.y + view.rect().height) * scale)};
    (void)controller.put_Bounds(bounds);
}

void createController(std::shared_ptr<WebView::Impl> impl);

class EnvironmentHandler final : public ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler {
public:
    explicit EnvironmentHandler(std::shared_ptr<WebView::Impl> impl) : impl_(std::move(impl)) {}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, void** object) override {
        if (object == nullptr) {
            return E_INVALIDARG;
        }
        *object = nullptr;
        if (iid == __uuidof(IUnknown) ||
            iid == __uuidof(ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler)) {
            *object = static_cast<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler*>(this);
            AddRef();
            return S_OK;
        }
        return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++references_; }
    ULONG STDMETHODCALLTYPE Release() override {
        const ULONG remaining = --references_;
        if (remaining == 0) {
            delete this;
        }
        return remaining;
    }
    HRESULT STDMETHODCALLTYPE Invoke(HRESULT result, ICoreWebView2Environment* environment) override {
        impl_->environment_creating.store(false);
        if (FAILED(result) || environment == nullptr || impl_ == nullptr ||
            impl_->owner == nullptr) {
            return S_OK;
        }
        impl_->environment = environment;
        environment->AddRef();
        createController(impl_);
        return S_OK;
    }

private:
    ULONG references_ = 1;
    std::shared_ptr<WebView::Impl> impl_;
};

class ControllerHandler final : public ICoreWebView2CreateCoreWebView2ControllerCompletedHandler {
public:
    explicit ControllerHandler(std::shared_ptr<WebView::Impl> impl) : impl_(std::move(impl)) {}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, void** object) override {
        if (object == nullptr) {
            return E_INVALIDARG;
        }
        *object = nullptr;
        if (iid == __uuidof(IUnknown) ||
            iid == __uuidof(ICoreWebView2CreateCoreWebView2ControllerCompletedHandler)) {
            *object =
                static_cast<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler*>(this);
            AddRef();
            return S_OK;
        }
        return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++references_; }
    ULONG STDMETHODCALLTYPE Release() override {
        const ULONG remaining = --references_;
        if (remaining == 0) {
            delete this;
        }
        return remaining;
    }
    HRESULT STDMETHODCALLTYPE Invoke(HRESULT result, ICoreWebView2Controller* controller) override {
        impl_->controller_creating.store(false);
        if (FAILED(result) || controller == nullptr || impl_ == nullptr ||
            impl_->owner == nullptr) {
            return S_OK;
        }
        impl_->controller = controller;
        controller->AddRef();
        if (FAILED(controller->get_CoreWebView2(&impl_->webview)) || impl_->webview == nullptr) {
            controller->Close();
            controller->Release();
            impl_->controller = nullptr;
            return S_OK;
        }
        if (impl_->owner->window()) updateBounds(*impl_->owner, *controller);
        impl_->ready.store(true);
        if (!impl_->pending_url.empty()) {
            const std::wstring url = utf8ToWide(impl_->pending_url);
            (void)impl_->webview->Navigate(url.c_str());
            impl_->url = impl_->pending_url;
            impl_->pending_url.clear();
        } else if (!impl_->pending_html.empty()) {
            const std::wstring html = utf8ToWide(impl_->pending_html);
            (void)impl_->webview->NavigateToString(html.c_str());
            impl_->pending_html.clear();
        }
        // A listener may destroy the widget and its controller.
        if (impl_->owner) impl_->owner->readyChanged.emit(true);
        return S_OK;
    }

private:
    ULONG references_ = 1;
    std::shared_ptr<WebView::Impl> impl_;
};

void createController(std::shared_ptr<WebView::Impl> impl) {
    if (!impl || impl->environment == nullptr || impl->controller != nullptr ||
        impl->owner == nullptr) {
        return;
    }
    if (impl->controller_creating.exchange(true)) {
        return;
    }
    Window* window = impl->owner->window();
    if (window == nullptr) {
        impl->controller_creating.store(false);
        return;
    }
    HWND parent = static_cast<HWND>(window->nativeHandle());
    if (parent == nullptr) {
        impl->controller_creating.store(false);
        return;
    }
    auto* handler = new ControllerHandler(impl);
    const HRESULT result = impl->environment->CreateCoreWebView2Controller(
        parent, static_cast<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler*>(handler));
    if (FAILED(result)) {
        impl->controller_creating.store(false);
    }
    handler->Release();
}

#endif  // AURORA_HAS_WEBVIEW2

}  // namespace

WebView::WebView() : Widget("WebView"), impl_(std::make_shared<Impl>()) {
    impl_->owner = this;
    impl_->available = false;
#if defined(AURORA_HAS_WEBVIEW2)
    wchar_t* version = nullptr;
    const auto& loader = browserLoader();
    if (loader.version && loader.create && SUCCEEDED(loader.version(nullptr, &version)) &&
        version != nullptr) {
        impl_->available = true;
        ::CoTaskMemFree(version);
    }
#endif
}

WebView::~WebView() {
    impl_->owner = nullptr;
#if defined(AURORA_HAS_WEBVIEW2)
    if (impl_->webview != nullptr) {
        impl_->webview->Release();
        impl_->webview = nullptr;
    }
    if (impl_->controller != nullptr) {
        (void)impl_->controller->Close();
        impl_->controller->Release();
        impl_->controller = nullptr;
    }
    if (impl_->environment != nullptr) {
        impl_->environment->Release();
        impl_->environment = nullptr;
    }
#endif
}

bool WebView::isAvailable() const {
    return impl_->available;
}

bool WebView::isReady() const {
    return impl_->ready;
}

std::string WebView::currentUrl() const {
    return impl_->url;
}

void WebView::navigate(std::string url) {
    if (!impl_->ready) {
        impl_->pending_url = std::move(url);
        return;
    }
#if defined(AURORA_HAS_WEBVIEW2)
    if (impl_->webview != nullptr) {
        impl_->url = std::move(url);
        const std::wstring wide = utf8ToWide(impl_->url);
        (void)impl_->webview->Navigate(wide.c_str());
    }
#else
    (void)url;
#endif
}

void WebView::setHtml(std::string html) {
    if (!impl_->ready) {
        impl_->pending_html = std::move(html);
        return;
    }
#if defined(AURORA_HAS_WEBVIEW2)
    if (impl_->webview != nullptr) {
        const std::wstring wide = utf8ToWide(html);
        (void)impl_->webview->NavigateToString(wide.c_str());
    }
#else
    (void)html;
#endif
}

void WebView::reload() {
#if defined(AURORA_HAS_WEBVIEW2)
    if (impl_->webview != nullptr) {
        (void)impl_->webview->Reload();
    }
#endif
}

Size WebView::sizeHint() const {
    return {640.0f, 400.0f};
}

void WebView::paintEvent(PaintEvent& event) {
    event.painter().fillRect(rect(), theme().palette.surface);
}

void WebView::resizeEvent(ResizeEvent& event) {
#if defined(AURORA_HAS_WEBVIEW2)
    if (impl_->available && impl_->environment == nullptr && !impl_->environment_creating.load() &&
        window() != nullptr) {
        impl_->environment_creating.store(true);
        auto* handler = new EnvironmentHandler(impl_);
        const HRESULT result = browserLoader().create(
            nullptr, nullptr, nullptr,
            static_cast<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler*>(handler));
        if (FAILED(result)) {
            impl_->environment_creating.store(false);
        }
        handler->Release();
    }
    if (impl_->controller == nullptr && impl_->environment != nullptr) {
        createController(impl_);
    }
    if (impl_->controller != nullptr && window() != nullptr) {
        updateBounds(*this, *impl_->controller);
    }
#else
    (void)event;
#endif
    Widget::resizeEvent(event);
}

}  // namespace aurora



