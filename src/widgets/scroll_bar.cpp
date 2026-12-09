// Aurora module implementation unit: defines exported entities of module aurora.
module;

#include <windows.h>
#include <objidl.h>
#include <gdiplus.h>
#include <dwmapi.h>
#include <windowsx.h>
#include <shellapi.h>
#include <uxtheme.h>
#include <imm.h>
#include <objbase.h>

module aurora.ui;

import std;
import :internal;

namespace aurora {

namespace {

constexpr float kThumbInset = 2.0f;
constexpr float kMinimumThumbLength = 24.0f;
constexpr float kFallbackLength = 120.0f;

}  // namespace

ScrollBar::ScrollBar(Orientation orientation) : Widget("ScrollBar"), orientation_(orientation) {}

ScrollBar::~ScrollBar() = default;

void ScrollBar::setOrientation(Orientation orientation) {
    if (orientation_ == orientation) {
        return;
    }
    orientation_ = orientation;
    invalidateLayout();
    update();
}

void ScrollBar::setRange(float maximum) {
    const float clamped = std::max(0.0f, maximum);
    if (nearlyEqual(clamped, range_)) {
        return;
    }
    range_ = clamped;
    if (value_ > range_) {
        applyValue(range_, true);
    } else {
        update();
    }
}

void ScrollBar::setPageSize(float page_size) {
    const float clamped = std::max(0.0f, page_size);
    if (nearlyEqual(clamped, page_size_)) {
        return;
    }
    page_size_ = clamped;
    update();
}

void ScrollBar::setValue(float value) {
    applyValue(value, true);
}

Size ScrollBar::sizeHint() const {
    const float thickness = std::max(1.0f, theme().metrics.scrollbarWidth);
    if (orientation_ == Orientation::Vertical) {
        return {thickness, kFallbackLength};
    }
    return {kFallbackLength, thickness};
}

float ScrollBar::trackLength() const {
    const float extent = orientation_ == Orientation::Vertical ? size().height : size().width;
    return std::max(0.0f, extent - 2.0f * kThumbInset);
}

float ScrollBar::thumbLength(float track_length) const {
    if (track_length <= 0.0f) {
        return 0.0f;
    }
    const float total = range_ + page_size_;
    float ratio = 1.0f;
    if (total > kEpsilon) {
        ratio = clampf(page_size_ / total, 0.0f, 1.0f);
    }
    const float minimum = std::min(kMinimumThumbLength, track_length);
    return clampf(ratio * track_length, minimum, track_length);
}

Rect ScrollBar::thumbRect() const {
    const Size widget_size = size();
    const float usable = trackLength();
    const float length = thumbLength(usable);
    float start = kThumbInset;
    if (range_ > kEpsilon && usable - length > 0.0f) {
        start += (value_ / range_) * (usable - length);
    }
    if (orientation_ == Orientation::Vertical) {
        return {kThumbInset, start, std::max(1.0f, widget_size.width - 2.0f * kThumbInset), length};
    }
    return {start, kThumbInset, length, std::max(1.0f, widget_size.height - 2.0f * kThumbInset)};
}

void ScrollBar::applyValue(float new_value, bool emit_signal) {
    const float clamped = clampf(new_value, 0.0f, range_);
    if (nearlyEqual(clamped, value_)) {
        return;
    }
    value_ = clamped;
    update();
    if (emit_signal) {
        valueChanged.emit(value_);
    }
}

void ScrollBar::paintEvent(PaintEvent& event) {
    Painter& painter = event.painter();
    const Theme& current_theme = theme();
    const Rect full = rect();
    if (full.isEmpty()) {
        return;
    }

    const bool active = isHovered() || isPressed();
    if (active && isEnabled()) {
        const Rect track{kThumbInset, kThumbInset, std::max(1.0f, full.width - 2.0f * kThumbInset),
                         std::max(1.0f, full.height - 2.0f * kThumbInset)};
        const float track_radius = std::min(track.width, track.height) * 0.5f;
        painter.fillRoundedRect(track, track_radius, current_theme.palette.surfaceHover.withAlphaF(0.65f));
    }

    const Rect thumb = thumbRect();
    if (thumb.isEmpty()) {
        return;
    }
    Color color = active ? current_theme.palette.scrollbarThumbHover : current_theme.palette.scrollbarThumb;
    if (!isEnabled()) {
        color = color.withAlphaF(0.5f);
    }
    const float radius = std::min(thumb.width, thumb.height) * 0.5f;
    painter.fillRoundedRect(thumb, radius, color);
}

void ScrollBar::mousePressEvent(MouseEvent& event) {
    if (!isEnabled() || event.button() != MouseButton::Left) {
        return;
    }
    const Point position = event.position();
    if (!rect().contains(position)) {
        return;
    }

    const bool vertical = orientation_ == Orientation::Vertical;
    const Rect thumb = thumbRect();
    if (thumb.contains(position)) {
        dragging_ = true;
        setPressed(true);
        drag_offset_ = vertical ? position.y - thumb.y : position.x - thumb.x;
        event.accept();
        return;
    }

    // Track click: page by roughly one viewport (or a tenth of the range when
    // no page size was provided).
    const float step = page_size_ > 0.0f ? page_size_ : std::max(1.0f, range_ * 0.1f);
    const float thumb_start = vertical ? thumb.y : thumb.x;
    const float pointer = vertical ? position.y : position.x;
    applyValue(value_ + (pointer < thumb_start ? -step : step), true);
    event.accept();
}

void ScrollBar::mouseReleaseEvent(MouseEvent& event) {
    if (!dragging_) {
        return;
    }
    dragging_ = false;
    setPressed(false);
    event.accept();
}

void ScrollBar::mouseMoveEvent(MouseEvent& event) {
    if (!dragging_ || !isEnabled()) {
        return;
    }
    const bool vertical = orientation_ == Orientation::Vertical;
    const float usable = trackLength();
    const float length = thumbLength(usable);
    const float travel = usable - length;
    if (travel <= 0.0f || range_ <= 0.0f) {
        return;
    }
    const float pointer = (vertical ? event.position().y : event.position().x) - drag_offset_ - kThumbInset;
    const float ratio = clampf(pointer / travel, 0.0f, 1.0f);
    applyValue(ratio * range_, true);
    event.accept();
}

void ScrollBar::wheelEvent(WheelEvent& event) {
    if (!isEnabled()) {
        return;
    }
    float delta = orientation_ == Orientation::Vertical ? event.deltaY() : event.deltaX();
    if (orientation_ == Orientation::Vertical && nearlyEqual(delta, 0.0f)) {
        delta = event.deltaX();
    } else if (orientation_ == Orientation::Horizontal && nearlyEqual(delta, 0.0f)) {
        delta = event.deltaY();
    }
    if (nearlyEqual(delta, 0.0f)) {
        return;
    }
    const float step = page_size_ > 0.0f ? page_size_ * 0.5f : std::max(1.0f, range_ * 0.1f);
    const float previous = value_;
    applyValue(value_ - delta * step, true);
    if (!nearlyEqual(previous, value_)) {
        event.accept();
    }
}

void ScrollBar::cancelInteraction() {
    dragging_ = false;
    setPressed(false);
    update();
}

}  // namespace aurora
