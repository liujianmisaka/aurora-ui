// Aurora UI: value animation implementation.
module aurora;

import std;
import :internal;

namespace aurora {

float applyEasing(Easing easing, float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    switch (easing) {
        case Easing::InQuad:
            return t * t;
        case Easing::OutQuad:
            return 1.0f - (1.0f - t) * (1.0f - t);
        case Easing::InOutQuad:
            return t < 0.5f ? 2.0f * t * t : 1.0f - 2.0f * (1.0f - t) * (1.0f - t);
        case Easing::OutCubic:
            return 1.0f - (1.0f - t) * (1.0f - t) * (1.0f - t);
        case Easing::Linear:
        default:
            return t;
    }
}

Animation::Animation(float from, float to, std::chrono::milliseconds duration, Easing easing)
    : from_(from), to_(to), duration_(std::max(std::chrono::milliseconds{1}, duration)),
      easing_(easing) {}

void Animation::start() {
    elapsed_ = std::chrono::milliseconds{0};
    running_ = true;
    valueChanged.emit(value());
}

void Animation::stop() {
    running_ = false;
}

void Animation::advance(std::chrono::milliseconds delta) {
    if (!running_) {
        return;
    }
    elapsed_ += std::max(std::chrono::milliseconds{0}, delta);
    if (elapsed_ >= duration_) {
        elapsed_ = duration_;
        running_ = false;
        valueChanged.emit(to_);
        finished.emit();
        return;
    }
    valueChanged.emit(value());
}

float Animation::progress() const {
    return duration_.count() > 0
               ? std::clamp(static_cast<float>(elapsed_.count()) /
                                static_cast<float>(duration_.count()),
                            0.0f, 1.0f)
               : 1.0f;
}

float Animation::value() const {
    return from_ + (to_ - from_) * applyEasing(easing_, progress());
}

void Animation::setDuration(std::chrono::milliseconds duration) {
    duration_ = std::max(std::chrono::milliseconds{1}, duration);
    elapsed_ = std::min(elapsed_, duration_);
}

}  // namespace aurora
