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

std::wstring utf8ToWide(std::string_view text) {
    if (text.empty()) {
        return {};
    }
    const int length = MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0);
    if (length <= 0) {
        return {};
    }
    std::wstring wide(static_cast<std::size_t>(length), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), wide.data(), length);
    return wide;
}

std::string wideToUtf8(std::wstring_view text) {
    if (text.empty()) {
        return {};
    }
    const int length =
        WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0, nullptr, nullptr);
    if (length <= 0) {
        return {};
    }
    std::string utf8(static_cast<std::size_t>(length), '\0');
    WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), utf8.data(), length, nullptr, nullptr);
    return utf8;
}

TextDirection detectTextDirection(std::string_view utf8_text) {
    std::size_t index = 0;
    while (index < utf8_text.size()) {
        const auto byte = static_cast<unsigned char>(utf8_text[index]);
        std::uint32_t codepoint = 0;
        std::size_t length = 1;
        if ((byte & 0x80U) == 0) {
            codepoint = byte;
        } else if ((byte & 0xE0U) == 0xC0U && index + 1 < utf8_text.size()) {
            codepoint = ((byte & 0x1FU) << 6U) |
                        (static_cast<unsigned char>(utf8_text[index + 1]) & 0x3FU);
            length = 2;
        } else if ((byte & 0xF0U) == 0xE0U && index + 2 < utf8_text.size()) {
            codepoint = ((byte & 0x0FU) << 12U) |
                        ((static_cast<unsigned char>(utf8_text[index + 1]) & 0x3FU) << 6U) |
                        (static_cast<unsigned char>(utf8_text[index + 2]) & 0x3FU);
            length = 3;
        } else if ((byte & 0xF8U) == 0xF0U && index + 3 < utf8_text.size()) {
            codepoint = ((byte & 0x07U) << 18U) |
                        ((static_cast<unsigned char>(utf8_text[index + 1]) & 0x3FU) << 12U) |
                        ((static_cast<unsigned char>(utf8_text[index + 2]) & 0x3FU) << 6U) |
                        (static_cast<unsigned char>(utf8_text[index + 3]) & 0x3FU);
            length = 4;
        }
        if ((codepoint >= 0x0590 && codepoint <= 0x08FF) ||
            (codepoint >= 0xFB1D && codepoint <= 0xFDFF) ||
            (codepoint >= 0xFE70 && codepoint <= 0xFEFF)) {
            return TextDirection::RightToLeft;
        }
        if ((codepoint >= 0x0041 && codepoint <= 0x005A) ||
            (codepoint >= 0x0061 && codepoint <= 0x007A) ||
            (codepoint >= 0x4E00 && codepoint <= 0x9FFF)) {
            return TextDirection::LeftToRight;
        }
        index += length;
    }
    return TextDirection::Auto;
}

std::string asciiLower(std::string_view text) {    std::string result(text);
    for (char& ch : result) {
        if (ch >= 'A' && ch <= 'Z') {
            ch = static_cast<char>(ch - 'A' + 'a');
        }
    }
    return result;
}

bool startsWith(std::string_view text, std::string_view prefix) {
    return text.size() >= prefix.size() && text.substr(0, prefix.size()) == prefix;
}

}  // namespace aurora
