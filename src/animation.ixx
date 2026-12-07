// Aurora UI public partition: deterministic value animation.
export module aurora:animation;

import std;
import :core;

export {
// ===== animation/animation.hpp =====
namespace aurora {

enum class Easing : std::uint8_t {
    Linear,
    InQuad,
    OutQuad,
    InOutQuad,
    OutCubic,
};

[[nodiscard]] float applyEasing(Easing easing, float t);

// Time-based scalar animation. The owner calls advance() from a timer/event
// loop; value() is linear in the supplied duration and uses the chosen easing.
class Animation {
public:
    Animation(float from, float to, std::chrono::milliseconds duration,
              Easing easing = Easing::Linear);

    void start();
    void stop();
    void advance(std::chrono::milliseconds delta);

    [[nodiscard]] bool isRunning() const noexcept { return running_; }
    [[nodiscard]] float from() const noexcept { return from_; }
    [[nodiscard]] float to() const noexcept { return to_; }
    [[nodiscard]] float value() const;
    [[nodiscard]] float progress() const;
    void setDuration(std::chrono::milliseconds duration);

    Signal<void(float)> valueChanged;
    Signal<void()> finished;

private:
    float from_ = 0.0f;
    float to_ = 0.0f;
    std::chrono::milliseconds duration_{0};
    std::chrono::milliseconds elapsed_{0};
    Easing easing_ = Easing::Linear;
    bool running_ = false;
};

}  // namespace aurora
}  // export
