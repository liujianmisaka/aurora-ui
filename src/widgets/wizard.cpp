// Aurora UI: minimal Wizard implementation.
module;

#include <windows.h>

module aurora.ui;

import std;
import :internal;

namespace aurora {

namespace {

constexpr float kPadding = 16.0f;
constexpr float kButtonWidth = 84.0f;
constexpr float kButtonHeight = 28.0f;

}  // namespace

Wizard::Wizard() : Widget("Wizard") {
    setFocusPolicy(FocusPolicy::StrongFocus);
}

Wizard::~Wizard() = default;

void Wizard::setPages(std::vector<WizardPage> pages) {
    pages_ = std::move(pages);
    current_ = 0;
    update();
    notifyPage();
}

void Wizard::setCurrentIndex(int index) {
    if (pages_.empty()) {
        current_ = 0;
        return;
    }
    current_ = std::clamp(index, 0, static_cast<int>(pages_.size()) - 1);
    update();
    notifyPage();
}

bool Wizard::isLastPage() const noexcept {
    return !pages_.empty() && current_ >= static_cast<int>(pages_.size()) - 1;
}

bool Wizard::next() {
    if (pages_.empty() || isLastPage()) {
        return false;
    }
    ++current_;
    update();
    notifyPage();
    return true;
}

bool Wizard::back() {
    if (pages_.empty() || current_ <= 0) {
        return false;
    }
    --current_;
    update();
    notifyPage();
    return true;
}

void Wizard::finish() {
    if (isLastPage()) {
        finished.emit();
    }
}

void Wizard::notifyPage() {
    pageChanged.emit(current_);
}

Size Wizard::sizeHint() const {
    return {420.0f, 260.0f};
}

Rect Wizard::backButtonRect() const {
    const Rect area = rect();
    return {area.right() - kPadding - kButtonWidth * 2.0f - 8.0f,
            area.bottom() - kPadding - kButtonHeight, kButtonWidth, kButtonHeight};
}

Rect Wizard::nextButtonRect() const {
    const Rect area = rect();
    return {area.right() - kPadding - kButtonWidth,
            area.bottom() - kPadding - kButtonHeight, kButtonWidth, kButtonHeight};
}

void Wizard::paintEvent(PaintEvent& event) {
    Painter& painter = event.painter();
    const Theme& current_theme = theme();
    const Rect area = rect();
    painter.fillRoundedRect(area, current_theme.metrics.controlRadius,
                            current_theme.palette.surface);
    painter.drawRoundedRect(area, current_theme.metrics.controlRadius,
                            current_theme.palette.border);
    if (pages_.empty()) {
        return;
    }
    const WizardPage& page = pages_[static_cast<std::size_t>(current_)];
    painter.drawText({area.x + kPadding, area.y + kPadding, area.width - kPadding * 2.0f, 26.0f},
                     page.title, current_theme.fonts.title,
                     current_theme.palette.text,
                     TextAlignment{TextHAlign::Left, TextVAlign::Middle}, false, false);
    painter.drawLine({area.x + kPadding, area.y + kPadding + 30.0f},
                     {area.right() - kPadding, area.y + kPadding + 30.0f},
                     current_theme.palette.border);
    painter.drawText({area.x + kPadding, area.y + kPadding + 40.0f,
                      area.width - kPadding * 2.0f, area.height - 120.0f},
                     page.description, current_theme.fonts.body,
                     current_theme.palette.text,
                     TextAlignment{TextHAlign::Left, TextVAlign::Top}, true, false);
    const std::string indicator =
        std::to_string(current_ + 1) + " / " + std::to_string(pages_.size());
    painter.drawText({area.x + kPadding, backButtonRect().y, 80.0f, kButtonHeight}, indicator,
                     current_theme.fonts.body, current_theme.palette.textSecondary,
                     TextAlignment{TextHAlign::Left, TextVAlign::Middle}, false, false);
    painter.fillRoundedRect(backButtonRect(), current_theme.metrics.controlRadius,
                            current_theme.palette.surfaceAlt);
    painter.drawRoundedRect(backButtonRect(), current_theme.metrics.controlRadius,
                            current_theme.palette.border);
    painter.drawText(backButtonRect(), "Back", current_theme.fonts.body,
                     current_theme.palette.text,
                     TextAlignment{TextHAlign::Center, TextVAlign::Middle}, false, false);
    painter.fillRoundedRect(nextButtonRect(), current_theme.metrics.controlRadius,
                            current_theme.palette.accent);
    painter.drawText(nextButtonRect(), isLastPage() ? "Finish" : "Next",
                     current_theme.fonts.body, current_theme.palette.onAccent,
                     TextAlignment{TextHAlign::Center, TextVAlign::Middle}, false, false);
}

void Wizard::mousePressEvent(MouseEvent& event) {
    if (event.button() == MouseButton::Left) {
        if (backButtonRect().contains(event.position())) {
            if (!back()) {
                return;
            }
            event.accept();
            return;
        }
        if (nextButtonRect().contains(event.position())) {
            if (isLastPage()) {
                finish();
            } else {
                next();
            }
            event.accept();
            return;
        }
    }
    Widget::mousePressEvent(event);
}

void Wizard::keyPressEvent(KeyEvent& event) {
    switch (event.key()) {
        case Key::Right:
        case Key::Enter:
        case Key::Space:
            if (isLastPage()) {
                finish();
            } else {
                next();
            }
            break;
        case Key::Left:
            if (!back()) {
                return;
            }
            break;
        default:
            Widget::keyPressEvent(event);
            return;
    }
    event.accept();
}

}  // namespace aurora

