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

constexpr float kDefaultLength = 120.0f;
constexpr float kThickness = 1.0f;

}  // namespace

Separator::Separator(Orientation orientation) : Widget("Separator"), orientation_(orientation) {
    setFocusPolicy(FocusPolicy::None);
}

void Separator::setOrientation(Orientation orientation) {
    if (orientation_ == orientation) {
        return;
    }
    orientation_ = orientation;
    invalidateLayout();
    update();
}

Size Separator::sizeHint() const {
    if (orientation_ == Orientation::Horizontal) {
        return {kDefaultLength, kThickness};
    }
    return {kThickness, kDefaultLength};
}

void Separator::paintEvent(PaintEvent& event) {
    Painter& painter = event.painter();
    const Theme& theme_ref = theme();
    const Rect area = rect();
    if (area.isEmpty()) {
        return;
    }
    const Color color = theme_ref.palette.separator;
    if (orientation_ == Orientation::Horizontal) {
        const float y = area.height * 0.5f;
        painter.drawLine({0.0f, y}, {area.width, y}, color, kThickness);
    } else {
        const float x = area.width * 0.5f;
        painter.drawLine({x, 0.0f}, {x, area.height}, color, kThickness);
    }
}

}  // namespace aurora
