// Aurora UI: read-only PropertyGrid implementation.
module;

#include <windows.h>

module aurora.ui;

import std;
import :internal;

namespace aurora {

namespace {

constexpr float kRowHeight = 26.0f;
constexpr float kPadding = 8.0f;
constexpr float kNameWidth = 150.0f;

}  // namespace

PropertyGrid::PropertyGrid() : Widget("PropertyGrid") {
    setFocusPolicy(FocusPolicy::StrongFocus);
}

PropertyGrid::~PropertyGrid() = default;

void PropertyGrid::setProperties(std::vector<PropertyEntry> properties) {
    properties_ = std::move(properties);
    selected_ = properties_.empty() ? -1 : 0;
    update();
    selectionChanged.emit(selected_);
}

void PropertyGrid::setSelectedIndex(int index) {
    if (properties_.empty()) {
        selected_ = -1;
        return;
    }
    selected_ = std::clamp(index, 0, static_cast<int>(properties_.size()) - 1);
    update();
    selectionChanged.emit(selected_);
}

float PropertyGrid::rowHeight() const {
    return kRowHeight;
}

std::vector<int> PropertyGrid::rowOrder() const {
    std::vector<int> order;
    std::string last_category;
    for (int index = 0; index < static_cast<int>(properties_.size()); ++index) {
        const PropertyEntry& entry = properties_[static_cast<std::size_t>(index)];
        if (entry.category != last_category) {
            order.push_back(-1 - index);
            last_category = entry.category;
        }
        order.push_back(index);
    }
    return order;
}

Size PropertyGrid::sizeHint() const {
    const int rows = static_cast<int>(rowOrder().size());
    return {360.0f, kPadding * 2.0f + static_cast<float>(std::max(1, rows)) * kRowHeight};
}

void PropertyGrid::paintEvent(PaintEvent& event) {
    Painter& painter = event.painter();
    const Theme& current_theme = theme();
    const Rect area = rect();
    painter.fillRoundedRect(area, current_theme.metrics.controlRadius,
                            current_theme.palette.surface);
    painter.drawRoundedRect(area, current_theme.metrics.controlRadius,
                            current_theme.palette.border);
    float y = area.y + kPadding;
    for (int row : rowOrder()) {
        if (row < 0) {
            const int index = -row - 1;
            const std::string& category = properties_[static_cast<std::size_t>(index)].category;
            painter.fillRect({area.x + 1.0f, y, area.width - 2.0f, kRowHeight},
                             current_theme.palette.surfaceAlt);
            painter.drawText({area.x + kPadding, y, area.width - kPadding * 2.0f, kRowHeight},
                             category, current_theme.fonts.bodyStrong,
                             current_theme.palette.text,
                             TextAlignment{TextHAlign::Left, TextVAlign::Middle}, false, false);
            y += kRowHeight;
            continue;
        }
        if (row == selected_) {
            painter.fillRect({area.x + 1.0f, y, area.width - 2.0f, kRowHeight},
                             current_theme.palette.selection);
        }
        const PropertyEntry& entry = properties_[static_cast<std::size_t>(row)];
        painter.drawText({area.x + kPadding, y, kNameWidth, kRowHeight}, entry.name,
                         current_theme.fonts.body, current_theme.palette.text,
                         TextAlignment{TextHAlign::Left, TextVAlign::Middle}, false, true);
        painter.drawText({area.x + kPadding + kNameWidth, y,
                          area.width - kPadding * 2.0f - kNameWidth, kRowHeight},
                         entry.value, current_theme.fonts.body,
                         current_theme.palette.textSecondary,
                         TextAlignment{TextHAlign::Left, TextVAlign::Middle}, false, true);
        y += kRowHeight;
    }
}

void PropertyGrid::mousePressEvent(MouseEvent& event) {
    if (event.button() != MouseButton::Left) {
        Widget::mousePressEvent(event);
        return;
    }
    const float local_y = event.position().y - (rect().y + kPadding);
    if (local_y < 0.0f) {
        return;
    }
    const int row_index = static_cast<int>(local_y / kRowHeight);
    const std::vector<int> rows = rowOrder();
    if (row_index < 0 || row_index >= static_cast<int>(rows.size())) {
        return;
    }
    const int row = rows[static_cast<std::size_t>(row_index)];
    if (row >= 0) {
        setSelectedIndex(row);
    }
    event.accept();
}

void PropertyGrid::keyPressEvent(KeyEvent& event) {
    if (properties_.empty()) {
        Widget::keyPressEvent(event);
        return;
    }
    switch (event.key()) {
        case Key::Down:
            setSelectedIndex(selected_ + 1);
            break;
        case Key::Up:
            setSelectedIndex(selected_ - 1);
            break;
        case Key::Home:
            setSelectedIndex(0);
            break;
        case Key::End:
            setSelectedIndex(static_cast<int>(properties_.size()) - 1);
            break;
        default:
            Widget::keyPressEvent(event);
            return;
    }
    event.accept();
}

}  // namespace aurora

