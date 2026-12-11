// Aurora module implementation unit: defines exported entities of module aurora.
module;

#include <windows.h>
#include <objidl.h>
#include <gdiplus.h>
#include <dwmapi.h>
#include <windowsx.h>
#include <shellapi.h>
#include <uxtheme.h>
#include <imm.h>
#include <objbase.h>

module aurora.ui;

import std;
import :internal;


namespace aurora {

namespace {
Application* g_instance = nullptr;
constexpr UINT kPostedTaskMessage = WM_APP + 1;

[[nodiscard]] Theme systemTheme() {
    HIGHCONTRASTW high_contrast{};
    high_contrast.cbSize = sizeof(high_contrast);
    if (::SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof(high_contrast), &high_contrast, 0) != FALSE &&
        (high_contrast.dwFlags & HCF_HIGHCONTRASTON) != 0) {
        return Theme::highContrast();
    }
    return Theme::light();
}
}  // namespace

struct Application::Impl {
    std::string name;
    bool running = false;
    int exit_code = 0;
    bool quit_on_last_window_closed = true;
    Theme theme;
    std::vector<Window*> windows;
    std::deque<std::move_only_function<void()>> posted_tasks;
    std::mutex posted_mutex;
    DWORD ui_thread = 0;
    ULONG_PTR gdiplus_token = 0;
    bool gdiplus_started = false;
    bool com_initialized = false;
    bool class_registered = false;
    HINSTANCE instance = nullptr;
    Timer animation_timer;
};

Application::Application(std::string name) : impl_(std::make_unique<Impl>()) {
    if (g_instance != nullptr) {
        throw std::runtime_error("aurora::Application: only one Application instance may exist at a time");
    }
    impl_->name = std::move(name);
    impl_->ui_thread = ::GetCurrentThreadId();
    impl_->theme = systemTheme();

    // Per-monitor v2 DPI awareness. Fails when awareness was already set (e.g.
    // through a manifest), which is fine.
    if (!::SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2)) {
        ::SetProcessDPIAware();
    }

    const HRESULT com_result = ::CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    impl_->com_initialized = SUCCEEDED(com_result);

    Gdiplus::GdiplusStartupInput startup_input;
    if (Gdiplus::GdiplusStartup(&impl_->gdiplus_token, &startup_input, nullptr) != Gdiplus::Ok) {
        if (impl_->com_initialized) {
            ::CoUninitialize();
        }
        throw std::runtime_error("aurora::Application: GdiplusStartup failed");
    }
    impl_->gdiplus_started = true;

    impl_->instance = ::GetModuleHandleW(nullptr);
    WNDCLASSEXW window_class{};
    window_class.cbSize = sizeof(window_class);
    window_class.style = CS_DBLCLKS;
    window_class.lpfnWndProc = &detail::WindowPrivate::wndProc;
    window_class.hInstance = impl_->instance;
    window_class.hCursor = ::LoadCursorW(nullptr, IDC_ARROW);
    window_class.hIcon = ::LoadIconW(nullptr, IDI_APPLICATION);
    window_class.hIconSm = ::LoadIconW(nullptr, IDI_APPLICATION);
    window_class.lpszClassName = detail::kTopLevelWindowClass;
    if (::RegisterClassExW(&window_class) == 0) {
        const std::string message =
            std::format("aurora::Application: RegisterClassExW failed: {}", win32ErrorMessage(::GetLastError()));
        Gdiplus::GdiplusShutdown(impl_->gdiplus_token);
        if (impl_->com_initialized) {
            ::CoUninitialize();
        }
        throw std::runtime_error(message);
    }
    impl_->class_registered = true;
    impl_->animation_timer.timeout.connect([] { tickAnimations(std::chrono::milliseconds{16}); });
    impl_->animation_timer.start(std::chrono::milliseconds{16});
    g_instance = this;
    setUiTaskDispatcher([this](UiTask task) {
        post(std::move_only_function<void()>(std::move(task)));
    });
}

Application::~Application() {
    if (!impl_) {
        return;
    }
    setUiTaskDispatcher({});
    if (!impl_->windows.empty()) {
        std::cerr << "aurora::Application: destroying Application while Window instances are still alive\n";
        impl_->windows.clear();
    }
    if (impl_->class_registered) {
        ::UnregisterClassW(detail::kTopLevelWindowClass, impl_->instance);
        impl_->class_registered = false;
    }
    const ULONG_PTR gdiplus_token = impl_->gdiplus_token;
    const bool gdiplus_started = impl_->gdiplus_started;
    const bool com_initialized = impl_->com_initialized;
    // Caches own GDI+ objects and must die before GdiplusShutdown, along with
    // theme fonts / cached GDI+ resources inside impl_.
    detail::clearPainterCaches();
    impl_.reset();
    if (gdiplus_started) {
        Gdiplus::GdiplusShutdown(gdiplus_token);
    }
    if (com_initialized) {
        ::CoUninitialize();
    }
    g_instance = nullptr;
}

