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

namespace {

AnimationManager g_animation_manager;

}  // namespace

AnimationManager& animationManager() {
    return g_animation_manager;
}

void tickAnimations(std::chrono::milliseconds delta) {
    g_animation_manager.tick(delta);
}

void AnimationManager::add(Animation& animation) {
    if (std::find(animations_.begin(), animations_.end(), &animation) == animations_.end()) {
        animations_.push_back(&animation);
    }
}

void AnimationManager::remove(Animation& animation) {
    animations_.erase(std::remove(animations_.begin(), animations_.end(), &animation),
                      animations_.end());
}

void AnimationManager::tick(std::chrono::milliseconds delta) {
    const std::vector<Animation*> active = animations_;
    for (Animation* animation : active) {
        if (animation != nullptr && animation->isRunning()) {
            animation->advance(delta);
        }
    }
    animations_.erase(std::remove_if(animations_.begin(), animations_.end(),
                                     [](Animation* animation) {
                                         return animation == nullptr || !animation->isRunning();
                                     }),
                      animations_.end());
}

void AnimationManager::clear() {
    animations_.clear();
}

void AnimationGroup::add(Animation& animation) {
    if (std::find(animations_.begin(), animations_.end(), &animation) == animations_.end()) {
        animations_.push_back(&animation);
    }
}

void AnimationGroup::remove(Animation& animation) {
    animations_.erase(std::remove(animations_.begin(), animations_.end(), &animation),
                      animations_.end());
}

void AnimationGroup::start() {
    running_ = true;
    for (Animation* animation : animations_) {
        if (animation != nullptr) {
            animation->start();
        }
    }
}

void AnimationGroup::stop() {
    running_ = false;
    for (Animation* animation : animations_) {
        if (animation != nullptr) {
            animation->stop();
        }
    }
}

void AnimationGroup::advance(std::chrono::milliseconds delta) {
    if (!running_) {
        return;
    }
    bool any_running = false;
    for (Animation* animation : animations_) {
        if (animation != nullptr && animation->isRunning()) {
            animation->advance(delta);
        }
        if (animation != nullptr && animation->isRunning()) {
            any_running = true;
        }
    }
    if (!any_running) {
        running_ = false;
        finished.emit();
    }
}

Animation::Animation(float from, float to, std::chrono::milliseconds duration, Easing easing)
    : from_(from), to_(to), duration_(std::max(std::chrono::milliseconds{1}, duration)),
      easing_(easing) {}

Animation::~Animation() {
    animationManager().remove(*this);
}

void Animation::start() {
    elapsed_ = std::chrono::milliseconds{0};
    running_ = true;
    if (!registered_) {
        registered_ = true;
        animationManager().add(*this);
    }
    valueChanged.emit(value());
}

void Animation::stop() {
    running_ = false;
    if (registered_) {
        registered_ = false;
        animationManager().remove(*this);
    }
}

void Animation::advance(std::chrono::milliseconds delta) {
    if (!running_) {
        return;
    }
    elapsed_ += std::max(std::chrono::milliseconds{0}, delta);
    if (elapsed_ >= duration_) {
        elapsed_ = duration_;
        running_ = false;
        if (registered_) {
            registered_ = false;
            animationManager().remove(*this);
        }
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
