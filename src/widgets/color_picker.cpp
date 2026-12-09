// Aurora UI: ColorPicker implementation.
module;

#include <windows.h>

module aurora.ui;

import std;
import :internal;

namespace aurora {

namespace {

std::vector<Color> defaultPalette() {
    return {
        Color{0, 0, 0},       Color{64, 64, 64},    Color{128, 128, 128},
        Color{192, 192, 192}, Color{255, 255, 255}, Color{128, 0, 0},
        Color{255, 0, 0},     Color{255, 128, 0},   Color{255, 255, 0},
        Color{0, 128, 0},     Color{0, 255, 0},     Color{0, 255, 128},
        Color{0, 128, 255},   Color{0, 0, 255},     Color{128, 0, 255},
        Color{255, 0, 255},
    };
}

constexpr float kPadding = 6.0f;
constexpr float kCellSize = 22.0f;
constexpr float kCellGap = 4.0f;

}  // namespace

ColorPicker::ColorPicker() : Widget("ColorPicker") {
    setFocusPolicy(FocusPolicy::StrongFocus);
    palette_ = defaultPalette();
    current_ = palette_.front();
}

ColorPicker::~ColorPicker() = default;

void ColorPicker::setPalette(std::vector<Color> colors) {
    if (colors.empty()) {
        return;
    }
    palette_ = std::move(colors);
    selected_ = std::clamp(selected_, 0, static_cast<int>(palette_.size()) - 1);
    current_ = palette_[static_cast<std::size_t>(selected_)];
    update();
}

void ColorPicker::setColor(Color color) {
    current_ = color;
    selected_ = -1;
    for (int index = 0; index < static_cast<int>(palette_.size()); ++index) {
        const Color& candidate = palette_[static_cast<std::size_t>(index)];
        if (candidate.r == color.r && candidate.g == color.g && candidate.b == color.b &&
            candidate.a == color.a) {
            selected_ = index;
            break;
        }
    }
    update();
}

Color ColorPicker::color() const noexcept {
    return current_;
}

void ColorPicker::setColumns(int columns) {
    columns_ = std::clamp(columns, 1, 32);
    update();
}

Size ColorPicker::sizeHint() const {
    const int count = static_cast<int>(palette_.size());
    const int rows = std::max(1, (count + columns_ - 1) / columns_);
    return {kPadding * 2.0f + static_cast<float>(columns_) * (kCellSize + kCellGap) - kCellGap,
            kPadding * 2.0f + static_cast<float>(rows) * (kCellSize + kCellGap) - kCellGap};
}

Rect ColorPicker::cellRect(int index) const {
    const Rect area = rect();
    const int column = columns_ > 0 ? index % columns_ : 0;
    const int row = columns_ > 0 ? index / columns_ : 0;
    return {area.x + kPadding + static_cast<float>(column) * (kCellSize + kCellGap),
            area.y + kPadding + static_cast<float>(row) * (kCellSize + kCellGap), kCellSize,
            kCellSize};
}

void ColorPicker::selectIndex(int index) {
    if (index < 0 || index >= static_cast<int>(palette_.size())) {
        return;
    }
    const Color next = palette_[static_cast<std::size_t>(index)];
    selected_ = index;
    current_ = next;
    update();
    colorChanged.emit(next);
}

void ColorPicker::paintEvent(PaintEvent& event) {
    Painter& painter = event.painter();
    const Theme& current_theme = theme();
    painter.fillRoundedRect(rect(), current_theme.metrics.controlRadius,
                            current_theme.palette.surfaceAlt);
    painter.drawRoundedRect(rect(), current_theme.metrics.controlRadius,
                            hasFocus() ? current_theme.palette.accent
                                       : current_theme.palette.border);
    for (int index = 0; index < static_cast<int>(palette_.size()); ++index) {
        const Rect cell = cellRect(index);
        painter.fillRoundedRect(cell, 3.0f, palette_[static_cast<std::size_t>(index)]);
        if (index == selected_) {
            painter.drawRoundedRect(cell, 3.0f, current_theme.palette.accent, 2.0f);
        } else {
            painter.drawRoundedRect(cell, 3.0f, current_theme.palette.border);
        }
    }
}

void ColorPicker::mousePressEvent(MouseEvent& event) {
    if (event.button() != MouseButton::Left) {
        Widget::mousePressEvent(event);
        return;
    }
    for (int index = 0; index < static_cast<int>(palette_.size()); ++index) {
        if (cellRect(index).contains(event.position())) {
            selectIndex(index);
            event.accept();
            return;
        }
    }
    Widget::mousePressEvent(event);
}

void ColorPicker::keyPressEvent(KeyEvent& event) {
    const int count = static_cast<int>(palette_.size());
    int next = selected_;
    switch (event.key()) {
        case Key::Left:
            next = selected_ - 1;
            break;
        case Key::Right:
            next = selected_ + 1;
            break;
        case Key::Up:
            next = selected_ - columns_;
            break;
        case Key::Down:
            next = selected_ + columns_;
            break;
        case Key::Home:
            next = 0;
            break;
        case Key::End:
            next = count - 1;
            break;
        case Key::Enter:
        case Key::Space:
            if (selected_ >= 0) {
                colorChanged.emit(current_);
            }
            event.accept();
            return;
        default:
            Widget::keyPressEvent(event);
            return;
    }
    if (next >= 0 && next < count) {
        selectIndex(next);
        event.accept();
        return;
    }
    event.accept();
}

}  // namespace aurora
