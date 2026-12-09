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

constexpr float kTitleInset = 12.0f;
constexpr float kTitlePadding = 4.0f;
constexpr float kTitleGap = 8.0f;
constexpr float kDefaultPadding = 12.0f;

}  // namespace

GroupBox::GroupBox(std::string title) : Panel("GroupBox"), title_(std::move(title)) {
    setFocusPolicy(FocusPolicy::None);
    setPadding(Insets::all(kDefaultPadding));
    setCornerRadius(theme().metrics.cornerRadius);
}

void GroupBox::setTitle(std::string title) {
    if (title_ == title) {
        return;
    }
    title_ = std::move(title);
    invalidateLayout();
    update();
}

void GroupBox::setPadding(Insets padding) {
    const float minimum_top = titleHeight() + kTitleGap;
    if (padding.top < minimum_top) {
        padding.top = minimum_top;
    }
    Panel::setPadding(padding);
}

float GroupBox::titleHeight() const {
    return textLineHeight(font());
}

Insets GroupBox::effectivePadding() const {
    Insets result = Panel::padding();
    const float minimum_top = titleHeight() + kTitleGap;
    if (result.top < minimum_top) {
        result.top = minimum_top;
    }
    return result;
}

Size GroupBox::sizeHint() const {
    Size content{0.0f, 0.0f};
    if (layout() != nullptr) {
        content = layout()->measure(*this, Constraints::loose());
    }
    const Insets padding = effectivePadding();
    return {content.width + padding.horizontal(), content.height + padding.vertical()};
}

void GroupBox::layoutEvent() {
    if (layout() != nullptr) {
        layout()->arrange(*this, rect().deflated(effectivePadding()));
    }
}

void GroupBox::paintEvent(PaintEvent& event) {
    Panel::paintEvent(event);

    Painter& painter = event.painter();
    const Theme& theme_ref = theme();
    const Rect area = rect();
    if (area.isEmpty()) {
        return;
    }
    const StyleProperties style = resolvedStyle();
    const float border_width = theme_ref.metrics.borderWidth;
    const Rect border_rect = area.deflated(Insets::all(border_width * 0.5f));
    painter.drawRoundedRect(border_rect, style.radius.value_or(theme_ref.metrics.cornerRadius),
                            style.border.value_or(theme_ref.palette.border), border_width);

    if (title_.empty()) {
        return;
    }
    const Font& title_font = style.font.value_or(font());
    const float height = titleHeight();
    const Size measured = measureText(title_, title_font);
    const Rect title_background{kTitleInset - kTitlePadding, 0.0f, measured.width + kTitlePadding * 2.0f, height};
    painter.fillRect(title_background, theme_ref.palette.window);
    const Rect title_rect{kTitleInset, 0.0f, measured.width + 2.0f, height};
    painter.drawText(title_rect, title_, title_font,
                     style.text.value_or(isEnabled() ? theme_ref.palette.text
                                                     : theme_ref.palette.textDisabled),
                     TextAlignment{TextHAlign::Left, TextVAlign::Middle}, false, false);
}

}  // namespace aurora
