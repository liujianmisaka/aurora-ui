#pragma once

#include "aurora/layout/layout.hpp"

namespace aurora {

// Lays visible children out row-major in a fixed number of columns.
//
// Column widths are the largest child sizeHint width per column, row heights the
// largest sizeHint height per row; a trailing partial row/column simply has
// fewer cells. `spacing` separates columns and rows, margins
// (Layout::setMargins) surround the whole grid.
//
// Expanding policy (deliberately simple): when arrange() gets a content rect
// wider than the natural grid, all leftover width is given to the last used
// column (so a "label + editor" form grows its editor column). Leftover height
// is not distributed and stays below the last row.
//
// Children are aligned inside their cell with Widget::layoutAlignment() on both
// axes (default Align::Stretch fills the cell).
class GridLayout final : public Layout {
public:
    explicit GridLayout(int column_count, float spacing = 8.0f);

    [[nodiscard]] int columnCount() const noexcept { return column_count_; }
    [[nodiscard]] float spacing() const noexcept { return spacing_; }

    // Clamped to at least 1. These setters cannot invalidate the owner (Layout
    // has no back pointer); call Widget::invalidateLayout() afterwards.
    void setColumnCount(int column_count);
    void setSpacing(float spacing) noexcept { spacing_ = spacing; }

    [[nodiscard]] Size measure(const Widget& parent, Constraints constraints) const override;
    void arrange(Widget& parent, Rect bounds) override;

private:
    int column_count_;
    float spacing_;
};

}  // namespace aurora
