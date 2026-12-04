#pragma once

#include <cstdint>
#include <string>

#include "aurora/core/signal.hpp"
#include "aurora/widgets/widget.hpp"

namespace aurora {

enum class ButtonVariant : std::uint8_t {
    Default,
    Primary,
    Ghost,
    Danger,
};

// Push button. Clicked by mouse (press + release inside) or by Space/Enter while
// focused. Colors follow the active theme for each variant and visual state.
class Button : public Widget {
public:
    explicit Button(std::string text = {});
    ~Button() override = default;

    void setText(std::string text);
    [[nodiscard]] const std::string& text() const noexcept { return text_; }

    void setVariant(ButtonVariant variant);
    [[nodiscard]] ButtonVariant variant() const noexcept { return variant_; }

    // Marks the dialog default button (stronger border while not focused).
    void setDefault(bool is_default);
    [[nodiscard]] bool isDefault() const noexcept { return default_; }

    Signal<void()> clicked;

    [[nodiscard]] Size sizeHint() const override;
    void paintEvent(PaintEvent& event) override;

protected:
    void mousePressEvent(MouseEvent& event) override;
    void mouseReleaseEvent(MouseEvent& event) override;
    void keyPressEvent(KeyEvent& event) override;

private:
    void activate();

    std::string text_;
    ButtonVariant variant_ = ButtonVariant::Default;
    bool default_ = false;
};

}  // namespace aurora
