module;

#include <windows.h>
#include <objidl.h>
#include <gdiplus.h>
#include <objbase.h>

module aurora.ui;

import std;
import :win_window;
import :gdi_resources;

namespace aurora {

namespace {
Application* g_instance = nullptr;
// The manual-reset event mirrors nonempty state under the same lock. It
// doesn't consume a slot in the Win32 thread message queue. Keep the next
// callback reachable when the current callback opens a nested message loop.
class PostedQueue {
public:
    using Tasks = std::list<std::move_only_function<void()>>;

    PostedQueue() : ready_(::CreateEventW(nullptr, TRUE, FALSE, nullptr)) {
        if (!ready_) throw std::runtime_error("aurora::Application: cannot create task event");
    }
    ~PostedQueue() { ::CloseHandle(ready_); }
    PostedQueue(const PostedQueue&) = delete;
    PostedQueue& operator=(const PostedQueue&) = delete;

    void push(std::move_only_function<void()> task) {
        if (!task) return;
        Tasks batch;
        batch.push_back(std::move(task));
        const std::lock_guard lock(mutex_);
        if (closed_) return;
        const bool wake = tasks_.empty();
        tasks_.splice(tasks_.end(), batch);
        if (wake) ::SetEvent(ready_);
    }

    bool runOne() {
        Tasks current;
        {
            const std::lock_guard lock(mutex_);
            if (tasks_.empty()) return false;
            current.splice(current.end(), tasks_, tasks_.begin());
            if (tasks_.empty()) ::ResetEvent(ready_);
        }
        detail::DispatchScope dispatch;
        current.front()();
        return true;
    }

    void drainOnExit() {
        // Bound final delivery even if a callback posts itself again.
        std::size_t count;
        {
            const std::lock_guard lock(mutex_);
            count = tasks_.size();
        }
        for (std::size_t i = 0; i < count && runOne(); ++i) {}
    }

    bool wait() const {
        return ::MsgWaitForMultipleObjectsEx(1, &ready_, INFINITE, QS_ALLINPUT,
                                              MWMO_INPUTAVAILABLE) != WAIT_FAILED;
    }

    void close() {
        Tasks discarded;
        {
            const std::lock_guard lock(mutex_);
            closed_ = true;
            discarded.swap(tasks_);
        }
        // Releasing a capture may itself try to post.
    }

private:
    std::mutex mutex_;
    Tasks tasks_;
    HANDLE ready_;
    bool closed_ = false;
};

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
    std::shared_ptr<PostedQueue> queue = std::make_shared<PostedQueue>();
    // Accessed only on the UI thread, never drained by nested message loops.
    PostedQueue::Tasks retired;
    int collectRetired() {
        // Test at execution time: an earlier request may be pending when
        // the same widget starts another callback. Never spin a nested pump.
        if (retired.empty() || detail::DispatchScope::active()) return 0;
        PostedQueue::Tasks ready;
        ready.swap(retired);
        detail::DispatchScope dispatch;
        for (auto& remove : ready) remove();
        return static_cast<int>(ready.size());
    }

    unsigned pump_depth = 0;
    bool exiting = false;
    ULONG_PTR gdiplus_token = 0;
    bool gdiplus_started = false;
    bool com_initialized = false;
    bool class_registered = false;
    HINSTANCE instance = nullptr;
    Timer animation_timer;
    ScopedConnection animation_activity;
    std::chrono::steady_clock::time_point animation_time;
};

Application::Application(std::string name) : impl_(std::make_unique<Impl>()) {
    if (g_instance != nullptr) {
        throw std::runtime_error("aurora::Application: only one Application instance may exist at a time");
    }
    impl_->name = std::move(name);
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
    impl_->animation_timer.timeout.connect([this] {
        const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now() - impl_->animation_time);
        if (elapsed.count() <= 0) return;
        impl_->animation_time += elapsed;
        tickAnimations(elapsed);
    });
    const auto schedule = [this](bool active) {
        if (!active) {
            impl_->animation_timer.stop();
        } else if (!impl_->animation_timer.isActive()) {
            impl_->animation_time = std::chrono::steady_clock::now();
            impl_->animation_timer.start(std::chrono::milliseconds{16});
        }
    };
    impl_->animation_activity = animationManager().activityChanged.connect(schedule);
    schedule(animationManager().count() != 0);
    g_instance = this;
    setUiTaskDispatcher([queue = std::weak_ptr(impl_->queue)](UiTask task) {
        if (auto target = queue.lock()) {
            target->push(std::move(task));
        }
    });
}

bool Application::animationTimerActive() const noexcept {
    return impl_->animation_timer.isActive();
}

Application::~Application() {
    if (!impl_) {
        return;
    }
    {
        impl_->animation_activity.disconnect();
        impl_->animation_timer.stop();
        // Release captures on the UI thread, outside the lock and before GDI+ teardown.
        impl_->queue->close();
        setUiTaskDispatcher({});
    }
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
    pump(true);
    impl_->running = false;
    impl_->queue->drainOnExit();
    impl_->collectRetired();
    aboutToQuit.emit();
    return impl_->exit_code;
}

void Application::post(std::move_only_function<void()> task) {
    impl_->queue->push(std::move(task));
}

void Application::postDeletion(std::move_only_function<void()> task) {
    // Only the UI thread can retire widgets. It must return to the pump
    // before it can wait for further work, so this needs no wake message.
    impl_->retired.push_back(std::move(task));
}

// A nested pump may consume WM_QUIT. Keep the request visible until all
// enclosing pumps have observed it, without reposting it to a later run.
int Application::pump(bool wait, const bool* modal) {
    struct Loop {
        Impl& state;
        explicit Loop(Impl& impl) : state(impl) { ++state.pump_depth; }
        ~Loop() { if (!--state.pump_depth) state.exiting = false; }
    } loop(*impl_);
    const auto active = [&] { return !impl_->exiting && (!modal || *modal); };
    int count = 0;
    while (active()) {
        MSG message{};
        const bool received = ::PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE) != FALSE;
        if (received) {
            if (message.message == WM_QUIT) {
                impl_->exit_code = static_cast<int>(message.wParam);
                impl_->exiting = true;
                break;
            }
            ::TranslateMessage(&message);
            ::DispatchMessageW(&message);
            ++count;
        }
        // PeekMessage itself can dispatch sent messages. A handler may
        // already have closed the dialog or consumed the exit request.
        if (!active()) break;
        const bool ran = impl_->queue->runOne();
        if (ran) ++count;
        const int released = impl_->collectRetired();
        count += released;
        if (received || ran || released || !active()) continue;
        if (!wait || !impl_->queue->wait()) break;
    }
    return count;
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
    return pump(false);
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


