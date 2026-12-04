#pragma once

#include <cstdint>
#include <optional>

#include "aurora/widgets/widget.hpp"

namespace aurora {

enum class ColorRole : std::uint8_t;

// Generic container: optionally paints a rounded card background / border and
// arranges its children through its Layout inside the padding box.
class Panel : public Widget {
public:
    Panel();
    ~Panel() override = default;

    // Subclass-friendly constructor that records the real class name for
    // debugging (`GroupBox` uses this).
    explicit Panel(std::string_view type_name);

    void setPadding(Insets padding);
    [[nodiscard]] Insets padding() const noexcept { return padding_; }

    void setBackgroundColor(Color color);
    void clearBackgroundColor();
    [[nodiscard]] bool hasBackgroundColor() const noexcept { return background_.has_value(); }

    void setBorderColor(Color color);
    void clearBorderColor();
    [[nodiscard]] bool hasBorderColor() const noexcept { return border_.has_value(); }

    // Role-based colors are resolved at paint time, so cards follow light/dark
    // theme switches without rebuilding the UI. They take precedence over the
    // explicit colors above.
    void setBackgroundRole(std::optional<ColorRole> role);
    void setBorderRole(std::optional<ColorRole> role);

    void setCornerRadius(float radius);
    [[nodiscard]] float cornerRadius() const noexcept { return corner_radius_; }

    [[nodiscard]] Size sizeHint() const override;
    void paintEvent(PaintEvent& event) override;

private:
    void layoutEvent() override;

    Insets padding_;
    std::optional<Color> background_;
    std::optional<Color> border_;
    std::optional<ColorRole> background_role_;
    std::optional<ColorRole> border_role_;
    float corner_radius_ = 0.0f;
};

}  // namespace aurora


