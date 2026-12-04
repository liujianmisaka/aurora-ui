#pragma once

#include "aurora/widgets/widget.hpp"

namespace aurora {

// Thin divider line. Horizontal separators are 1 DIP tall (and vice versa);
// they stretch along their length when the layout gives them extra space.
class Separator : public Widget {
public:
    explicit Separator(Orientation orientation = Orientation::Horizontal);
    ~Separator() override = default;

    void setOrientation(Orientation orientation);
    [[nodiscard]] Orientation orientation() const noexcept { return orientation_; }

    [[nodiscard]] Size sizeHint() const override;
    void paintEvent(PaintEvent& event) override;

private:
    Orientation orientation_ = Orientation::Horizontal;
};

}  // namespace aurora
