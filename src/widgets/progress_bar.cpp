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

constexpr float kDefaultWidth = 200.0f;
constexpr float kBarHeight = 8.0f;
constexpr float kTextBarHeight = 20.0f;

}  // namespace

ProgressBar::ProgressBar() : Widget("ProgressBar") {
    setFocusPolicy(FocusPolicy::None);
}

void ProgressBar::setValue(float value) {
    const float clamped = clampf(value, 0.0f, 1.0f);
    if (nearlyEqual(value_, clamped)) {
        return;
    }
    value_ = clamped;
    update();
}

void ProgressBar::setShowText(bool show) {
    if (show_text_ == show) {
        return;
    }
    show_text_ = show;
    invalidateLayout();
    update();
}

Size ProgressBar::sizeHint() const {
    return {kDefaultWidth, show_text_ ? kTextBarHeight : kBarHeight};
}

void ProgressBar::paintEvent(PaintEvent& event) {
    Painter& painter = event.painter();
    const Theme& theme_ref = theme();
    const Rect area = rect();
    if (area.isEmpty()) {
        return;
    }
    const float radius = area.height * 0.5f;
    const StyleProperties style = resolvedStyle();
    painter.fillRoundedRect(area, style.radius.value_or(radius),
                            style.background.value_or(theme_ref.palette.surfaceAlt));

    const float filled_width = area.width * value_;
    if (filled_width > 0.0f) {
        const Rect progress{area.x, area.y, filled_width, area.height};
        painter.fillRoundedRect(progress, std::min(radius, filled_width * 0.5f),
                                style.accent.value_or(theme_ref.palette.accent));
    }

    if (show_text_) {
        const std::string label = std::format("{:.0f}%", value_ * 100.0f);
        painter.drawText(area, label, style.font.value_or(theme_ref.fonts.smallText),
                         style.text.value_or(theme_ref.palette.text),
                         TextAlignment{TextHAlign::Center, TextVAlign::Middle}, false, false);
    }
}

}  // namespace aurora
