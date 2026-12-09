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

[[nodiscard]] constexpr bool isHorizontal(Orientation orientation) noexcept {
    return orientation == Orientation::Horizontal;
}

[[nodiscard]] std::vector<Widget*> visibleChildren(const Widget& parent) {
    std::vector<Widget*> children;
    children.reserve(parent.childCount());
    for (Widget* child : parent.children()) {
        if (child->isVisible()) {
            children.push_back(child);
        }
    }
    return children;
}

}  // namespace

BoxLayout::BoxLayout(Orientation orientation, float spacing) : orientation_(orientation), spacing_(spacing) {}

Size BoxLayout::measure(const Widget& parent, Constraints constraints) const {
    const bool horizontal = isHorizontal(orientation_);
    float main_extent = 0.0f;
    float cross_extent = 0.0f;
    std::size_t visible_count = 0;

    for (Widget* child : parent.children()) {
        if (!child->isVisible()) {
            continue;
        }
        // Natural size: measure with a loose constraint so sizeHint() is not
        // clamped by the space currently offered by the parent.
        const Size hint = measureChild(*child, Constraints::loose());
        if (visible_count > 0) {
            main_extent += spacing_;
        }
        main_extent += horizontal ? hint.width : hint.height;
        cross_extent = std::max(cross_extent, horizontal ? hint.height : hint.width);
        ++visible_count;
    }

    const float width = horizontal ? main_extent : cross_extent;
    const float height = horizontal ? cross_extent : main_extent;
    return constraints.constrain(Size{width + margins_.horizontal(), height + margins_.vertical()});
}

void BoxLayout::arrange(Widget& parent, Rect bounds) {
    const Rect content = contentRect(bounds);
    const bool horizontal = isHorizontal(orientation_);
    const float content_main = std::max(0.0f, horizontal ? content.width : content.height);
    const float content_cross = std::max(0.0f, horizontal ? content.height : content.width);
    const float cross_start = horizontal ? content.y : content.x;
    const float main_start = horizontal ? content.x : content.y;

    const std::vector<Widget*> children = visibleChildren(parent);
    if (children.empty()) {
        return;
    }

    std::vector<Size> hints;
    hints.reserve(children.size());
    float natural_main = 0.0f;
    std::size_t total_stretch = 0;
    for (Widget* child : children) {
        const Size hint = measureChild(*child, Constraints::loose());
        hints.push_back(hint);
        natural_main += horizontal ? hint.width : hint.height;
        total_stretch += static_cast<std::size_t>(std::max(0, child->layoutStretch()));
    }
    natural_main += spacing_ * static_cast<float>(children.size() - 1);

    // Vertical boxes know their final cross-axis width during arrange, so give
    // wrapping labels/content a chance to report their real height.
    if (!horizontal) {
        for (std::size_t index = 0; index < children.size(); ++index) {
            Widget& child = *children[index];
            if (!child.hasHeightForWidth()) {
                continue;
            }
            const float width = child.layoutAlignment() == Align::Stretch
                                    ? content_cross
                                    : std::min(hints[index].width, content_cross);
            const float wrapped_height = child.heightForWidth(width);
            if (wrapped_height > hints[index].height) {
                natural_main += wrapped_height - hints[index].height;
                hints[index].height = wrapped_height;
            }
        }
    }

    // Distribute the leftover main-axis space by layoutStretch(). With no
    // positive stretch the children stay compact at their natural size.
    const float leftover = content_main - natural_main;
    std::vector<float> main_sizes(children.size(), 0.0f);
    for (std::size_t index = 0; index < children.size(); ++index) {
        main_sizes[index] = horizontal ? hints[index].width : hints[index].height;
    }

    if (leftover > 0.0f && total_stretch > 0) {
        float unassigned = leftover;
        std::size_t weight_remaining = total_stretch;
        for (std::size_t index = 0; index < children.size(); ++index) {
            const std::size_t stretch = static_cast<std::size_t>(std::max(0, children[index]->layoutStretch()));
            if (stretch == 0) {
                continue;
            }
            // The last stretched child absorbs the rounding residual so that the
            // distributed shares add up to `leftover` exactly.
            const float share = stretch == weight_remaining
                                    ? unassigned
                                    : leftover * static_cast<float>(stretch) / static_cast<float>(total_stretch);
            main_sizes[index] += share;
            unassigned -= share;
            weight_remaining -= stretch;
        }
    } else if (leftover < 0.0f) {
        // Not enough space: shrink flex (stretch > 0) children first, then any
        // child, proportionally, without going below zero. This keeps a window
        // usable when it is smaller than the natural content size (e.g. the
        // gallery at 1080p / 175% DPI) instead of pushing siblings off-screen.
        float deficit = -leftover;
        float stretchable = 0.0f;
        for (std::size_t index = 0; index < children.size(); ++index) {
            if (children[index]->layoutStretch() > 0) {
                stretchable += main_sizes[index];
            }
        }
        if (stretchable > 0.0f) {
            const float to_remove = std::min(deficit, stretchable);
            for (std::size_t index = 0; index < children.size(); ++index) {
                if (children[index]->layoutStretch() <= 0) {
                    continue;
                }
                const float share = to_remove * main_sizes[index] / stretchable;
                main_sizes[index] = std::max(0.0f, main_sizes[index] - share);
            }
            deficit -= to_remove;
        }
        if (deficit > 0.0f) {
            float total = 0.0f;
            for (const float size : main_sizes) {
                total += size;
            }
            if (total > 0.0f) {
                for (float& size : main_sizes) {
                    size = std::max(0.0f, size - deficit * size / total);
                }
            }
        }
    }

    float cursor = main_start;
    for (std::size_t index = 0; index < children.size(); ++index) {
        Widget& child = *children[index];
        const Size& hint = hints[index];
        const float main_size = main_sizes[index];
        float cross_size = std::min(horizontal ? hint.height : hint.width, content_cross);
        cross_size = std::max(0.0f, cross_size);

        float cross_offset = 0.0f;
        switch (child.layoutAlignment()) {
            case Align::Start:
                break;
            case Align::Center:
                cross_offset = std::max(0.0f, (content_cross - cross_size) * 0.5f);
                break;
            case Align::End:
                cross_offset = std::max(0.0f, content_cross - cross_size);
                break;
            case Align::Stretch:
                cross_size = content_cross;
                break;
        }

        const float cross_position = cross_start + cross_offset;
        if (horizontal) {
            child.setGeometry(Rect{cursor, cross_position, main_size, cross_size});
        } else {
            child.setGeometry(Rect{cross_position, cursor, cross_size, main_size});
        }
        cursor += main_size + spacing_;
    }
}

}  // namespace aurora
