#pragma once

#include "aurora/layout/layout.hpp"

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
