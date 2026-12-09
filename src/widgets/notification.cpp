// Aurora UI: in-app Notification banner.
module;

#include <windows.h>

module aurora.ui;

import std;
import :internal;

namespace aurora {

namespace {

constexpr float kPadding = 14.0f;
constexpr float kAccentWidth = 4.0f;

}  // namespace

Notification::Notification() : Widget("Notification") {}

Notification::~Notification() = default;

void Notification::setTitle(std::string title) {
    title_ = std::move(title);
    update();
}

void Notification::setMessage(std::string message) {
    message_ = std::move(message);
    update();
}

void Notification::setSeverity(NotificationSeverity severity) {
    severity_ = severity;
    update();
}

Size Notification::sizeHint() const {
    return {320.0f, 72.0f};
}

void Notification::paintEvent(PaintEvent& event) {
    Painter& painter = event.painter();
    const Theme& current_theme = theme();
    const Rect area = rect();
    painter.fillRoundedRect(area, current_theme.metrics.controlRadius,
                            current_theme.palette.surface);
    painter.drawRoundedRect(area, current_theme.metrics.controlRadius,
                            current_theme.palette.border);
    Color accent = current_theme.palette.accent;
    switch (severity_) {
        case NotificationSeverity::Success:
            accent = current_theme.palette.success;
            break;
        case NotificationSeverity::Warning:
            accent = current_theme.palette.warning;
            break;
        case NotificationSeverity::Error:
            accent = current_theme.palette.danger;
            break;
        case NotificationSeverity::Info:
        default:
            break;
    }
    painter.fillRoundedRect({area.x + 1.0f, area.y + 1.0f, kAccentWidth, area.height - 2.0f},
                            2.0f, accent);
    if (!title_.empty()) {
        painter.drawText({area.x + kPadding + kAccentWidth, area.y + 10.0f,
                          area.width - kPadding * 2.0f - kAccentWidth, 22.0f},
                         title_, current_theme.fonts.bodyStrong, current_theme.palette.text,
                         TextAlignment{TextHAlign::Left, TextVAlign::Middle}, false, true);
    }
    if (!message_.empty()) {
        painter.drawText({area.x + kPadding + kAccentWidth, area.y + 34.0f,
                          area.width - kPadding * 2.0f - kAccentWidth, 28.0f},
                         message_, current_theme.fonts.body, current_theme.palette.textSecondary,
                         TextAlignment{TextHAlign::Left, TextVAlign::Middle}, false, true);
    }
}

}  // namespace aurora
