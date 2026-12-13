module;

#include <windows.h>
#include <objidl.h>
#include <gdiplus.h>
#include <dwmapi.h>

module aurora.ui;

import std;
import :win_state;
import :win_window;
import :accessibility_events;

namespace aurora {

namespace {
constexpr DWORD kDarkModeAttribute = 20;
constexpr DWORD kDarkModeAttributeLegacy = 19;
constexpr DWORD kSystemBackdropAttribute = 38;

bool backgroundTestWindow() noexcept {
    wchar_t mode[32]{};
    const auto length = ::GetEnvironmentVariableW(L"AURORA_TEST_WINDOW_MODE", mode, 32);
    return length < 32 && std::wstring_view(mode, length) == L"background";
}

void applySystemBackdrop(HWND hwnd, WindowBackdrop backdrop) {
    if (hwnd == nullptr || backdrop == WindowBackdrop::None) {
        return;
    }
    const int type = backdrop == WindowBackdrop::Mica ? 2 : 3;
    (void)::DwmSetWindowAttribute(hwnd, kSystemBackdropAttribute, &type, sizeof(type));
}

void applyBlurBehind(HWND hwnd, bool enabled) {
    if (hwnd == nullptr || !enabled) {
        return;
    }
    DWM_BLURBEHIND blur{};
    blur.dwFlags = DWM_BB_ENABLE;
    blur.fEnable = TRUE;
    (void)::DwmEnableBlurBehindWindow(hwnd, &blur);
}

}  // namespace

Window::Window(WindowOptions options) : impl_(std::make_unique<Impl>()) {
    Application* application = Application::instance();
    if (application == nullptr) {
        throw std::runtime_error("aurora::Window requires a live aurora::Application instance");
    }
    impl_->opacity = std::clamp(options.opacity, 0.0f, 1.0f);
    impl_->options = std::move(options);
    const auto& requested = impl_->options;
    impl_->presenter.select(requested.d2d_present ? PresentationBackend::Direct2D
                            : requested.dxgi_present ? PresentationBackend::Dxgi
                                                     : PresentationBackend::GdiPlus,
                            requested.gpu_adapter);

    DWORD style = WS_OVERLAPPEDWINDOW;
    DWORD ex_style = WS_EX_APPWINDOW;
    if (impl_->options.frame == WindowFrame::Borderless) {
        style = WS_POPUP;
        ex_style = WS_EX_TOOLWINDOW;
        if (impl_->options.topMost) {
            ex_style |= WS_EX_TOPMOST;
        }
    } else {
        if (!impl_->options.resizable) {
            style &= ~static_cast<DWORD>(WS_THICKFRAME | WS_MAXIMIZEBOX);
        }
        if (impl_->options.toolWindow) {
            ex_style = WS_EX_TOOLWINDOW;
        }
        if (impl_->options.topMost) {
            ex_style |= WS_EX_TOPMOST;
        }
    }

    impl_->background = backgroundTestWindow();
    if (impl_->background) {
        ex_style &= ~(WS_EX_APPWINDOW | WS_EX_TOPMOST);
        ex_style |= WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW;
    }

    const UINT system_dpi = ::GetDpiForSystem();
    const RECT initial_rect =
        detail::windowRectForClient(impl_->options.size, style, ex_style, system_dpi > 0 ? static_cast<int>(system_dpi) : 96);
    const std::wstring wide_title = utf8ToWide(impl_->options.title);
    HWND hwnd = ::CreateWindowExW(ex_style, detail::kTopLevelWindowClass, wide_title.c_str(), style, CW_USEDEFAULT,
                                  CW_USEDEFAULT, initial_rect.right - initial_rect.left,
                                  initial_rect.bottom - initial_rect.top, nullptr, nullptr, ::GetModuleHandleW(nullptr),
                                  this);
    if (hwnd == nullptr) {
        throw std::runtime_error(
            std::format("aurora::Window: CreateWindowExW failed: {}", win32ErrorMessage(::GetLastError())));
    }
    impl_->hwnd = hwnd;
    if (impl_->background) {
        // Keep native visibility, painting and geometry, without displaying any
        // pixels. Also enforce non-activation and bottom Z order without DWM.
        const BOOL cloak = TRUE;
        (void)::DwmSetWindowAttribute(hwnd, DWMWA_CLOAK, &cloak, sizeof(cloak));
    }

    const UINT window_dpi = ::GetDpiForWindow(hwnd);
    impl_->dpi = window_dpi > 0 ? static_cast<int>(window_dpi) : 96;
    impl_->scale = detail::scaleForDpi(impl_->dpi);

    try {
        auto root = std::make_unique<Panel>();
        impl_->content = std::move(root);
        impl_->content->attachToWindow(this);
        impl_->content->setGeometry(
            {0.0f, 0.0f, impl_->options.size.width, impl_->options.size.height});

        application->registerWindow(*this);
        impl_->registered = true;

        updateClientMetrics();
        resizeWindowToClient(impl_->options.size);
        updateDarkTitleBar();
        applySystemBackdrop(impl_->hwnd, impl_->options.backdrop);
        applyBlurBehind(impl_->hwnd, impl_->options.blur_behind);
        if (impl_->options.centered) {
            centerOnScreen();
        }
        impl_->layout_requested = true;
        ensureLayout();
    } catch (...) {
        destroyNative();
        if (impl_->content) {
            impl_->content->detachFromWindow();
            impl_->content.reset();
        }
        impl_->backbuffer_graphics.reset();
        impl_->backbuffer.reset();
        throw;
    }
}

Window::~Window() {
    if (!impl_) {
        return;
    }
    destroyNative();
    impl_->presenter.reset();
    if (impl_->content) {
        impl_->content->detachFromWindow();
    }
    impl_->content.reset();
    impl_->backbuffer_graphics.reset();
    impl_->backbuffer.reset();
}

Widget& Window::content() {
    if (!impl_->content) {
        throw std::logic_error("aurora::Window: content widget is missing");
    }
    return *impl_->content;
}

const Widget& Window::content() const {
    if (!impl_->content) {
        throw std::logic_error("aurora::Window: content widget is missing");
    }
    return *impl_->content;
}

void Window::setContent(std::unique_ptr<Widget> new_content) {
    if (!new_content) {
        throw std::invalid_argument("aurora::Window::setContent: content must not be null");
    }
    if (new_content->parent() != nullptr) {
        throw std::invalid_argument("aurora::Window::setContent: content widget must be a root widget");
    }
    if (impl_->content) {
        widgetBeingDestroyed(*impl_->content);
        impl_->content->detachFromWindow();
    }
    impl_->content = std::move(new_content);
    impl_->content->attachToWindow(this);
    impl_->content->setGeometry({0.0f, 0.0f, impl_->client_dip.width, impl_->client_dip.height});
    impl_->layout_requested = true;
    impl_->dirty_full = true;
    ensureLayout();
    if (impl_->hwnd != nullptr) {
        ::InvalidateRect(impl_->hwnd, nullptr, FALSE);
    }
}

std::string Window::title() const {
    return impl_->options.title;
}

void Window::setTitle(std::string title) {
    impl_->options.title = std::move(title);
    if (impl_->hwnd != nullptr) {
        const std::wstring wide = utf8ToWide(impl_->options.title);
        ::SetWindowTextW(impl_->hwnd, wide.c_str());
    }
}

Size Window::size() const noexcept {
    return impl_->client_dip;
}

Size Window::minimumSize() const noexcept {
    return impl_->options.minimumSize;
}

void Window::setMinimumSize(Size size) {
    impl_->options.minimumSize = size;
    if (impl_->hwnd != nullptr) {
        ::SetWindowPos(impl_->hwnd, nullptr, 0, 0, 0, 0,
                       SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
    }
}

Rect Window::clientRect() const noexcept {
    return {0.0f, 0.0f, impl_->client_dip.width, impl_->client_dip.height};
}

void Window::setSize(Size size) {
    resizeWindowToClient(size);
}

void Window::centerOnScreen() {
    if (impl_->hwnd == nullptr) {
        return;
    }
    RECT window_rect{};
    if (!::GetWindowRect(impl_->hwnd, &window_rect)) {
        return;
    }
    const HMONITOR monitor = ::MonitorFromWindow(impl_->hwnd, MONITOR_DEFAULTTONEAREST);
    MONITORINFO info{};
    info.cbSize = sizeof(info);
    if (!::GetMonitorInfoW(monitor, &info)) {
        return;
    }
    const int width = window_rect.right - window_rect.left;
    const int height = window_rect.bottom - window_rect.top;
    const int x = info.rcWork.left + ((info.rcWork.right - info.rcWork.left) - width) / 2;
    const int y = info.rcWork.top + ((info.rcWork.bottom - info.rcWork.top) - height) / 2;
    ::SetWindowPos(impl_->hwnd, nullptr, x, y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
}

void Window::setPosition(Point screen_position) {
    if (impl_->hwnd == nullptr) {
        return;
    }
    ::SetWindowPos(impl_->hwnd, nullptr, static_cast<int>(std::lround(screen_position.x * impl_->scale)),
                   static_cast<int>(std::lround(screen_position.y * impl_->scale)), 0, 0,
                   SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
}

Point Window::position() const {
    if (impl_->hwnd == nullptr) {
        return {};
    }
    RECT rect{};
    if (!::GetWindowRect(impl_->hwnd, &rect)) {
        return {};
    }
    return {static_cast<float>(rect.left) / impl_->scale, static_cast<float>(rect.top) / impl_->scale};
}

Point Window::contentToScreen(Point content_point) const {
    if (impl_->hwnd == nullptr) {
        return content_point;
    }
    POINT point{static_cast<LONG>(std::lround(content_point.x * impl_->scale)),
                static_cast<LONG>(std::lround(content_point.y * impl_->scale))};
    if (!::ClientToScreen(impl_->hwnd, &point)) {
        return content_point;
    }
    return {static_cast<float>(point.x) / impl_->scale, static_cast<float>(point.y) / impl_->scale};
}

Point Window::screenToContent(Point screen_point) const {
    if (impl_->hwnd == nullptr) {
        return screen_point;
    }
    POINT point{static_cast<LONG>(std::lround(screen_point.x * impl_->scale)),
                static_cast<LONG>(std::lround(screen_point.y * impl_->scale))};
    if (!::ScreenToClient(impl_->hwnd, &point)) {
        return screen_point;
    }
    return {static_cast<float>(point.x) / impl_->scale, static_cast<float>(point.y) / impl_->scale};
}

int Window::dpi() const noexcept {
    return impl_->dpi;
}
float Window::scale() const noexcept {
    return impl_->scale;
}

void Window::setOpacity(float opacity) {
    impl_->opacity = std::clamp(opacity, 0.0f, 1.0f);
    if (impl_->hwnd == nullptr) {
        return;
    }
    LONG_PTR style = ::GetWindowLongPtrW(impl_->hwnd, GWL_EXSTYLE);
    if ((style & WS_EX_LAYERED) == 0) {
        ::SetWindowLongPtrW(impl_->hwnd, GWL_EXSTYLE, style | WS_EX_LAYERED);
    }
    const BYTE alpha = static_cast<BYTE>(std::lround(impl_->opacity * 255.0f));
    ::SetLayeredWindowAttributes(impl_->hwnd, 0, alpha, LWA_ALPHA);
}

float Window::opacity() const noexcept {
    return impl_->opacity;
}

void Window::setOverlayImage(Image image, float opacity) {
    impl_->overlay_image = std::move(image);
    impl_->overlay_opacity = std::clamp(opacity, 0.0f, 1.0f);
    update();
}

void Window::clearOverlayImage() {
    impl_->overlay_image = Image();
    impl_->overlay_opacity = 1.0f;
    update();
}

void Window::setOverlayOpacity(float opacity) {
    impl_->overlay_opacity = std::clamp(opacity, 0.0f, 1.0f);
    update();
}

float Window::overlayOpacity() const noexcept {
    return impl_->overlay_opacity;
}

std::unique_ptr<Animation> Window::fadeTo(float target, std::chrono::milliseconds duration,
                                          Easing easing) {
    auto animation = std::make_unique<Animation>(impl_->opacity, std::clamp(target, 0.0f, 1.0f),
                                                 duration, easing);
    impl_->animation_connections.emplace_back(
        animation->valueChanged.connect([this](float value) { setOpacity(value); }));
    animation->start();
    return animation;
}

const Theme& Window::theme() const {
    if (Application* application = Application::instance(); application != nullptr) {
        return application->theme();
    }
    return defaultTheme();
}

void Window::retranslate() {
    if (!impl_->title_key.empty()) {
        setTitle(tr(impl_->title_key));
    }
    if (impl_->content) {
        impl_->content->forEachPreorder([](Widget& widget) { widget.retranslate(); });
    }
}

void Window::setTitleKey(std::string key) {
    impl_->title_key = std::move(key);
    if (!impl_->title_key.empty()) {
        setTitle(tr(impl_->title_key));
    }
}

const std::string& Window::titleKey() const noexcept {
    return impl_->title_key;
}

void Window::applyTheme() {
    updateDarkTitleBar();
    applySystemBackdrop(impl_->hwnd, impl_->options.backdrop);
    applyBlurBehind(impl_->hwnd, impl_->options.blur_behind);
    if (impl_->content) {
        // Theme changes may alter font sizes / control metrics, so every
        // descendant sizeHint cache has to be invalidated, not just the root's.
        impl_->content->invalidateLayoutTree();
    }
    impl_->layout_requested = true;
    impl_->dirty_full = true;
    ensureLayout();
    if (impl_->hwnd != nullptr) {
        ::InvalidateRect(impl_->hwnd, nullptr, FALSE);
    }
}

void Window::show() {
    if (impl_->hwnd == nullptr) {
        return;
    }
    ensureLayout();
    const bool maximize = std::exchange(impl_->options.startMaximized, false);
    if (impl_->background) {
        ::SetWindowPos(impl_->hwnd, HWND_BOTTOM, 0, 0, 0, 0,
                       SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER | SWP_SHOWWINDOW);
    } else {
        ::ShowWindow(impl_->hwnd, maximize ? SW_SHOWMAXIMIZED : SW_SHOW);
    }
    ::UpdateWindow(impl_->hwnd);
    if (impl_->opacity < 1.0f) {
        setOpacity(impl_->opacity);
    }
    if (!impl_->background && impl_->options.frame == WindowFrame::Borderless) {
        ::SetForegroundWindow(impl_->hwnd);
    }
    impl_->shown = true;
}

void Window::hide() {
    if (impl_->hwnd == nullptr) {
        return;
    }
    clearHovered();
    if (impl_->capture_widget != nullptr) {
        impl_->capture_widget->cancelInteraction();
        impl_->capture_widget->setPressed(false);
        impl_->capture_widget = nullptr;
        if (::GetCapture() == impl_->hwnd) {
            ::ReleaseCapture();
        }
    }
    ::ShowWindow(impl_->hwnd, SW_HIDE);
    impl_->shown = false;
}

void Window::close() {
    if (impl_->hwnd != nullptr) {
        ::PostMessageW(impl_->hwnd, WM_CLOSE, 0, 0);
    }
}

bool Window::isVisible() const noexcept {
    return impl_->hwnd != nullptr && ::IsWindowVisible(impl_->hwnd) != FALSE;
}

void Window::setToolOwner(Window* owner) {
    if (!impl_->hwnd || owner == this) return;
    auto handle = owner ? static_cast<HWND>(owner->nativeHandle()) : nullptr;
    ::SetLastError(ERROR_SUCCESS);
    if (::SetWindowLongPtrW(impl_->hwnd, GWLP_HWNDPARENT, reinterpret_cast<LONG_PTR>(handle)) ||
        ::GetLastError() == ERROR_SUCCESS) auxiliary_ = handle != nullptr;
}

void Window::ensureOnScreen() {
    RECT bounds{};
    if (!impl_->hwnd || !::GetWindowRect(impl_->hwnd, &bounds)) return;
    bounds.bottom = bounds.top + 24;
    if (!::MonitorFromRect(&bounds, MONITOR_DEFAULTTONULL)) centerOnScreen();
}

bool Window::isPopupWindow() const noexcept {
    return auxiliary_ || impl_->options.frame == WindowFrame::Borderless;
}

void* Window::nativeHandle() const noexcept {
    return impl_->hwnd;
}

void Window::update() {
    impl_->dirty_full = true;
    if (impl_->hwnd != nullptr) {
        ::InvalidateRect(impl_->hwnd, nullptr, FALSE);
    }
}

void Window::update(Rect dirty) {
    if (impl_->dirty_full || impl_->hwnd == nullptr) {
        update();
        return;
    }
    impl_->dirty = impl_->dirty.united(dirty);
    RECT pixel_dirty{
        static_cast<LONG>(std::floor(dirty.x * impl_->scale)),
        static_cast<LONG>(std::floor(dirty.y * impl_->scale)),
        static_cast<LONG>(std::ceil((dirty.x + dirty.width) * impl_->scale)),
        static_cast<LONG>(std::ceil((dirty.y + dirty.height) * impl_->scale))};
    ::InvalidateRect(impl_->hwnd, &pixel_dirty, FALSE);
}

DialogResult Window::showModal(Window* owner) {
    Application* application = Application::instance();
    if (application == nullptr) {
        throw std::runtime_error("aurora::Window::showModal requires a live aurora::Application instance");
    }
    if (impl_->hwnd == nullptr) {
        throw std::runtime_error("aurora::Window::showModal: window has been destroyed");
    }
    HWND owner_hwnd = nullptr;
    if (owner != nullptr && owner != this && owner->impl_->hwnd != nullptr) {
        owner_hwnd = owner->impl_->hwnd;
    }
    if (owner_hwnd == nullptr && !impl_->background) {
        owner_hwnd = ::GetActiveWindow();
    }
    if (owner_hwnd == nullptr) {
        for (Window* window : application->windows()) {
            if (window != this && window->isVisible()) {
                owner_hwnd = static_cast<HWND>(window->nativeHandle());
                break;
            }
        }
    }
    if (owner_hwnd == impl_->hwnd) {
        owner_hwnd = nullptr;
    }
    // An outer dialog or the application may already own the disabled
    // state. Only the scope that changed it is allowed to restore it.
    const bool disable_owner = owner_hwnd && ::IsWindowEnabled(owner_hwnd);
    std::optional<std::weak_ptr<int>> owner_lifetime;
    if (disable_owner) {
        for (auto* candidate : application->windows()) {
            if (candidate->impl_->hwnd != owner_hwnd) continue;
            auto& token = candidate->impl_->modal_owner;
            if (!token) token = std::make_shared<int>(0);
            owner_lifetime = token;
            break;
        }
    }

    impl_->dialog_result = DialogResult::Rejected;
    impl_->force_close = false;
    impl_->modal = true;
    impl_->modal_running = true;
    if (disable_owner) {
        ::EnableWindow(owner_hwnd, FALSE);
    }
    show();
    if (!impl_->background) {
        ::SetForegroundWindow(impl_->hwnd);
    }

    application->pump(true, &impl_->modal_running);
    impl_->modal_running = false;
    impl_->modal = false;
    impl_->force_close = false;
    if (disable_owner && (!owner_lifetime || !owner_lifetime->expired()) && ::IsWindow(owner_hwnd)) {
        ::EnableWindow(owner_hwnd, TRUE);
        if (!impl_->background) {
            ::SetActiveWindow(owner_hwnd);
            ::SetForegroundWindow(owner_hwnd);
        }
    }
    return impl_->dialog_result;
}

void Window::accept() {
    impl_->dialog_result = DialogResult::Accepted;
    impl_->force_close = true;
    close();
}

void Window::reject() {
    impl_->dialog_result = DialogResult::Rejected;
    impl_->force_close = true;
    close();
}

void Window::setDialogResult(DialogResult result) noexcept {
    impl_->dialog_result = result;
}

DialogResult Window::dialogResult() const noexcept {
    return impl_->dialog_result;
}

bool Window::isModal() const noexcept {
    return impl_->modal;
}

void Window::closeEvent(CloseEvent& event) {
    event.accept();
}

void Window::updateClientMetrics() {
    if (impl_->hwnd == nullptr) {
        return;
    }
    RECT client_rect{};
    if (!::GetClientRect(impl_->hwnd, &client_rect)) {
        return;
    }
    const UINT window_dpi = ::GetDpiForWindow(impl_->hwnd);
    impl_->dpi = window_dpi > 0 ? static_cast<int>(window_dpi) : 96;
    impl_->scale = detail::scaleForDpi(impl_->dpi);
    impl_->client_dip = {static_cast<float>(client_rect.right) / impl_->scale,
                         static_cast<float>(client_rect.bottom) / impl_->scale};
}

void Window::resizeWindowToClient(Size client_size) {
    if (impl_->hwnd == nullptr) {
        return;
    }
    const DWORD style = static_cast<DWORD>(::GetWindowLongPtrW(impl_->hwnd, GWL_STYLE));
    const DWORD ex_style = static_cast<DWORD>(::GetWindowLongPtrW(impl_->hwnd, GWL_EXSTYLE));
    const RECT rect = detail::windowRectForClient(client_size, style, ex_style, impl_->dpi);
    ::SetWindowPos(impl_->hwnd, nullptr, 0, 0, rect.right - rect.left, rect.bottom - rect.top,
                   SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOOWNERZORDER);
    updateClientMetrics();
}

void Window::saveState(Settings& settings, std::string_view key) const {
    const Point window_position = position();
    const Size window_size = size();
    const std::string prefix(key);
    settings.setIntValue(prefix + ".x", static_cast<int>(std::lround(window_position.x)));
    settings.setIntValue(prefix + ".y", static_cast<int>(std::lround(window_position.y)));
    settings.setIntValue(prefix + ".width", static_cast<int>(std::lround(window_size.width)));
    settings.setIntValue(prefix + ".height", static_cast<int>(std::lround(window_size.height)));
}

bool Window::restoreState(Settings& settings, std::string_view key) {
    const std::string prefix(key);
    const int width = settings.intValue(prefix + ".width");
    const int height = settings.intValue(prefix + ".height");
    if (width <= 0 || height <= 0) {
        return false;
    }
    setSize(Size{static_cast<float>(width), static_cast<float>(height)});
    const int x = settings.intValue(prefix + ".x");
    const int y = settings.intValue(prefix + ".y");
    setPosition(Point{static_cast<float>(x), static_cast<float>(y)});
    return true;
}

void Window::setWindowActive(bool active) {
    impl_->active = active;
}

bool Window::isActiveWindow() const noexcept {
    return impl_->active;
}

void Window::updateDarkTitleBar() {
    if (impl_->hwnd == nullptr) {
        return;
    }
    const BOOL dark = (impl_->options.darkTitleBar && theme().isDark()) ? TRUE : FALSE;
    if (impl_->applied_dark_title.has_value() && *impl_->applied_dark_title == (dark != FALSE)) {
        return;  // Avoid a DWM call + SetWindowPos(FRAMECHANGED) per theme switch.
    }
    if (FAILED(::DwmSetWindowAttribute(impl_->hwnd, kDarkModeAttribute, &dark, sizeof(dark)))) {
        ::DwmSetWindowAttribute(impl_->hwnd, kDarkModeAttributeLegacy, &dark, sizeof(dark));
    }
    impl_->applied_dark_title = dark != FALSE;
    ::SetWindowPos(impl_->hwnd, nullptr, 0, 0, 0, 0,
                   SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
}

void Window::destroyNative() {
    if (impl_->hwnd != nullptr) {
        impl_->modal_running = false;
        ::DestroyWindow(impl_->hwnd);
        impl_->hwnd = nullptr;
    }
}

}  // namespace aurora
