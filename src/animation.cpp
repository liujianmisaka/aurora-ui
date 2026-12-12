// Aurora UI: value animation implementation.
module aurora.core;

import std;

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
    if (std::ranges::find(animations_, &animation, &Entry::animation) != animations_.end()) return;
    animations_.push_back({&animation, animation.lifetime_});
    if (animations_.size() == 1) activityChanged.emit(true);
}

void AnimationManager::remove(Animation& animation) {
    if (std::erase_if(animations_, [&](const Entry& entry) { return entry.animation == &animation; }) &&
        animations_.empty()) activityChanged.emit(false);
}

void AnimationManager::tick(std::chrono::milliseconds delta) {
    // Callbacks can delete themselves, destroy another animation, or start a new one.
    const auto active = animations_;
    for (const auto& entry : active) {
        if (!entry.lifetime.expired() && entry.animation->isRunning()) entry.animation->advance(delta);
    }
    if (std::erase_if(animations_, [](const Entry& e) {
        return e.lifetime.expired() || !e.animation->isRunning();
    }) && animations_.empty()) activityChanged.emit(false);
}

void AnimationManager::clear() {
    if (animations_.empty()) return;
    const auto active = std::exchange(animations_, {});
    for (const auto& entry : active)
        if (!entry.lifetime.expired()) entry.animation->stop();
    activityChanged.emit(false);
}

void AnimationGroup::add(Animation& animation) {
    std::erase_if(animations_, [](const Entry& e) { return e.lifetime.expired(); });
    if (std::ranges::find(animations_, &animation, &Entry::animation) == animations_.end())
        animations_.push_back({&animation, animation.lifetime_});
}

void AnimationGroup::remove(Animation& animation) {
    std::erase_if(animations_, [&](const Entry& e) { return e.animation == &animation; });
}

void AnimationGroup::start() {
    running_ = true;
    const auto active = animations_;
    for (const auto& entry : active)
        if (!entry.lifetime.expired()) entry.animation->start();
}

void AnimationGroup::stop() {
    running_ = false;
    const auto active = animations_;
    for (const auto& entry : active)
        if (!entry.lifetime.expired()) entry.animation->stop();
}

void AnimationGroup::advance(std::chrono::milliseconds delta) {
    if (!running_) return;
    const auto active = animations_;
    for (const auto& entry : active)
        if (!entry.lifetime.expired() && entry.animation->isRunning()) entry.animation->advance(delta);
    std::erase_if(animations_, [](const Entry& e) { return e.lifetime.expired(); });
    if (running_ && std::ranges::none_of(animations_, [](const Entry& e) { return e.animation->isRunning(); })) {
        running_ = false;
        finished.emit();
    }
}

Animation::Animation(float from, float to, std::chrono::milliseconds duration, Easing easing)
    : from_(from), to_(to), duration_(std::max(std::chrono::milliseconds{1}, duration)),
      easing_(easing) {}

Animation::~Animation() {
    lifetime_.reset();
    if (registered_) animationManager().remove(*this);
}

void Animation::start() {
    elapsed_ = std::chrono::milliseconds{0};
    running_ = true;
    std::weak_ptr<int> lifetime = lifetime_;
    if (!registered_) {
        registered_ = true;
        animationManager().add(*this);
    }
    if (!lifetime.expired() && running_) valueChanged.emit(value());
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
    elapsed_ += std::clamp(delta, std::chrono::milliseconds{0}, duration_ - elapsed_);
    if (elapsed_ >= duration_) {
        std::weak_ptr<int> lifetime = lifetime_;
        elapsed_ = duration_;
        running_ = false;
        if (registered_) {
            registered_ = false;
            animationManager().remove(*this);
        }
        if (lifetime.expired() || running_) return;
        valueChanged.emit(to_);
        if (!lifetime.expired() && !running_) finished.emit();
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
