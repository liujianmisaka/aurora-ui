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

constexpr float kHorizontalPadding = 12.0f;
constexpr float kTextGap = 16.0f;
constexpr float kMinimumWidth = 240.0f;
constexpr float kSeparatorHeight = 1.0f;

}  // namespace

StatusBar::StatusBar() : Widget("StatusBar") {
    // Informational only: never steals focus.
    setFocusPolicy(FocusPolicy::None);
}

void StatusBar::setText(std::string text) {
    if (text_ == text) {
        return;
    }
    text_ = std::move(text);
    invalidateLayout();
    update();
}

void StatusBar::setRightText(std::string text) {
    if (right_text_ == text) {
        return;
    }
    right_text_ = std::move(text);
    invalidateLayout();
    update();
}

Size StatusBar::sizeHint() const {
    const Theme& theme_ref = theme();
    const Font& small_font = theme_ref.fonts.smallText;
    const float left_width = measureText(text_, small_font).width;
    const float right_width = measureText(right_text_, small_font).width;
    const float width =
        std::max(kMinimumWidth, left_width + right_width + kHorizontalPadding * 2.0f + kTextGap);
    return {width, theme_ref.metrics.statusBarHeight};
}

void StatusBar::paintEvent(PaintEvent& event) {
    Painter& painter = event.painter();
    const Theme& theme_ref = theme();
    const Rect area = rect();
    if (area.isEmpty()) {
        return;
    }
    const StyleProperties style = resolvedStyle();
    painter.fillRect(area, style.background.value_or(theme_ref.palette.surface));
    painter.fillRect(Rect{area.x, area.y, area.width, kSeparatorHeight}, theme_ref.palette.separator);

    const Font& small_font = theme_ref.fonts.smallText;
    const Rect text_area = area.deflated(Insets::symmetric(kHorizontalPadding, 0.0f));
    const TextAlignment left_alignment{TextHAlign::Left, TextVAlign::Middle};
    const TextAlignment right_alignment{TextHAlign::Right, TextVAlign::Middle};

    if (!text_.empty()) {
        const Color color = style.text.value_or(isEnabled() ? theme_ref.palette.text
                                                            : theme_ref.palette.textDisabled);
        painter.drawText(text_area, text_, style.font.value_or(small_font), color, left_alignment, false, true);
    }
    if (!right_text_.empty()) {
        const Color color = isEnabled() ? theme_ref.palette.textSecondary : theme_ref.palette.textDisabled;
        painter.drawText(text_area, right_text_, small_font, color, right_alignment, false, true);
    }
}

}  // namespace aurora
