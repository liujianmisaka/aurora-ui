export module aurora.ui:application;

import std;
import aurora.core;
import :theme;
// See the friend declaration of Application before its definition. MSVC
// otherwise decorates these entry points differently in the shared build.
import :widget;

export {
namespace aurora {

class Window;

namespace detail {

struct ApplicationPrivate;

}

// Owns process-wide UI state: DPI awareness, GDI+, the window class, the active

// theme and the message loop. Exactly one Application may exist at a time.

class Application {

public:

    explicit Application(std::string name = "Aurora UI");

    ~Application();

    Application(const Application&) = delete;

    Application& operator=(const Application&) = delete;

    Application(Application&&) = delete;

    Application& operator=(Application&&) = delete;

    // Runs the message loop until quit() is called (or the last window closes,

    // when quitOnLastWindowClosed() is true). Returns the process exit code.

    [[nodiscard]] int run();

    void quit(int exit_code = 0);

    [[nodiscard]] bool isRunning() const noexcept;

    [[nodiscard]] int exitCode() const noexcept;

    [[nodiscard]] std::string_view name() const noexcept;

    [[nodiscard]] static Application* instance() noexcept;

    void setTheme(Theme theme);

    [[nodiscard]] const Theme& theme() const noexcept;

    void setLanguage(std::string language);

    [[nodiscard]] std::string language() const;

    void saveSettings(Settings& settings) const;

    [[nodiscard]] bool restoreSettings(Settings& settings);

    void setQuitOnLastWindowClosed(bool enabled) noexcept;

    [[nodiscard]] bool quitOnLastWindowClosed() const noexcept;

    [[nodiscard]] std::span<Window* const> windows() const noexcept;

    // Pumps all currently queued messages without blocking. Returns the number

    // of messages dispatched. Also drives Timer callbacks.

    int processEvents();
    [[nodiscard]] bool animationTimerActive() const noexcept;

    // Queues a callback to run from the event loop, after the current event

    // has been fully dispatched. Use this for deferred widget/tree deletion

    // (deleting a widget from inside its own signal handler is unsupported).

    void post(std::move_only_function<void()> task);

    Signal<void()> aboutToQuit;

    Signal<void()> themeChanged;

private:

    friend class Window;

    friend struct detail::ApplicationPrivate;

    struct Impl;

    std::unique_ptr<Impl> impl_;

    void registerWindow(Window& window);

    void unregisterWindow(Window& window);

    void onLastWindowClosed();

    void applyThemeToAllWindows();

    void processPostedTasks();

};

}  // namespace aurora
}  // export
