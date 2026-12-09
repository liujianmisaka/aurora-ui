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
    bool ready = false;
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
        if (FAILED(result) || environment == nullptr || impl_ == nullptr) {
            return S_OK;
        }
        impl_->environment = environment;
        environment->AddRef();
        // Controller creation is completed by the handler below; the parent
        // HWND is supplied by the owner when the environment is ready.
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
        if (FAILED(result) || controller == nullptr || impl_ == nullptr) {
            return S_OK;
        }
        impl_->controller = controller;
        controller->AddRef();
        if (FAILED(controller->get_CoreWebView2(&impl_->webview)) || impl_->webview == nullptr) {
            return S_OK;
        }
        impl_->ready = true;
        if (impl_->owner != nullptr) {
            impl_->owner->readyChanged.emit(true);
        }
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
        return S_OK;
    }

private:
    ULONG references_ = 1;
    std::shared_ptr<WebView::Impl> impl_;
};

#endif  // AURORA_HAS_WEBVIEW2

}  // namespace

WebView::WebView() : Widget("WebView"), impl_(std::make_shared<Impl>()) {
    impl_->owner = this;
    impl_->available = false;
#if defined(AURORA_HAS_WEBVIEW2)
    wchar_t* version = nullptr;
    if (SUCCEEDED(::GetAvailableCoreWebView2BrowserVersionString(nullptr, &version)) &&
        version != nullptr) {
        impl_->available = true;
        ::CoTaskMemFree(version);
    }
#endif
}

WebView::~WebView() {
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
    impl_->owner = nullptr;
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
    if (impl_->environment == nullptr && window() != nullptr) {
        auto* handler = new EnvironmentHandler(impl_);
        (void)::CreateCoreWebView2EnvironmentWithOptions(
            nullptr, nullptr, nullptr,
            static_cast<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler*>(handler));
    }
    if (impl_->controller == nullptr && impl_->environment != nullptr && window() != nullptr) {
        HWND parent = static_cast<HWND>(window()->nativeHandle());
        if (parent != nullptr) {
            auto* handler = new ControllerHandler(impl_);
            (void)impl_->environment->CreateCoreWebView2Controller(
                parent,
                static_cast<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler*>(handler));
        }
    }
    if (impl_->controller != nullptr && window() != nullptr) {
        const Point origin = mapToWindow({0.0f, 0.0f});
        const float scale = window()->scale();
        RECT bounds{static_cast<LONG>(origin.x * scale), static_cast<LONG>(origin.y * scale),
                    static_cast<LONG>((origin.x + rect().width) * scale),
                    static_cast<LONG>((origin.y + rect().height) * scale)};
        (void)impl_->controller->put_Bounds(bounds);
    }
#else
    (void)event;
#endif
    Widget::resizeEvent(event);
}

}  // namespace aurora



