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

module aurora;

import std;
import :internal;

namespace aurora {

std::optional<Color> Color::fromHex(std::string_view text) {
    if (!text.empty() && text.front() == '#') {
        text.remove_prefix(1);
    }
    for (const char ch : text) {
        if (!std::isxdigit(static_cast<unsigned char>(ch))) {
            return std::nullopt;
        }
    }
    auto hexValue = [](char ch) -> std::uint8_t {
        if (ch >= '0' && ch <= '9') {
            return static_cast<std::uint8_t>(ch - '0');
        }
        if (ch >= 'a' && ch <= 'f') {
            return static_cast<std::uint8_t>(ch - 'a' + 10);
        }
        return static_cast<std::uint8_t>(ch - 'A' + 10);
    };
    auto parse = [&](std::size_t offset) -> std::uint8_t {
        return static_cast<std::uint8_t>((hexValue(text[offset]) << 4U) | hexValue(text[offset + 1]));
    };
    switch (text.size()) {
        case 3:
            return Color{static_cast<std::uint8_t>(hexValue(text[0]) * 17),
                         static_cast<std::uint8_t>(hexValue(text[1]) * 17),
                         static_cast<std::uint8_t>(hexValue(text[2]) * 17), 255};
        case 6:
            return Color{parse(0), parse(2), parse(4), 255};
        case 8:
            return Color{parse(2), parse(4), parse(6), parse(0)};
        default:
            return std::nullopt;
    }
}

std::string Color::toHex(bool with_alpha) const {
    if (with_alpha) {
        return std::format("#{:02X}{:02X}{:02X}{:02X}", static_cast<unsigned int>(a), static_cast<unsigned int>(r),
                           static_cast<unsigned int>(g), static_cast<unsigned int>(b));
    }
    return std::format("#{:02X}{:02X}{:02X}", static_cast<unsigned int>(r), static_cast<unsigned int>(g),
                       static_cast<unsigned int>(b));
}

}  // namespace aurora
