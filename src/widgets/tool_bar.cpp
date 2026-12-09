// Aurora UI: compact tool bar.
module aurora.ui;

import std;
import :internal;

namespace aurora {

ToolBar::ToolBar() : Panel("ToolBar") {
    setBackgroundRole(ColorRole::Surface);
    setCornerRadius(0.0f);
    setPadding(Insets{8.0f, 6.0f, 8.0f, 6.0f});
    setLayout<BoxLayout>(Orientation::Horizontal, 6.0f);
}

Button& ToolBar::addButton(std::string text) {
    auto& button = emplaceChild<Button>(std::move(text));
    button.setMinimumSize({72.0f, 30.0f});
    return button;
}

void ToolBar::addSeparator() {
    auto& separator = emplaceChild<Separator>(Orientation::Vertical);
    separator.setFixedSize({1.0f, 24.0f});
    separator.setLayoutAlignment(Align::Center);
}

void ToolBar::addSpacer() {
    auto& spacer = emplaceChild<Spacer>();
    spacer.setLayoutStretch(1);
}

}  // namespace aurora
