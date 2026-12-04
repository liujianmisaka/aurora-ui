#pragma once

#include "aurora/widgets/widget.hpp"

namespace aurora {

// Read-only progress indicator. Value is normalized to [0, 1]. A short bar
// (8 DIP high) by default; enabling the text label grows it to 20 DIP.
class ProgressBar : public Widget {
public:
    ProgressBar();
    ~ProgressBar() override = default;

    void setValue(float value);  // clamped to [0, 1]
    [[nodiscard]] float value() const noexcept { return value_; }

    void setShowText(bool show);
    [[nodiscard]] bool showText() const noexcept { return show_text_; }

    [[nodiscard]] Size sizeHint() const override;
    void paintEvent(PaintEvent& event) override;

private:
    float value_ = 0.0f;
    bool show_text_ = false;
};

}  // namespace aurora
