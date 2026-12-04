#pragma once

#include <string>

#include "aurora/core/signal.hpp"
#include "aurora/widgets/widget.hpp"

namespace aurora {

// Radio button: an 18 DIP circle plus a text label. Radio buttons that share the
// same parent are mutually exclusive: checking one unchecks its siblings.
class RadioButton : public Widget {
public:
    explicit RadioButton(std::string text = {});
    ~RadioButton() override = default;

    [[nodiscard]] bool isChecked() const noexcept { return checked_; }
    // setChecked(true) unchecks every sibling RadioButton under the same parent;
    // those siblings emit toggled(false).
    void setChecked(bool checked);

    void setText(std::string text);
    [[nodiscard]] const std::string& text() const noexcept { return text_; }

    Signal<void(bool)> toggled;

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
