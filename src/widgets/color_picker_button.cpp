// Aurora UI: ColorPickerButton with popup ColorPicker.
module;

#include <windows.h>

module aurora.ui;

import std;
import :internal;

namespace aurora {

ColorPickerButton::ColorPickerButton() : Widget("ColorPickerButton") {
    setFocusPolicy(FocusPolicy::StrongFocus);
}

ColorPickerButton::~ColorPickerButton() = default;

void ColorPickerButton::setColor(Color color) {
    color_ = color;
    update();
}

bool ColorPickerButton::isPopupOpen() const noexcept {
    return popup_ != nullptr && popup_->isVisible();
}

void ColorPickerButton::openPopup() {
    if (popup_ == nullptr) {
        WindowOptions options;
        options.title = "Select color";
        options.size = {220.0f, 130.0f};
        options.minimumSize = {120.0f, 80.0f};
        options.resizable = false;
        options.centered = false;
        options.frame = WindowFrame::Borderless;
        options.toolWindow = true;
        options.darkTitleBar = false;
        popup_ = std::make_unique<Window>(options);
        auto content = std::make_unique<ColorPicker>();
        picker_ = content.get();
        picker_->setColor(color_);
        picker_->colorChanged.connect([this](Color color) {
            setColor(color);
            colorChanged.emit(color_);
            closePopup();
        });
        popup_->setContent(std::move(content));
        popup_->deactivated.connect([this] { closePopup(); });
    }
    if (picker_ != nullptr) {
        picker_->setColor(color_);
    }
    const Point origin = window() != nullptr
                             ? window()->contentToScreen({0.0f, rect().height + 2.0f})
                             : Point{0.0f, rect().height + 2.0f};
    popup_->setPosition(origin);
    popup_->show();
}

void ColorPickerButton::closePopup() {
    if (popup_ != nullptr) {
        popup_->hide();
    }
}

Size ColorPickerButton::sizeHint() const {
    return {140.0f, 32.0f};
}

void ColorPickerButton::paintEvent(PaintEvent& event) {
    Painter& painter = event.painter();
    const Theme& current_theme = theme();
    const Rect area = rect();
    painter.fillRoundedRect(area, current_theme.metrics.controlRadius,
                            current_theme.palette.surfaceAlt);
    painter.drawRoundedRect(area, current_theme.metrics.controlRadius,
                            hasFocus() ? current_theme.palette.accent
                                       : current_theme.palette.border);
    painter.fillRoundedRect(area.deflated(Insets::all(4.0f)), 3.0f, color_);
    painter.drawText({area.x + 8.0f, area.y, area.width - 16.0f, area.height},
                     "Color", current_theme.fonts.body, current_theme.palette.text,
                     TextAlignment{TextHAlign::Right, TextVAlign::Middle}, false, false);
}

void ColorPickerButton::mousePressEvent(MouseEvent& event) {
    if (event.button() == MouseButton::Left) {
        if (isPopupOpen()) {
            closePopup();
        } else {
            openPopup();
        }
        event.accept();
        return;
    }
    Widget::mousePressEvent(event);
}

}  // namespace aurora
