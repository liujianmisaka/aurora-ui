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

Panel::Panel() : Widget("Panel") {}

Panel::Panel(std::string_view type_name) : Widget(type_name) {}

void Panel::setPadding(Insets padding) {
    if (padding_.left == padding.left && padding_.top == padding.top && padding_.right == padding.right &&
        padding_.bottom == padding.bottom) {
        return;
    }
    padding_ = padding;
    invalidateLayout();
    update();
}

void Panel::setBackgroundColor(Color color) {
    background_ = color;
    update();
}

void Panel::clearBackgroundColor() {
    background_.reset();
    update();
}

void Panel::setBorderColor(Color color) {
    border_ = color;
    update();
}

void Panel::clearBorderColor() {
    border_.reset();
    update();
}

void Panel::setBackgroundRole(std::optional<ColorRole> role) {
    background_role_ = role;
    update();
}

void Panel::setBorderRole(std::optional<ColorRole> role) {
    border_role_ = role;
    update();
}

void Panel::setCornerRadius(float radius) {
    if (corner_radius_ == radius) {
        return;
    }
    corner_radius_ = radius;
    update();
}

Size Panel::sizeHint() const {
    Size content_size{0.0f, 0.0f};
    if (layout() != nullptr) {
        content_size = layout()->measure(*this, Constraints::loose());
    }
    return {content_size.width + padding_.horizontal(), content_size.height + padding_.vertical()};
}

void Panel::paintEvent(PaintEvent& event) {
    Painter& painter = event.painter();
    const Rect local_rect = rect();
    const Theme& theme_ref = theme();
    auto background = background_role_.has_value() ? std::optional<Color>(theme_ref.color(*background_role_))
                                                   : background_;
    auto border = border_role_.has_value() ? std::optional<Color>(theme_ref.color(*border_role_)) : border_;
    float radius = corner_radius_;
    const StyleProperties style = resolvedStyle();
    if (style.background) {
        background = style.background;
    }
    if (style.border) {
        border = style.border;
    }
    if (style.radius) {
        radius = *style.radius;
    }
    if (background.has_value() && background->a > 0) {
        if (radius > 0.0f) {
            painter.fillRoundedRect(local_rect, radius, *background);
        } else {
            painter.fillRect(local_rect, *background);
        }
    }
    if (border.has_value() && border->a > 0) {
        const float border_width = theme_ref.metrics.borderWidth;
        const Rect border_rect = local_rect.deflated(Insets::all(border_width * 0.5f));
        const float border_radius = std::max(0.0f, radius - border_width * 0.5f);
        painter.drawRoundedRect(border_rect, border_radius, *border, border_width);
    }
}

void Panel::layoutEvent() {
    if (layout() != nullptr) {
        layout()->arrange(*this, rect().deflated(padding_));
    }
}

}  // namespace aurora
