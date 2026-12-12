module aurora.ui;

import std;
import :control_style;

namespace aurora {
namespace {

constexpr float kHorizontalWidth = 200.0f;
constexpr float kHorizontalHeight = 28.0f;
constexpr float kContinuousStepDivisions = 100.0f;

}  // namespace

Slider::Slider(Orientation orientation) : Widget("Slider"), orientation_(orientation) {
    setFocusPolicy(FocusPolicy::StrongFocus);
    setCursor(orientation_ == Orientation::Horizontal ? CursorShape::SizeWE : CursorShape::SizeNS);
}

void Slider::setRange(float minimum, float maximum) {
    if (minimum > maximum) {
        std::swap(minimum, maximum);
    }
    if (nearlyEqual(minimum_, minimum) && nearlyEqual(maximum_, maximum)) {
        return;
    }
    minimum_ = minimum;
    maximum_ = maximum;
    update();
    const float clamped = clampf(value_, minimum_, maximum_);
    if (!nearlyEqual(clamped, value_)) {
        value_ = clamped;
        valueChanged.emit(value_);
    }
}

void Slider::setValue(float value) {
    updateValue(value);
}

void Slider::setStep(float step) {
    if (nearlyEqual(step_, step)) {
        return;
    }
    step_ = step;
    update();
}

Size Slider::sizeHint() const {
    if (orientation_ == Orientation::Horizontal) {
        return {kHorizontalWidth, kHorizontalHeight};
    }
    return {kHorizontalHeight, kHorizontalWidth};
}

void Slider::updateValue(float value) {
    const float clamped = clampf(value, minimum_, maximum_);
    if (nearlyEqual(value_, clamped)) {
        return;
    }
    value_ = clamped;
    update();
    valueChanged.emit(value_);
}

float Slider::valueRatio() const {
    if (maximum_ <= minimum_) {
        return 0.0f;
    }
    return clampf((value_ - minimum_) / (maximum_ - minimum_), 0.0f, 1.0f);
}

Rect Slider::trackRect() const {
    const Theme& theme_ref = theme();
    const float radius = theme_ref.metrics.sliderThumbRadius;
    const float thickness = theme_ref.metrics.sliderTrackHeight;
    const Rect area = rect();
    if (orientation_ == Orientation::Horizontal) {
        const float inset = std::min(radius, area.width * 0.5f);
        return {inset, area.height * 0.5f - thickness * 0.5f, std::max(0.0f, area.width - inset * 2.0f),
                thickness};
    }
    const float inset = std::min(radius, area.height * 0.5f);
    return {area.width * 0.5f - thickness * 0.5f, inset, thickness,
            std::max(0.0f, area.height - inset * 2.0f)};
}

Point Slider::thumbCenter() const {
    const Rect track = trackRect();
    const float ratio = valueRatio();
    const Rect area = rect();
    if (orientation_ == Orientation::Horizontal) {
        return {track.x + track.width * ratio, area.height * 0.5f};
    }
    // Vertical sliders grow upwards: minimum at the bottom.
    return {area.width * 0.5f, track.bottom() - track.height * ratio};
}

float Slider::positionToValue(Point position) const {
    if (maximum_ <= minimum_) {
        return minimum_;
    }
    const Rect track = trackRect();
    float ratio = 0.0f;
    if (orientation_ == Orientation::Horizontal) {
        if (track.width > 0.0f) {
            ratio = (position.x - track.x) / track.width;
        }
    } else if (track.height > 0.0f) {
        ratio = (track.bottom() - position.y) / track.height;
    }
    ratio = clampf(ratio, 0.0f, 1.0f);
    float result = minimum_ + ratio * (maximum_ - minimum_);
    if (step_ > 0.0f) {
        result = minimum_ + static_cast<float>(std::round((result - minimum_) / step_)) * step_;
    }
    return clampf(result, minimum_, maximum_);
}

void Slider::mousePressEvent(MouseEvent& event) {
    if (!isEnabled() || event.button() != MouseButton::Left) {
        return;
    }
    Widget::mousePressEvent(event);
    setPressed(true);
    updateValue(positionToValue(event.position()));
    event.accept();
}

void Slider::mouseMoveEvent(MouseEvent& event) {
    if (!isEnabled() || !isPressed()) {
        return;
    }
    updateValue(positionToValue(event.position()));
    event.accept();
}

void Slider::mouseReleaseEvent(MouseEvent& event) {
    if (!isEnabled() || event.button() != MouseButton::Left || !isPressed()) {
        return;
    }
    updateValue(positionToValue(event.position()));
    setPressed(false);
    event.accept();
}

void Slider::keyPressEvent(KeyEvent& event) {
    if (!isEnabled()) {
        return;
    }
    const float delta = step_ > 0.0f ? step_ : (maximum_ - minimum_) / kContinuousStepDivisions;
    const float page = delta * 10.0f;
    float next = value_;
    switch (event.key()) {
        case Key::Left:
        case Key::Down:
            next -= delta;
            break;
        case Key::Right:
        case Key::Up:
            next += delta;
            break;
        case Key::PageUp:
            next += page;
            break;
        case Key::PageDown:
            next -= page;
            break;
        case Key::Home:
            next = minimum_;
            break;
        case Key::End:
            next = maximum_;
            break;
        default:
            return;
    }
    if (step_ > 0.0f && event.key() != Key::Home && event.key() != Key::End) {
        next = minimum_ + static_cast<float>(std::round((next - minimum_) / step_)) * step_;
    }
    updateValue(next);
    event.accept();
}

void Slider::wheelEvent(WheelEvent& event) {
    if (!isEnabled() || nearlyEqual(event.deltaY(), 0.0f)) {
        return;
    }
    const float delta = step_ > 0.0f ? step_ : (maximum_ - minimum_) / kContinuousStepDivisions;
    const float direction = event.deltaY() > 0.0f ? 1.0f : -1.0f;
    updateValue(value_ + direction * delta);
    event.accept();
}

void Slider::paintEvent(PaintEvent& event) {
    Painter& painter = event.painter();
    const Theme& theme_ref = theme();
    const Rect area = rect();
    if (area.isEmpty()) {
        return;
    }
    const bool enabled = isEnabled();
    const float track_radius = theme_ref.metrics.sliderTrackHeight * 0.5f;
    const float thumb_radius = theme_ref.metrics.sliderThumbRadius;
    const Rect track = trackRect();
    const Point center = thumbCenter();
    const float ratio = valueRatio();

    const Color track_color = resolvedStyle().background.value_or(theme_ref.palette.surfaceAlt);
    const Color filled_color = resolvedStyle().accent.value_or(
        enabled ? theme_ref.palette.accent : theme_ref.palette.textDisabled);
    Color thumb_color = theme_ref.palette.textDisabled;
    if (enabled) {
        thumb_color = isPressed() ? theme_ref.palette.accentPressed
                                  : (isHovered() ? theme_ref.palette.accentHover : theme_ref.palette.accent);
    }
    thumb_color = resolvedStyle().accent.value_or(thumb_color);

    if (orientation_ == Orientation::Horizontal) {
        if (track.width > 0.0f) {
            painter.fillRoundedRect(track, track_radius, track_color);
            if (ratio > 0.0f) {
                const float filled_width = center.x - track.x;
                if (filled_width > 0.0f) {
                    painter.fillRoundedRect({track.x, track.y, filled_width, track.height},
                                            std::min(track_radius, filled_width * 0.5f), filled_color);
                }
            }
        }
    } else {
        if (track.height > 0.0f) {
            painter.fillRoundedRect(track, track_radius, track_color);
            if (ratio > 0.0f) {
                const float filled_height = track.bottom() - center.y;
                if (filled_height > 0.0f) {
                    painter.fillRoundedRect({track.x, center.y, track.width, filled_height},
                                            std::min(track_radius, filled_height * 0.5f), filled_color);
                }
            }
        }
    }

    painter.fillCircle(center, thumb_radius, thumb_color);
    if (enabled && hasFocus()) {
        detail::paintFocusRing(painter, Rect{center.x - thumb_radius, center.y - thumb_radius, thumb_radius * 2.0f,
                                             thumb_radius * 2.0f},
                               thumb_radius, theme_ref);
    }
}

AccessibleInfo Slider::accessibility() {
    AccessibleInfo info;
    info.role = AccessibleRole::Slider;
    info.range = AccessibleRange{value(), minimum(), maximum(), step() > 0 ? step() : 1.0,
        [this](double next) { setValue(static_cast<float>(next)); }};
    return info;
}

}  // namespace aurora
