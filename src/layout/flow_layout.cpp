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

// Natural sizes of the visible children plus the greedy line breaking. Each
// entry of `row_starts` is the index of the first child of a row.
struct FlowMetrics {
    std::vector<Size> hints;
    std::vector<std::size_t> row_starts;
};

template <typename MeasureFn>
[[nodiscard]] FlowMetrics computeFlowMetrics(const std::vector<Widget*>& children, float available_width,
                                             float spacing, const MeasureFn& measure_child) {
    FlowMetrics metrics;
    if (children.empty()) {
        return metrics;
    }
    metrics.hints.reserve(children.size());
    for (Widget* child : children) {
        metrics.hints.push_back(measure_child(*child));
    }

    metrics.row_starts.push_back(0);
    float row_width = metrics.hints.front().width;
    for (std::size_t index = 1; index < metrics.hints.size(); ++index) {
        const float item_width = metrics.hints[index].width;
        if (row_width + spacing + item_width > available_width) {
            metrics.row_starts.push_back(index);
            row_width = item_width;
        } else {
            row_width += spacing + item_width;
        }
    }
    return metrics;
}

// One past the last child index of `row`.
[[nodiscard]] std::size_t rowEnd(const FlowMetrics& metrics, std::size_t row, std::size_t child_count) {
    return row + 1 < metrics.row_starts.size() ? metrics.row_starts[row + 1] : child_count;
}

}  // namespace

FlowLayout::FlowLayout(float spacing) : spacing_(spacing) {}

Size FlowLayout::measure(const Widget& parent, Constraints constraints) const {
    const std::vector<Widget*> children = visibleChildren(parent);
    if (children.empty()) {
        return constraints.constrain(Size{margins_.horizontal(), margins_.vertical()});
    }
    const float available_width = constraints.hasBoundedWidth()
                                      ? std::max(0.0f, constraints.max.width - margins_.horizontal())
                                      : Constraints::unbounded();
    const FlowMetrics metrics =
        computeFlowMetrics(children, available_width, spacing_, [this](const Widget& child) {
            return measureChild(child, Constraints::loose());
        });

    float total_width = 0.0f;
    float total_height = 0.0f;
    for (std::size_t row = 0; row < metrics.row_starts.size(); ++row) {
        const std::size_t begin = metrics.row_starts[row];
        const std::size_t end = rowEnd(metrics, row, children.size());
        float row_width = 0.0f;
        float row_height = 0.0f;
        for (std::size_t index = begin; index < end; ++index) {
            if (index > begin) {
                row_width += spacing_;
            }
            row_width += metrics.hints[index].width;
            row_height = std::max(row_height, metrics.hints[index].height);
        }
        total_width = std::max(total_width, row_width);
        if (row > 0) {
            total_height += spacing_;
        }
        total_height += row_height;
    }
    return constraints.constrain(
        Size{total_width + margins_.horizontal(), total_height + margins_.vertical()});
}

void FlowLayout::arrange(Widget& parent, Rect bounds) {
    const Rect content = contentRect(bounds);
    const std::vector<Widget*> children = visibleChildren(parent);
    if (children.empty()) {
        return;
    }
    const float available_width = std::max(0.0f, content.width);
    const FlowMetrics metrics =
        computeFlowMetrics(children, available_width, spacing_, [this](const Widget& child) {
            return measureChild(child, Constraints::loose());
        });

    float cursor_y = content.y;
    for (std::size_t row = 0; row < metrics.row_starts.size(); ++row) {
        const std::size_t begin = metrics.row_starts[row];
        const std::size_t end = rowEnd(metrics, row, children.size());
        float row_height = 0.0f;
        for (std::size_t index = begin; index < end; ++index) {
            row_height = std::max(row_height, metrics.hints[index].height);
        }

        float cursor_x = content.x;
        for (std::size_t index = begin; index < end; ++index) {
            Widget& child = *children[index];
            const float item_width = metrics.hints[index].width;
            float item_height = metrics.hints[index].height;
            float offset_y = 0.0f;
            switch (child.layoutAlignment()) {
                case Align::Start:
                    break;
                case Align::Center:
                    offset_y = (row_height - item_height) * 0.5f;
                    break;
                case Align::End:
                    offset_y = row_height - item_height;
                    break;
                case Align::Stretch:
                    item_height = row_height;
                    break;
            }
            child.setGeometry(Rect{cursor_x, cursor_y + offset_y, item_width, item_height});
            cursor_x += item_width + spacing_;
        }
        cursor_y += row_height + spacing_;
    }
}

}  // namespace aurora
