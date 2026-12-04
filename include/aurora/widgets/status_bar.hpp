#pragma once

#include <string>

#include "aurora/widgets/widget.hpp"

namespace aurora {

// Single-row status bar: left-aligned primary text, right-aligned secondary
// text, small font and a 1 DIP separator along the top edge. Never takes focus.
class StatusBar : public Widget {
public:
    StatusBar();
    ~StatusBar() override = default;

    void setText(std::string text);
    [[nodiscard]] const std::string& text() const noexcept { return text_; }

    void setRightText(std::string text);
    [[nodiscard]] const std::string& rightText() const noexcept { return right_text_; }

    [[nodiscard]] Size sizeHint() const override;
    void paintEvent(PaintEvent& event) override;

private:
    std::string text_;
    std::string right_text_;
};

}  // namespace aurora
