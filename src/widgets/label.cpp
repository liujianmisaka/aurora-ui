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

// Small breathing room so labels align visually with padded controls.
constexpr Insets kContentInsets{2.0f, 2.0f, 2.0f, 2.0f};

}  // namespace

Label::Label(std::string text) : Widget("Label"), text_(std::move(text)) {}

void Label::retranslate() {
    if (!textKey().empty()) {
        setText(tr(textKey()));
    }
}

void Label::setText(std::string text) {
    if (text_ == text) {
        return;
    }
    text_ = std::move(text);
    invalidateLayout();
    update();
}

void Label::setWrap(bool wrap) {
    if (wrap_ == wrap) {
        return;
    }
    wrap_ = wrap;
    invalidateLayout();
    update();
}

void Label::setTextAlignment(TextAlignment alignment) {
    alignment_ = alignment;
    update();
}

void Label::setColor(std::optional<Color> color) {
    color_ = color;
    update();
}

void Label::setColorRole(std::optional<ColorRole> role) {
    color_role_ = role;
    update();
}

Insets Label::contentInsets() noexcept {
    return kContentInsets;
}

Size Label::sizeHint() const {
    const Insets insets = contentInsets();
    const Size measured = measureText(text_, font());
    return {measured.width + insets.horizontal(), measured.height + insets.vertical()};
}

float Label::heightForWidth(float width) const {
    const Insets insets = contentInsets();
    if (!wrap_) {
        return sizeHint().height;
    }
    const float available = std::max(width - insets.horizontal(), 1.0f);
    return measureText(text_, font(), available).height + insets.vertical();
}

void Label::paintEvent(PaintEvent& event) {
    if (text_.empty()) {
        return;
    }
    const Theme& theme_ref = theme();
    Color color = isEnabled() ? theme_ref.palette.text : theme_ref.palette.textDisabled;
    if (color_role_.has_value()) {
        color = theme_ref.color(*color_role_);
    } else if (color_.has_value()) {
        color = *color_;
    }
    const StyleProperties style = resolvedStyle();
    if (style.text) {
        color = *style.text;
    }
    TextAlignment effective = alignment_;
    if (effective.direction == TextDirection::Auto &&
        detectTextDirection(text_) == TextDirection::RightToLeft) {
        effective.direction = TextDirection::RightToLeft;
    }
    event.painter().drawText(rect().deflated(contentInsets()), text_, style.font.value_or(font()),
                             color, effective, wrap_, !wrap_);
}

}  // namespace aurora


