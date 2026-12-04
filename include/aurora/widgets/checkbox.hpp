#pragma once

#include <string>

#include "aurora/core/signal.hpp"
#include "aurora/widgets/widget.hpp"

namespace aurora {

// Two-state check box: an 18 DIP rounded square plus a text label. Clicking
// anywhere on the widget or pressing Space while focused toggles it.
class CheckBox : public Widget {
public:
    explicit CheckBox(std::string text = {});
    ~CheckBox() override = default;

    [[nodiscard]] bool isChecked() const noexcept { return checked_; }
    void setChecked(bool checked);
    void toggle();

    void setText(std::string text);
    [[nodiscard]] const std::string& text() const noexcept { return text_; }

    // Emitted after the checked state changes (user or programmatic).
    Signal<void(bool)> toggled;
    // Emitted when the user activates the check box (mouse release or Space).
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
    bool checked_ = false;
};

}  // namespace aurora
