// Aurora module implementation unit: defines exported entities of module aurora.
module;

#include <windows.h>
#include <objidl.h>
#include <gdiplus.h>
#include <dwmapi.h>
#include <windowsx.h>
#include <shellapi.h>
#include <uxtheme.h>
#include <imm.h>
#include <objbase.h>

module aurora.ui;

import std;
import :internal;

namespace aurora {

namespace {

Typography makeTypography() {
    return Typography{
        .body = Font("Segoe UI", 14.0f, FontWeight::Normal),
        .bodyStrong = Font("Segoe UI", 14.0f, FontWeight::SemiBold),
        .smallText = Font("Segoe UI", 12.0f, FontWeight::Normal),
        .title = Font("Segoe UI", 18.0f, FontWeight::SemiBold),
        .heading = Font("Segoe UI", 24.0f, FontWeight::Bold),
        .mono = Font("Cascadia Mono", 13.0f, FontWeight::Normal),
    };
}

}  // namespace

Theme Theme::light() {
    Theme theme;
    theme.name = "light";
    theme.dark_mode = false;
    theme.palette = Palette{
        .window = Color::fromHex("#F4F5F7").value_or(Color{}),
        .surface = Color::fromHex("#FFFFFF").value_or(Color{}),
        .surfaceAlt = Color::fromHex("#F0F2F5").value_or(Color{}),
        .surfaceHover = Color::fromHex("#E9EDF2").value_or(Color{}),
        .border = Color::fromHex("#E1E5EA").value_or(Color{}),
        .borderStrong = Color::fromHex("#C9D1DB").value_or(Color{}),
        .text = Color::fromHex("#18202A").value_or(Color{}),
        .textSecondary = Color::fromHex("#5B6673").value_or(Color{}),
        .textDisabled = Color::fromHex("#A5AFBA").value_or(Color{}),
        .accent = Color::fromHex("#2F6BFF").value_or(Color{}),
        .accentHover = Color::fromHex("#1F5AF0").value_or(Color{}),
        .accentPressed = Color::fromHex("#1849C4").value_or(Color{}),
        .onAccent = Color::fromHex("#FFFFFF").value_or(Color{}),
        .danger = Color::fromHex("#E5484D").value_or(Color{}),
        .dangerHover = Color::fromHex("#D33A3F").value_or(Color{}),
        .success = Color::fromHex("#2FA36B").value_or(Color{}),
        .warning = Color::fromHex("#D98A0B").value_or(Color{}),
        .hoverOverlay = Color::fromHex("#0F000000").value_or(Color{}),
        .pressedOverlay = Color::fromHex("#1F000000").value_or(Color{}),
        .selection = Color::fromHex("#402F6BFF").value_or(Color{}),
        .focusRing = Color::fromHex("#662F6BFF").value_or(Color{}),
        .scrollbarThumb = Color::fromHex("#26000000").value_or(Color{}),
        .scrollbarThumbHover = Color::fromHex("#40000000").value_or(Color{}),
        .separator = Color::fromHex("#E8EBEF").value_or(Color{}),
    };
    theme.fonts = makeTypography();
    return theme;
}


namespace {

[[nodiscard]] Color systemColor(int index) {
    const COLORREF value = ::GetSysColor(index);
    return Color{static_cast<std::uint8_t>(GetRValue(value)), static_cast<std::uint8_t>(GetGValue(value)),
                 static_cast<std::uint8_t>(GetBValue(value)), 255};
}

}  // namespace

Theme Theme::highContrast() {
    Theme theme;
    theme.name = "high-contrast";
    const Color window = systemColor(COLOR_WINDOW);
    theme.dark_mode = window.r + window.g + window.b < 3 * 128;
    theme.palette = Palette{
        .window = systemColor(COLOR_WINDOW),
        .surface = systemColor(COLOR_WINDOW),
        .surfaceAlt = systemColor(COLOR_BTNFACE),
        .surfaceHover = systemColor(COLOR_HIGHLIGHT),
        .border = systemColor(COLOR_WINDOWTEXT),
        .borderStrong = systemColor(COLOR_WINDOWTEXT),
        .text = systemColor(COLOR_WINDOWTEXT),
        .textSecondary = systemColor(COLOR_WINDOWTEXT),
        .textDisabled = systemColor(COLOR_GRAYTEXT),
        .accent = systemColor(COLOR_HIGHLIGHT),
        .accentHover = systemColor(COLOR_HIGHLIGHT),
        .accentPressed = systemColor(COLOR_HIGHLIGHT),
        .onAccent = systemColor(COLOR_HIGHLIGHTTEXT),
        .danger = systemColor(COLOR_WINDOWTEXT),
        .dangerHover = systemColor(COLOR_HIGHLIGHT),
        .success = systemColor(COLOR_WINDOWTEXT),
        .warning = systemColor(COLOR_WINDOWTEXT),
        .hoverOverlay = Color{0, 0, 0, 0},
        .pressedOverlay = Color{0, 0, 0, 0},
        .selection = systemColor(COLOR_HIGHLIGHT),
        .focusRing = systemColor(COLOR_WINDOWTEXT),
        .scrollbarThumb = systemColor(COLOR_WINDOWTEXT),
        .scrollbarThumbHover = systemColor(COLOR_HIGHLIGHT),
        .separator = systemColor(COLOR_WINDOWTEXT),
    };
    theme.fonts = makeTypography();
    return theme;
}Theme Theme::dark() {
    Theme theme;
    theme.name = "dark";
    theme.dark_mode = true;
    theme.palette = Palette{
        .window = Color::fromHex("#111318").value_or(Color{}),
        .surface = Color::fromHex("#181B21").value_or(Color{}),
        .surfaceAlt = Color::fromHex("#20242B").value_or(Color{}),
        .surfaceHover = Color::fromHex("#262B33").value_or(Color{}),
        .border = Color::fromHex("#2B313A").value_or(Color{}),
        .borderStrong = Color::fromHex("#3C444F").value_or(Color{}),
        .text = Color::fromHex("#E9ECF1").value_or(Color{}),
        .textSecondary = Color::fromHex("#9BA5B4").value_or(Color{}),
        .textDisabled = Color::fromHex("#5B6572").value_or(Color{}),
        .accent = Color::fromHex("#5B8CFF").value_or(Color{}),
        .accentHover = Color::fromHex("#7AA3FF").value_or(Color{}),
        .accentPressed = Color::fromHex("#4577E8").value_or(Color{}),
        .onAccent = Color::fromHex("#FFFFFF").value_or(Color{}),
        .danger = Color::fromHex("#FF6B70").value_or(Color{}),
        .dangerHover = Color::fromHex("#FF8589").value_or(Color{}),
        .success = Color::fromHex("#4ED18B").value_or(Color{}),
        .warning = Color::fromHex("#F0B232").value_or(Color{}),
        .hoverOverlay = Color::fromHex("#0FFFFFFF").value_or(Color{}),
        .pressedOverlay = Color::fromHex("#1FFFFFFF").value_or(Color{}),
        .selection = Color::fromHex("#405B8CFF").value_or(Color{}),
        .focusRing = Color::fromHex("#665B8CFF").value_or(Color{}),
        .scrollbarThumb = Color::fromHex("#26FFFFFF").value_or(Color{}),
        .scrollbarThumbHover = Color::fromHex("#40FFFFFF").value_or(Color{}),
        .separator = Color::fromHex("#262B33").value_or(Color{}),
    };
    theme.fonts = makeTypography();
    return theme;
}

double contrastRatio(Color foreground, Color background) {
    const auto channel = [](std::uint8_t value) {
        const double normalized = static_cast<double>(value) / 255.0;
        return normalized <= 0.03928 ? normalized / 12.92
                                     : std::pow((normalized + 0.055) / 1.055, 2.4);
    };
    const auto luminance = [&](Color color) {
        return 0.2126 * channel(color.r) + 0.7152 * channel(color.g) +
               0.0722 * channel(color.b);
    };
    const double first = luminance(foreground);
    const double second = luminance(background);
    const double lighter = std::max(first, second);
    const double darker = std::min(first, second);
    return (lighter + 0.05) / (darker + 0.05);
}

const Theme& defaultTheme() {
    // Intentionally leaked: static destruction would run after GdiplusShutdown.
    static const Theme* theme = new Theme(Theme::light());
    return *theme;
}

Color Theme::color(ColorRole role) const noexcept {
    switch (role) {
        case ColorRole::Window:
            return palette.window;
        case ColorRole::Surface:
            return palette.surface;
        case ColorRole::SurfaceAlt:
            return palette.surfaceAlt;
        case ColorRole::SurfaceHover:
            return palette.surfaceHover;
        case ColorRole::Border:
            return palette.border;
        case ColorRole::BorderStrong:
            return palette.borderStrong;
        case ColorRole::Text:
            return palette.text;
        case ColorRole::TextSecondary:
            return palette.textSecondary;
        case ColorRole::TextDisabled:
            return palette.textDisabled;
        case ColorRole::Accent:
            return palette.accent;
        case ColorRole::AccentHover:
            return palette.accentHover;
        case ColorRole::AccentPressed:
            return palette.accentPressed;
        case ColorRole::OnAccent:
            return palette.onAccent;
        case ColorRole::Danger:
            return palette.danger;
        case ColorRole::DangerHover:
            return palette.dangerHover;
        case ColorRole::Success:
            return palette.success;
        case ColorRole::Warning:
            return palette.warning;
        case ColorRole::HoverOverlay:
            return palette.hoverOverlay;
        case ColorRole::PressedOverlay:
            return palette.pressedOverlay;
        case ColorRole::Selection:
            return palette.selection;
        case ColorRole::FocusRing:
            return palette.focusRing;
        case ColorRole::ScrollbarThumb:
            return palette.scrollbarThumb;
        case ColorRole::ScrollbarThumbHover:
            return palette.scrollbarThumbHover;
        case ColorRole::Separator:
            return palette.separator;
    }
    return palette.text;
}

}  // namespace aurora

