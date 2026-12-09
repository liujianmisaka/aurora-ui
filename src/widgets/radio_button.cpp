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

constexpr float kCircleSize = 18.0f;
constexpr float kCircleGap = 8.0f;
constexpr float kDotRadius = 4.5f;
constexpr float kVerticalPadding = 2.0f;

}  // namespace

RadioButton::RadioButton(std::string text) : Widget("RadioButton"), text_(std::move(text)) {
    setFocusPolicy(FocusPolicy::StrongFocus);
    setCursor(CursorShape::Hand);
}

void RadioButton::setChecked(bool checked) {
    if (!checked) {
        if (!checked_) {
            return;
        }
        checked_ = false;
        update();
        toggled.emit(false);
        return;
    }
    if (checked_) {
        return;
    }
    checked_ = true;
    update();
    if (parent() != nullptr) {
        // Snapshot siblings first: toggled(false) slots may mutate the parent's
        // child list while we uncheck the group.
        std::vector<RadioButton*> siblings;
        siblings.reserve(parent()->childCount());
        for (Widget* sibling : parent()->children()) {
            if (auto* other = dynamic_cast<RadioButton*>(sibling); other != nullptr && other != this) {
                siblings.push_back(other);
            }
        }
        Widget* group = parent();
        for (RadioButton* other : siblings) {
            if (group->indexOfChild(*other) < 0) {
                continue;  // destroyed by an earlier toggled() slot
            }
            if (other->isChecked()) {
                other->setChecked(false);
            }
        }
    }
    toggled.emit(true);
}

void RadioButton::setText(std::string text) {
    if (text_ == text) {
        return;
    }
    text_ = std::move(text);
    invalidateLayout();
    update();
}

void RadioButton::activate() {
    setChecked(true);
}

Size RadioButton::sizeHint() const {
    const float line_height = textLineHeight(font());
    const float text_width = measureText(text_, font()).width;
    const float height = std::max(kCircleSize, line_height) + kVerticalPadding * 2.0f;
    const float gap = text_.empty() ? 0.0f : kCircleGap;
    return {kCircleSize + gap + text_width, height};
}

void RadioButton::mousePressEvent(MouseEvent& event) {
    if (!isEnabled() || event.button() != MouseButton::Left) {
        return;
    }
    Widget::mousePressEvent(event);
    setPressed(true);
    event.accept();
}

void RadioButton::mouseReleaseEvent(MouseEvent& event) {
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

void RadioButton::keyPressEvent(KeyEvent& event) {
    if (!isEnabled() || event.key() != Key::Space) {
        return;
    }
    event.accept();
    if (event.isAutoRepeat()) {
        return;
    }
    activate();
}

void RadioButton::paintEvent(PaintEvent& event) {
    Painter& painter = event.painter();
    const Theme& theme_ref = theme();
    const Rect area = rect();
    if (area.isEmpty()) {
        return;
    }
    const bool enabled = isEnabled();
    const detail::ControlVisualState state{isHovered(), isPressed(), hasFocus(), enabled};
    const Rect circle{0.0f, (area.height - kCircleSize) * 0.5f, kCircleSize, kCircleSize};
    const Point center = circle.center();

    if (checked_) {
        Color accent = theme_ref.palette.textDisabled;
        if (enabled) {
            accent = isPressed() ? theme_ref.palette.accentPressed
                                 : (isHovered() ? theme_ref.palette.accentHover : theme_ref.palette.accent);
        }
        painter.drawEllipse(circle.deflated(Insets::all(1.0f)), accent, 2.0f);
        detail::drawDot(painter, center, kDotRadius, accent);
    } else {
        const Color fill = enabled ? detail::interactiveFill(theme_ref.palette.surfaceAlt, theme_ref, state)
                                   : theme_ref.palette.surfaceAlt;
        const Color border = (enabled && isHovered()) ? theme_ref.palette.borderStrong : theme_ref.palette.border;
        painter.fillCircle(center, kCircleSize * 0.5f, fill);
        painter.drawEllipse(circle.deflated(Insets::all(0.5f)), border, theme_ref.metrics.borderWidth);
    }

    if (enabled && hasFocus()) {
        detail::paintFocusRing(painter, circle, kCircleSize * 0.5f, theme_ref);
    }

    if (!text_.empty()) {
        const Rect text_rect{circle.right() + kCircleGap, 0.0f,
                             std::max(0.0f, area.width - circle.right() - kCircleGap), area.height};
        const Color text_color = enabled ? theme_ref.palette.text : theme_ref.palette.textDisabled;
        painter.drawText(text_rect, text_, font(), text_color, TextAlignment{}, false, true);
    }
}

}  // namespace aurora
