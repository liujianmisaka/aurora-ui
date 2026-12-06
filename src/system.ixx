// Aurora UI module partition: system services (timers/clipboard).
export module aurora:system;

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



}  // namespace aurora



// ===== app/clipboard.hpp =====

namespace aurora {



[[nodiscard]] Result<std::string> clipboardText();

[[nodiscard]] Status setClipboardText(std::string_view utf8_text);



}  // namespace aurora



}  // export

