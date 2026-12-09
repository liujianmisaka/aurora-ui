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

// Track metrics of the visible children, in row-major order.
struct GridMetrics {
    std::size_t columns_used = 0;
    std::vector<Size> hints;         // one natural size per visible child
    std::vector<float> column_widths;
    std::vector<float> row_heights;
};

template <typename MeasureFn>
[[nodiscard]] GridMetrics computeGridMetrics(const std::vector<Widget*>& children, int column_count,
                                             const MeasureFn& measure_child) {
    GridMetrics metrics;
    const std::size_t columns = static_cast<std::size_t>(std::max(1, column_count));
    metrics.columns_used = std::min(children.size(), columns);
    if (children.empty()) {
        return metrics;
    }
    const std::size_t rows = (children.size() + columns - 1) / columns;
    metrics.hints.reserve(children.size());
    metrics.column_widths.assign(metrics.columns_used, 0.0f);
    metrics.row_heights.assign(rows, 0.0f);
    for (std::size_t index = 0; index < children.size(); ++index) {
        const Size hint = measure_child(*children[index]);
        metrics.hints.push_back(hint);
        const std::size_t column = index % columns;
        const std::size_t row = index / columns;
        metrics.column_widths[column] = std::max(metrics.column_widths[column], hint.width);
        metrics.row_heights[row] = std::max(metrics.row_heights[row], hint.height);
    }
    return metrics;
}

// Sum of the track extents including the gaps between them.
[[nodiscard]] float totalExtent(const std::vector<float>& extents, float spacing) {
    if (extents.empty()) {
        return 0.0f;
    }
    float total = spacing * static_cast<float>(extents.size() - 1);
    for (const float extent : extents) {
        total += extent;
    }
    return total;
}

// Positions a child of natural size inside its grid cell according to the
// child's alignment (applied on both axes; Stretch fills the cell).
[[nodiscard]] Rect alignedRect(Rect cell, Size natural_size, Align alignment) {
    float width = std::min(natural_size.width, cell.width);
    float height = std::min(natural_size.height, cell.height);
    float position_x = cell.x;
    float position_y = cell.y;
    switch (alignment) {
        case Align::Start:
            break;
        case Align::Center:
            position_x += (cell.width - width) * 0.5f;
            position_y += (cell.height - height) * 0.5f;
            break;
        case Align::End:
            position_x += cell.width - width;
            position_y += cell.height - height;
            break;
        case Align::Stretch:
            width = cell.width;
            height = cell.height;
            break;
    }
    return {position_x, position_y, width, height};
}

}  // namespace

GridLayout::GridLayout(int column_count, float spacing) : column_count_(std::max(1, column_count)), spacing_(spacing) {}

void GridLayout::setColumnCount(int column_count) {
    column_count_ = std::max(1, column_count);
}

Size GridLayout::measure(const Widget& parent, Constraints constraints) const {
    const std::vector<Widget*> children = visibleChildren(parent);
    const GridMetrics metrics =
        computeGridMetrics(children, column_count_, [this](const Widget& child) {
            return measureChild(child, Constraints::loose());
        });
    const Size content{totalExtent(metrics.column_widths, spacing_), totalExtent(metrics.row_heights, spacing_)};
    return constraints.constrain(
        Size{content.width + margins_.horizontal(), content.height + margins_.vertical()});
}

void GridLayout::arrange(Widget& parent, Rect bounds) {
    const Rect content = contentRect(bounds);
    const std::vector<Widget*> children = visibleChildren(parent);
    if (children.empty()) {
        return;
    }
    GridMetrics metrics =
        computeGridMetrics(children, column_count_, [this](const Widget& child) {
            return measureChild(child, Constraints::loose());
        });
    if (metrics.columns_used == 0) {
        return;
    }

    // Simple expanding policy: if the parent is wider than the natural grid, the
    // last used column absorbs all the remaining width. Extra height is left
    // below the last row.
    const float available_width = std::max(0.0f, content.width);
    const float extra_width = available_width - totalExtent(metrics.column_widths, spacing_);
    if (extra_width > 0.0f) {
        metrics.column_widths[metrics.columns_used - 1] += extra_width;
    }

    const std::size_t columns = static_cast<std::size_t>(column_count_);
    std::vector<float> column_positions(metrics.columns_used);
    float cursor = content.x;
    for (std::size_t column = 0; column < metrics.columns_used; ++column) {
        column_positions[column] = cursor;
        cursor += metrics.column_widths[column] + spacing_;
    }

    std::vector<float> row_positions(metrics.row_heights.size());
    cursor = content.y;
    for (std::size_t row = 0; row < metrics.row_heights.size(); ++row) {
        row_positions[row] = cursor;
        cursor += metrics.row_heights[row] + spacing_;
    }

    for (std::size_t index = 0; index < children.size(); ++index) {
        const std::size_t column = index % columns;
        const std::size_t row = index / columns;
        const Rect cell{column_positions[column], row_positions[row], metrics.column_widths[column],
                        metrics.row_heights[row]};
        children[index]->setGeometry(alignedRect(cell, metrics.hints[index], children[index]->layoutAlignment()));
    }
}

}  // namespace aurora
