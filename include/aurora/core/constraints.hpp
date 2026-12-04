#pragma once

#include <algorithm>
#include <limits>

#include "aurora/core/types.hpp"

namespace aurora {

// Space available to a widget during a measure pass. Lives in core so widget
// headers do not need to include the full layout module.
struct Constraints {
    Size min{0.0f, 0.0f};
    Size max{std::numeric_limits<float>::max(), std::numeric_limits<float>::max()};

    [[nodiscard]] static constexpr float unbounded() { return std::numeric_limits<float>::max(); }

    [[nodiscard]] static constexpr Constraints tight(Size size) { return {size, size}; }
    [[nodiscard]] static constexpr Constraints loose(Size max_size = {unbounded(), unbounded()}) {
        return {Size{0.0f, 0.0f}, max_size};
    }
    [[nodiscard]] static constexpr Constraints fixedWidth(float width, Constraints vertical = loose()) {
        return {{width, vertical.min.height}, {width, vertical.max.height}};
    }
    [[nodiscard]] static constexpr Constraints fixedHeight(float height, Constraints horizontal = loose()) {
        return {{horizontal.min.width, height}, {horizontal.max.width, height}};
    }

    [[nodiscard]] constexpr Size constrain(Size size) const {
        // std::clamp is UB when min > max; normalize by applying max first.
        const auto bound = [](float value, float low, float high) {
            return std::max(low, std::min(value, high));
        };
        return {bound(size.width, min.width, max.width), bound(size.height, min.height, max.height)};
    }
    [[nodiscard]] constexpr bool hasBoundedWidth() const { return max.width < unbounded(); }
    [[nodiscard]] constexpr bool hasBoundedHeight() const { return max.height < unbounded(); }
    [[nodiscard]] constexpr Constraints deflated(Insets insets) const {
        const Size out_min{std::max(0.0f, min.width - insets.horizontal()),
                           std::max(0.0f, min.height - insets.vertical())};
        const Size out_max{std::max(out_min.width, max.width - insets.horizontal()),
                           std::max(out_min.height, max.height - insets.vertical())};
        return {out_min, out_max};
    }
    [[nodiscard]] constexpr Constraints loosen() const { return {{0.0f, 0.0f}, max}; }
};

}  // namespace aurora
