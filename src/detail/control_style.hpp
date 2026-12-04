// Shared painting helpers for built-in controls. Internal header.
//
// Goal: every control paints hover/pressed/focus/disabled states the same way.
// Controls should prefer these helpers over ad-hoc brushes so that light/dark
// themes stay consistent.
#pragma once

#include <algorithm>
#include <cstdint>
#include <optional>

#include "aurora/paint/painter.hpp"
#include "aurora/theme/theme.hpp"

namespace aurora::detail {

struct ControlVisualState {
    bool hovered = false;
    bool pressed = false;
    bool focused = false;
    bool enabled = true;
};

// Source-over blend of `layer` on top of `base` (both usually opaque).
[[nodiscard]] inline Color overlay(Color base, Color layer) {
    if (layer.a == 0) {
        return base;
    }
    const float alpha = static_cast<float>(layer.a) / 255.0f;
    const auto blend = [alpha](std::uint8_t bottom, std::uint8_t top) {
        return static_cast<std::uint8_t>(static_cast<float>(bottom) * (1.0f - alpha) +
                                         static_cast<float>(top) * alpha);
    };
    return Color{blend(base.r, layer.r), blend(base.g, layer.g), blend(base.b, layer.b), base.a};
}

// Applies hover/pressed overlays for an enabled control.
[[nodiscard]] inline Color interactiveFill(Color base, const Theme& theme, const ControlVisualState& state) {
    if (!state.enabled) {
        return base;
    }
    if (state.pressed) {
        return overlay(base, theme.palette.pressedOverlay);
    }
    if (state.hovered) {
        return overlay(base, theme.palette.hoverOverlay);
    }
    return base;
}

inline void paintFocusRing(Painter& painter, Rect rect, float radius, const Theme& theme) {
    const float width = theme.metrics.focusRingWidth;
    if (width <= 0.0f) {
        return;
    }
    painter.drawRoundedRect(rect.deflated(Insets::all(width * 0.5f)), radius, theme.palette.focusRing, width);
}

inline void paintSurface(Painter& painter, Rect rect, float radius, Color fill, std::optional<Color> border,
                         const Theme& theme) {
    painter.fillRoundedRect(rect, radius, fill);
    if (border.has_value() && border->a > 0) {
        const float width = theme.metrics.borderWidth;
        painter.drawRoundedRect(rect.deflated(Insets::all(width * 0.5f)), radius, *border, width);
    }
}

// A crisp check mark inside `box`.
inline void drawCheckMark(Painter& painter, Rect box, Color color, float width = 2.0f) {
    Path path;
    path.moveTo({box.x + box.width * 0.20f, box.y + box.height * 0.52f});
    path.lineTo({box.x + box.width * 0.42f, box.y + box.height * 0.74f});
    path.lineTo({box.x + box.width * 0.80f, box.y + box.height * 0.28f});
    painter.drawPath(path, color, width);
}

inline void drawChevron(Painter& painter, Point center, float size, Color color, bool pointing_up = false,
                        float width = 1.6f) {
    Path path;
    const float half = size * 0.5f;
    const float quarter = size * 0.25f;
    if (pointing_up) {
        path.moveTo({center.x - half, center.y + quarter});
        path.lineTo({center.x, center.y - quarter});
        path.lineTo({center.x + half, center.y + quarter});
    } else {
        path.moveTo({center.x - half, center.y - quarter});
        path.lineTo({center.x, center.y + quarter});
        path.lineTo({center.x + half, center.y - quarter});
    }
    painter.drawPath(path, color, width);
}

// Filled circle used by radio buttons / slider thumbs.
inline void drawDot(Painter& painter, Point center, float radius, Color color) {
    painter.fillCircle(center, radius, color);
}

// Clamps a value to [low, high].
[[nodiscard]] inline float clampValue(float value, float low, float high) {
    return std::clamp(value, low, high);
}

}  // namespace aurora::detail
