#pragma once

#include <string>

#include "aurora/widgets/panel.hpp"

namespace aurora {

// Titled container. Inherits Panel's background/border/padding support and adds
// a rounded frame whose top border is interrupted by the title text. The top
// padding is always at least the title line height + 8 DIP.
class GroupBox : public Panel {
public:
    explicit GroupBox(std::string title = {});
    ~GroupBox() override = default;

    void setTitle(std::string title);
    [[nodiscard]] const std::string& title() const noexcept { return title_; }

    // Enforces padding.top >= title height + 8 before delegating to Panel.
    void setPadding(Insets padding);

    [[nodiscard]] Size sizeHint() const override;
    void paintEvent(PaintEvent& event) override;

private:
    void layoutEvent() override;
    [[nodiscard]] float titleHeight() const;
    [[nodiscard]] Insets effectivePadding() const;

    std::string title_;
};

}  // namespace aurora
