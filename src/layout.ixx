// Aurora UI public module partition: Layout managers.
export module aurora.ui:layout;

import std;
import aurora.core;

export {
// ===== layout/layout.hpp =====

namespace aurora {



class Widget;



// Base class for layout managers. Layouts measure a parent's children and

// assign their geometry once the parent's size is known.

class Layout {

public:

    virtual ~Layout() = default;

    Layout(const Layout&) = delete;

    Layout& operator=(const Layout&) = delete;



    void setMargins(Insets margins) noexcept { margins_ = margins; }

    [[nodiscard]] Insets margins() const noexcept { return margins_; }



    // Natural size of the parent's content, including margins.

    [[nodiscard]] virtual Size measure(const Widget& parent, Constraints constraints) const = 0;

    // Arrange children inside `bounds` (the parent's local DIP rect).

    virtual void arrange(Widget& parent, Rect bounds) = 0;



protected:

    Layout() = default;



    [[nodiscard]] Size measureChild(const Widget& child, Constraints constraints) const;

    [[nodiscard]] Rect contentRect(Rect bounds) const { return bounds.deflated(margins_); }



    Insets margins_;

};



}  // namespace aurora



// ===== layout/box_layout.hpp =====

namespace aurora {



// Lays visible children out in a single row (Horizontal) or column (Vertical).

//

// Main axis: every child first receives its natural size (sizeHint(), measured

// through Widget::measure()). The leftover space is then distributed

// proportionally to Widget::layoutStretch(); children with a zero stretch keep

// their natural size. When no child has a positive stretch the leftover space

// stays unused and the children are packed from the start of the content rect.

//

// Cross axis: Widget::layoutAlignment() (default Align::Stretch fills the

// available extent). Margins (Layout::setMargins) surround the whole content;

// `spacing` is inserted between adjacent visible children only.

class BoxLayout final : public Layout {

public:

    explicit BoxLayout(Orientation orientation, float spacing = 8.0f);



    [[nodiscard]] Orientation orientation() const noexcept { return orientation_; }

    [[nodiscard]] float spacing() const noexcept { return spacing_; }



    // These setters cannot invalidate the owner (Layout has no back pointer);

    // call Widget::invalidateLayout() on the owning widget afterwards.

    void setOrientation(Orientation orientation) noexcept { orientation_ = orientation; }

    void setSpacing(float spacing) noexcept { spacing_ = spacing; }



    [[nodiscard]] Size measure(const Widget& parent, Constraints constraints) const override;

    void arrange(Widget& parent, Rect bounds) override;



private:

    Orientation orientation_;

    float spacing_;

};



}  // namespace aurora



// ===== layout/grid_layout.hpp =====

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



// ===== layout/flow_layout.hpp =====

namespace aurora {



// Packs visible children left to right and wraps to the next line when the next

// child no longer fits into the available width.

//

// measure(): with a bounded width the natural size is the bounding box of the

// wrapped rows; with an unbounded width all children stay on a single line.

// arrange(): the children are re-flowed using the width of the content rect so

// the result depends on the final parent size. `spacing` is both the horizontal

// and vertical gap; margins (Layout::setMargins) are added around the rows.

//

// A child keeps its natural width. Widget::layoutAlignment() controls the

// vertical placement inside its row (default Align::Stretch fills the row

// height).

class FlowLayout final : public Layout {

public:

    explicit FlowLayout(float spacing = 8.0f);



    [[nodiscard]] float spacing() const noexcept { return spacing_; }



    // Does not invalidate the owner (Layout has no back pointer); call

    // Widget::invalidateLayout() on the owning widget afterwards.

    void setSpacing(float spacing) noexcept { spacing_ = spacing; }



    [[nodiscard]] Size measure(const Widget& parent, Constraints constraints) const override;

    void arrange(Widget& parent, Rect bounds) override;



private:

    float spacing_;

};



}  // namespace aurora



}  // export


