#pragma once

#include <optional>

#include "aurora/widgets/widget.hpp"

namespace aurora {

// Generic container: optionally paints a rounded card background / border and
// arranges its children through its Layout inside the padding box.
class Panel : public Widget {
public:
    Panel();
    ~Panel() override = default;

    void setPadding(Insets padding);
    [[nodiscard]] Insets padding() const noexcept { return padding_; }

    void setBackgroundColor(Color color);
    void clearBackgroundColor();
    [[nodiscard]] bool hasBackgroundColor() const noexcept { return background_.has_value(); }

    void setBorderColor(Color color);
    void clearBorderColor();
    [[nodiscard]] bool hasBorderColor() const noexcept { return border_.has_value(); }

    void setCornerRadius(float radius);
    [[nodiscard]] float cornerRadius() const noexcept { return corner_radius_; }

    [[nodiscard]] Size sizeHint() const override;
    void paintEvent(PaintEvent& event) override;

private:
    void layoutEvent() override;

    Insets padding_;
    std::optional<Color> background_;
    std::optional<Color> border_;
    float corner_radius_ = 0.0f;
};

}  // namespace aurora
