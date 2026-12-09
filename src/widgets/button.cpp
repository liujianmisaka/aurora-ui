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

constexpr float kHorizontalPadding = 16.0f;
constexpr float kMinimumWidth = 76.0f;
constexpr float kTextInset = 8.0f;

}  // namespace

Button::Button(std::string text) : Widget("Button"), text_(std::move(text)) {
    setFocusPolicy(FocusPolicy::StrongFocus);
    setCursor(CursorShape::Hand);
}

void Button::retranslate() {
    if (!textKey().empty()) {
        setText(tr(textKey()));
    }
}

void Button::setText(std::string text) {
    if (text_ == text) {
        return;
    }
    text_ = std::move(text);
    invalidateLayout();
    update();
}

void Button::setVariant(ButtonVariant variant) {
    if (variant_ == variant) {
        return;
    }
    variant_ = variant;
    update();
}

void Button::setDefault(bool is_default) {
    if (default_ == is_default) {
        return;
    }
    default_ = is_default;
    update();
}

Size Button::sizeHint() const {
    const Theme& theme_ref = theme();
    const float text_width = measureText(text_, font()).width;
    const float width = std::max(kMinimumWidth, text_width + kHorizontalPadding * 2.0f);
    return {width, theme_ref.metrics.controlHeight};
}

void Button::activate() {
    clicked.emit();
}

void Button::mousePressEvent(MouseEvent& event) {
    if (!isEnabled() || event.button() != MouseButton::Left) {
        return;
    }
    Widget::mousePressEvent(event);
    setPressed(true);
    event.accept();
}

void Button::mouseReleaseEvent(MouseEvent& event) {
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

void Button::keyPressEvent(KeyEvent& event) {
    if (!isEnabled()) {
        return;
    }
    const Key key = event.key();
    if (key != Key::Space && key != Key::Enter) {
        return;
    }
    event.accept();
    if (event.isAutoRepeat()) {
        return;
    }
    activate();
}

void Button::paintEvent(PaintEvent& event) {
    Painter& painter = event.painter();
    const Theme& theme_ref = theme();
    const Rect area = rect();
    if (area.isEmpty()) {
        return;
    }
    const float radius = theme_ref.metrics.controlRadius;
    const bool enabled = isEnabled();
    const detail::ControlVisualState state{isHovered(), isPressed(), hasFocus(), enabled};
    const StyleProperties style = resolvedStyle();

    Color fill = theme_ref.palette.surfaceAlt;
    std::optional<Color> border = theme_ref.palette.border;
    Color text_color = enabled ? theme_ref.palette.text : theme_ref.palette.textDisabled;

    switch (variant_) {
        case ButtonVariant::Primary:
            if (enabled) {
                fill = isPressed() ? theme_ref.palette.accentPressed
                                   : (isHovered() ? theme_ref.palette.accentHover : theme_ref.palette.accent);
                border.reset();
                text_color = theme_ref.palette.onAccent;
            } else {
                fill = theme_ref.palette.surfaceAlt;
                border.reset();
            }
            break;
        case ButtonVariant::Danger:
            if (enabled) {
                const Color base =
                    (isHovered() || isPressed()) ? theme_ref.palette.dangerHover : theme_ref.palette.danger;
                fill = isPressed() ? detail::overlay(base, theme_ref.palette.pressedOverlay) : base;
                border.reset();
                text_color = theme_ref.palette.onAccent;
            } else {
                fill = theme_ref.palette.surfaceAlt;
                border.reset();
            }
            break;
        case ButtonVariant::Ghost:
            if (!enabled) {
                fill = Color::transparent();
            } else if (isPressed()) {
                fill = theme_ref.palette.pressedOverlay;
            } else if (isHovered()) {
                fill = theme_ref.palette.hoverOverlay;
            } else {
                fill = Color::transparent();
            }
            border.reset();
            break;
        case ButtonVariant::Default:
        default:
            fill = enabled ? detail::interactiveFill(theme_ref.palette.surfaceAlt, theme_ref, state)
                           : theme_ref.palette.surfaceAlt;
            border = (enabled && (isHovered() || (default_ && !hasFocus()))) ? theme_ref.palette.borderStrong
                                                                             : theme_ref.palette.border;
            break;
    }

    detail::paintSurface(painter, area, style.radius.value_or(radius),
                         style.background.value_or(fill),
                         style.border.has_value() ? style.border : border, theme_ref);
    if (enabled && hasFocus()) {
        detail::paintFocusRing(painter, area, style.radius.value_or(radius), theme_ref);
    }
    const Insets insets = style.padding.value_or(Insets::symmetric(kTextInset, 0.0f));
    painter.drawText(area.deflated(insets), text_, style.font.value_or(font()),
                     style.text.value_or(text_color), TextAlignment{}, false, true);
}

}  // namespace aurora

