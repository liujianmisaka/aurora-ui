// Aurora UI module partition: system services (timers/clipboard).
export module aurora.core:system;

import std;
import :core;

export {
// ===== app/timer.hpp =====

namespace aurora {



// Repeating or single-shot timer bound to the calling thread's message loop.

// The timeout signal fires during message pumping (Application::run or

// Window::showModal); timers used in a manual loop require pumping messages.

class Timer {

public:

    Timer();

    ~Timer();

    Timer(const Timer&) = delete;

    Timer& operator=(const Timer&) = delete;

    Timer(Timer&&) = delete;

    Timer& operator=(Timer&&) = delete;



    void start(std::chrono::milliseconds interval);

    void stop();



    [[nodiscard]] bool isActive() const noexcept { return id_ != 0; }

    [[nodiscard]] std::chrono::milliseconds interval() const noexcept { return interval_; }

    [[nodiscard]] bool isSingleShot() const noexcept { return single_shot_; }

    void setSingleShot(bool single_shot) noexcept { single_shot_ = single_shot; }



    Signal<void()> timeout;



private:

    std::uintptr_t id_ = 0;

    std::chrono::milliseconds interval_{0};

    bool single_shot_ = false;

};

// Shell notification-area icon. The callback message is not exposed yet; use
// showNotification() for balloon text and hide()/show() for lifecycle.
class TrayIcon {
public:
    TrayIcon();
    ~TrayIcon();

    TrayIcon(const TrayIcon&) = delete;
    TrayIcon& operator=(const TrayIcon&) = delete;

    bool show(std::string tooltip);
    void hide();
    [[nodiscard]] bool isVisible() const noexcept { return visible_; }

    bool showNotification(std::string title, std::string message);

    [[nodiscard]] void* nativeHandle() const noexcept { return window_; }

    Signal<void()> clicked;
    Signal<void()> doubleClicked;
    Signal<void()> rightClicked;

private:
    void* window_ = nullptr;
    bool visible_ = false;
};



}  // namespace aurora



// ===== app/clipboard.hpp =====

namespace aurora {



[[nodiscard]] Result<std::string> clipboardText();

[[nodiscard]] Status setClipboardText(std::string_view utf8_text);

// RAII COM apartment for callers outside Application's own initialization.
class ComApartment {
public:
    explicit ComApartment(bool single_threaded = true);
    ~ComApartment();

    ComApartment(const ComApartment&) = delete;
    ComApartment& operator=(const ComApartment&) = delete;

    [[nodiscard]] bool isValid() const noexcept { return initialized_; }

private:
    bool initialized_ = false;
};

// INI-backed persistent settings. Keys are stored in the [aurora] section.
class Settings {
public:
    explicit Settings(std::filesystem::path file);

    [[nodiscard]] const std::filesystem::path& file() const noexcept { return file_; }

    void reload();

    [[nodiscard]] std::string value(std::string_view key,
                                   std::string_view fallback = {}) const;
    [[nodiscard]] int intValue(std::string_view key, int fallback = 0) const;
    [[nodiscard]] bool boolValue(std::string_view key, bool fallback = false) const;

    void setValue(std::string_view key, std::string_view value);
    void setIntValue(std::string_view key, int value);
    void setBoolValue(std::string_view key, bool value);
    void remove(std::string_view key);

    [[nodiscard]] Status sync();

private:
    std::filesystem::path file_;
    std::unordered_map<std::string, std::string> values_;
};

// Windows shell integration: AppUserModelID, recent documents and taskbar
// progress. All functions are best-effort and return false on failure.
class ShellIntegration {
public:
    static bool setAppUserModelId(std::string_view id);
    static bool addRecentDocument(const std::filesystem::path& path);
    static bool setTaskbarProgress(void* window_handle, float progress);
    static bool clearTaskbarProgress(void* window_handle);
};

// P8 diagnostics: category logging and optional minidump-on-crash.
class Diagnostics {
public:
    static bool initialize(const std::filesystem::path& log_file);
    static void shutdown();
    static void log(std::string_view level, std::string_view message);
    static void installCrashHandler(const std::filesystem::path& dump_directory);
    [[nodiscard]] static std::filesystem::path logFile();
};

}  // namespace aurora



}  // export



