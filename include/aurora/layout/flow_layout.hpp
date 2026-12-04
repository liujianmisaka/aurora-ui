#pragma once

#include "aurora/layout/layout.hpp"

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
