// Aurora UI public partition: deterministic value animation.
export module aurora.core:animation;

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

class Animation;

// Global registry for animations that should advance with the application
// message loop. Application only schedules ticks while work is pending.
class AnimationManager {
public:
    void add(Animation& animation);
    void remove(Animation& animation);
    void tick(std::chrono::milliseconds delta);
    [[nodiscard]] std::size_t count() const noexcept { return animations_.size(); }
    void clear();
    Signal<void(bool)> activityChanged;

private:
    struct Entry {
        Animation* animation;
        std::weak_ptr<int> lifetime;
    };
    std::vector<Entry> animations_;
};

[[nodiscard]] AnimationManager& animationManager();
void tickAnimations(std::chrono::milliseconds delta);

// Runs a set of animations together and reports when all are finished.
class AnimationGroup {
public:
    void add(Animation& animation);
    void remove(Animation& animation);
    void start();
    void stop();
    void advance(std::chrono::milliseconds delta);
    [[nodiscard]] bool isRunning() const noexcept { return running_; }
    [[nodiscard]] std::size_t count() const noexcept { return animations_.size(); }

    Signal<void()> finished;

private:
    struct Entry {
        Animation* animation;
        std::weak_ptr<int> lifetime;
    };
    std::vector<Entry> animations_;
    bool running_ = false;
};

// Time-based scalar animation. The owner calls advance() from a timer/event
// loop; value() is linear in the supplied duration and uses the chosen easing.
class Animation {
public:
    Animation(float from, float to, std::chrono::milliseconds duration,
              Easing easing = Easing::Linear);
    ~Animation();

    Animation(const Animation&) = delete;
    Animation& operator=(const Animation&) = delete;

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
    friend class AnimationManager;
    friend class AnimationGroup;
    std::shared_ptr<int> lifetime_ = std::make_shared<int>(0);
    float from_ = 0.0f;
    float to_ = 0.0f;
    std::chrono::milliseconds duration_{0};
    std::chrono::milliseconds elapsed_{0};
    Easing easing_ = Easing::Linear;
    bool running_ = false;
    bool registered_ = false;
};

}  // namespace aurora
}  // export

