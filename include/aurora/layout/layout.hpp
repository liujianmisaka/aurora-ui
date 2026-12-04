#pragma once

#include "aurora/core/constraints.hpp"
#include "aurora/core/types.hpp"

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
