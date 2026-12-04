#pragma once

#include <cstdint>
#include <optional>
#include <string>

#include "aurora/widgets/widget.hpp"

namespace aurora {

// Resolved at paint time against Theme::color(); declared here to keep the
// theme header out of every label translation unit.
enum class ColorRole : std::uint8_t;

// Static text label. Optionally wraps at the width passed to heightForWidth();
// an explicit color overrides the theme text color (disabled state included).
class Label : public Widget {
public:
    explicit Label(std::string text = {});
    ~Label() override = default;

    void setText(std::string text);
    [[nodiscard]] const std::string& text() const noexcept { return text_; }

    void setWrap(bool wrap);
    [[nodiscard]] bool wrap() const noexcept { return wrap_; }

    void setTextAlignment(TextAlignment alignment);
    [[nodiscard]] TextAlignment textAlignment() const noexcept { return alignment_; }

    // std::nullopt restores the automatic theme color.
    void setColor(std::optional<Color> color);
    [[nodiscard]] std::optional<Color> color() const noexcept { return color_; }

    // Resolved at paint time so the label follows theme switches; takes
    // precedence over setColor().
    void setColorRole(std::optional<ColorRole> role);

    [[nodiscard]] Size sizeHint() const override;
    [[nodiscard]] float heightForWidth(float width) const override;
    [[nodiscard]] bool hasHeightForWidth() const noexcept override { return wrap_; }
    void paintEvent(PaintEvent& event) override;

private:
    [[nodiscard]] static Insets contentInsets() noexcept;

    std::string text_;
    bool wrap_ = false;
    TextAlignment alignment_{};
    std::optional<Color> color_;
    std::optional<ColorRole> color_role_;
};

}  // namespace aurora


