#pragma once

#include <memory>
#include <span>
#include <string>
#include <string_view>

#include "aurora/core/signal.hpp"
#include "aurora/theme/theme.hpp"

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

    void setQuitOnLastWindowClosed(bool enabled) noexcept;
    [[nodiscard]] bool quitOnLastWindowClosed() const noexcept;

    [[nodiscard]] std::span<Window* const> windows() const noexcept;

    // Pumps all currently queued messages without blocking. Returns the number
    // of messages dispatched. Also drives Timer callbacks.
    int processEvents();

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
};

}  // namespace aurora



