#include "aurora/widgets/panel.hpp"

#include <algorithm>
#include <utility>

#include "aurora/paint/painter.hpp"
#include "aurora/theme/theme.hpp"

namespace aurora {

Panel::Panel() : Widget("Panel") {}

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
    if (background_.has_value() && background_->a > 0) {
        if (corner_radius_ > 0.0f) {
            painter.fillRoundedRect(local_rect, corner_radius_, *background_);
        } else {
            painter.fillRect(local_rect, *background_);
        }
    }
    if (border_.has_value() && border_->a > 0) {
        const float border_width = theme().metrics.borderWidth;
        const Rect border_rect = local_rect.deflated(Insets::all(border_width * 0.5f));
        const float radius = std::max(0.0f, corner_radius_ - border_width * 0.5f);
        painter.drawRoundedRect(border_rect, radius, *border_, border_width);
    }
}

void Panel::layoutEvent() {
    if (layout() != nullptr) {
        layout()->arrange(*this, rect().deflated(padding_));
    }
}

}  // namespace aurora