Application* Application::instance() noexcept {
    return g_instance;
}

int Application::run() {
    if (impl_->running) {
        return impl_->exit_code;
    }
    impl_->running = true;
    impl_->exit_code = 0;
    MSG message{};
    for (;;) {
        const BOOL result = ::GetMessageW(&message, nullptr, 0, 0);
        if (result == 0) {
            impl_->exit_code = static_cast<int>(message.wParam);
            break;
        }
        if (result == -1) {
            break;
        }
        if (message.hwnd == nullptr && message.message == kPostedTaskMessage) {
            processPostedTasks();
            continue;
        }
        ::TranslateMessage(&message);
        ::DispatchMessageW(&message);
    }
    impl_->running = false;
    processPostedTasks();
    aboutToQuit.emit();
    return impl_->exit_code;
}

void Application::post(std::move_only_function<void()> task) {
    if (!task) {
        return;
    }
    {
        const std::lock_guard lock(impl_->posted_mutex);
        impl_->posted_tasks.push_back(std::move(task));
    }
    ::PostThreadMessageW(impl_->ui_thread, kPostedTaskMessage, 0, 0);
}

void Application::processPostedTasks() {
    // Swap the queue out: a task may post further tasks (processed next round)
    // and may destroy widgets/windows safely because we are not in their stack.
    std::deque<std::move_only_function<void()>> tasks;
    {
        const std::lock_guard lock(impl_->posted_mutex);
        tasks.swap(impl_->posted_tasks);
    }
    for (auto& task : tasks) {
        if (task) {
            task();
        }
    }
}

void Application::quit(int exit_code) {
    impl_->exit_code = exit_code;
    ::PostQuitMessage(exit_code);
}

bool Application::isRunning() const noexcept {
    return impl_->running;
}

int Application::exitCode() const noexcept {
    return impl_->exit_code;
}

std::string_view Application::name() const noexcept {
    return impl_->name;
}

void Application::setTheme(Theme theme) {
    impl_->theme = std::move(theme);
    applyThemeToAllWindows();
    themeChanged.emit();
}

const Theme& Application::theme() const noexcept {
    return impl_->theme;
}

void Application::setLanguage(std::string language) {
    translator().setLanguage(std::move(language));
    for (Window* window : impl_->windows) {
        if (window != nullptr) {
            window->retranslate();
        }
    }
}

std::string Application::language() const {
    return translator().language();
}

void Application::saveSettings(Settings& settings) const {
    settings.setValue("theme.name", impl_->theme.name);
}

bool Application::restoreSettings(Settings& settings) {
    const std::string name = settings.value("theme.name");
    if (name.empty()) {
        return false;
    }
    if (name == "dark") {
        setTheme(Theme::dark());
    } else if (name == "high-contrast") {
        setTheme(Theme::highContrast());
    } else {
        setTheme(Theme::light());
    }
    return true;
}

void Application::setQuitOnLastWindowClosed(bool enabled) noexcept {
    impl_->quit_on_last_window_closed = enabled;
}

bool Application::quitOnLastWindowClosed() const noexcept {
    return impl_->quit_on_last_window_closed;
}

std::span<Window* const> Application::windows() const noexcept {
    return std::span<Window* const>(impl_->windows.data(), impl_->windows.size());
}

int Application::processEvents() {
    int count = 0;
    MSG message{};
    while (::PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE) != FALSE) {
        if (message.message == WM_QUIT) {
            impl_->exit_code = static_cast<int>(message.wParam);
            break;
        }
        if (message.hwnd == nullptr && message.message == kPostedTaskMessage) {
            processPostedTasks();
            ++count;
            continue;
        }
        ::TranslateMessage(&message);
        ::DispatchMessageW(&message);
        ++count;
    }
    return count;
}

void Application::registerWindow(Window& window) {
    impl_->windows.push_back(&window);
}

void Application::unregisterWindow(Window& window) {
    const auto iterator = std::find(impl_->windows.begin(), impl_->windows.end(), &window);
    if (iterator == impl_->windows.end()) {
        return;
    }
    impl_->windows.erase(iterator);
    onLastWindowClosed();
}

void Application::onLastWindowClosed() {
    // Popup/tool windows (combo boxes, menus) must not keep the application
    // alive after the last real window is gone.
    const bool has_primary_window =
        std::any_of(impl_->windows.begin(), impl_->windows.end(), [](const Window* window) {
            return window != nullptr && !window->isPopupWindow();
        });
    if (!has_primary_window && impl_->running && impl_->quit_on_last_window_closed) {
        quit(impl_->exit_code);
    }
}

void Application::applyThemeToAllWindows() {
    for (Window* window : impl_->windows) {
        if (window != nullptr) {
            window->applyTheme();
        }
    }
}

}  // namespace aurora


