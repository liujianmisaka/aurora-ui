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

constexpr float kBoxSize = 18.0f;
constexpr float kBoxRadius = 4.0f;
constexpr float kBoxGap = 8.0f;
constexpr float kVerticalPadding = 2.0f;

}  // namespace

CheckBox::CheckBox(std::string text) : Widget("CheckBox"), text_(std::move(text)) {
    setFocusPolicy(FocusPolicy::StrongFocus);
    setCursor(CursorShape::Hand);
}

void CheckBox::setChecked(bool checked) {
    if (checked_ == checked) {
        return;
    }
    checked_ = checked;
    update();
    toggled.emit(checked_);
}

void CheckBox::toggle() {
    setChecked(!checked_);
}

void CheckBox::setText(std::string text) {
    if (text_ == text) {
        return;
    }
    text_ = std::move(text);
    invalidateLayout();
    update();
}

void CheckBox::activate() {
    toggle();
    clicked.emit();
}

Size CheckBox::sizeHint() const {
    const float line_height = textLineHeight(font());
    const float text_width = measureText(text_, font()).width;
    const float height = std::max(kBoxSize, line_height) + kVerticalPadding * 2.0f;
    const float gap = text_.empty() ? 0.0f : kBoxGap;
    return {kBoxSize + gap + text_width, height};
}

void CheckBox::mousePressEvent(MouseEvent& event) {
    if (!isEnabled() || event.button() != MouseButton::Left) {
        return;
    }
    Widget::mousePressEvent(event);
    setPressed(true);
    event.accept();
}

void CheckBox::mouseReleaseEvent(MouseEvent& event) {
    if (!isEnabled() || event.button() != MouseButton::Left) {
        return;
    }
    const bool was_pressed = isPressed();
    setPressed(false);
    if (!was_pressed) {
        return;
    }
    if (rect().contains(event.position())) {
        activate();
    }
    event.accept();
}

void CheckBox::keyPressEvent(KeyEvent& event) {
    if (!isEnabled() || event.key() != Key::Space) {
        return;
    }
    event.accept();
    if (event.isAutoRepeat()) {
        return;
    }
    activate();
}

void CheckBox::paintEvent(PaintEvent& event) {
    Painter& painter = event.painter();
    const Theme& theme_ref = theme();
    const Rect area = rect();
    if (area.isEmpty()) {
        return;
    }
    const bool enabled = isEnabled();
    const detail::ControlVisualState state{isHovered(), isPressed(), hasFocus(), enabled};
    const Rect box{0.0f, (area.height - kBoxSize) * 0.5f, kBoxSize, kBoxSize};
    const StyleProperties style = resolvedStyle();

    if (checked_) {
        Color fill = theme_ref.palette.surfaceAlt;
        if (enabled) {
            fill = isPressed() ? theme_ref.palette.accentPressed
                               : (isHovered() ? theme_ref.palette.accentHover : theme_ref.palette.accent);
        }
        fill = style.background.value_or(fill);
        painter.fillRoundedRect(box, kBoxRadius, fill);
        const Color mark_color = enabled ? theme_ref.palette.onAccent : theme_ref.palette.textDisabled;
        detail::drawCheckMark(painter, box, mark_color, 2.0f);
    } else {
        const Color fill = enabled ? detail::interactiveFill(theme_ref.palette.surfaceAlt, theme_ref, state)
                                   : theme_ref.palette.surfaceAlt;
        const Color border = (enabled && isHovered()) ? theme_ref.palette.borderStrong : theme_ref.palette.border;
        detail::paintSurface(painter, box, kBoxRadius, fill, border, theme_ref);
    }

    if (enabled && hasFocus()) {
        detail::paintFocusRing(painter, box, kBoxRadius, theme_ref);
    }

    if (!text_.empty()) {
        const Rect text_rect{box.right() + kBoxGap, 0.0f, std::max(0.0f, area.width - box.right() - kBoxGap),
                             area.height};
        const Color text_color =
            style.text.value_or(enabled ? theme_ref.palette.text : theme_ref.palette.textDisabled);
        painter.drawText(text_rect, text_, style.font.value_or(font()), text_color, TextAlignment{}, false, true);
    }
}

}  // namespace aurora
