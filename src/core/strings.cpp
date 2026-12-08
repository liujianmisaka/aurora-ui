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

std::vector<int> bidiRunOrder(std::span<const std::string_view> runs,
                              TextDirection base_direction) {
    const int count = static_cast<int>(runs.size());
    std::vector<int> order(static_cast<std::size_t>(std::max(0, count)));
    for (int index = 0; index < count; ++index) {
        order[static_cast<std::size_t>(index)] = index;
    }
    if (count <= 1) {
        return order;
    }
    std::vector<TextDirection> directions(static_cast<std::size_t>(count));
    for (int index = 0; index < count; ++index) {
        directions[static_cast<std::size_t>(index)] =
            detectTextDirection(runs[static_cast<std::size_t>(index)]);
    }
    if (base_direction == TextDirection::Auto) {
        base_direction = TextDirection::LeftToRight;
        for (TextDirection direction : directions) {
            if (direction != TextDirection::Auto) {
                base_direction = direction;
                break;
            }
        }
    }
    const int base_level = base_direction == TextDirection::RightToLeft ? 1 : 0;
    std::vector<int> levels(static_cast<std::size_t>(count), base_level);
    for (int index = 0; index < count; ++index) {
        if (directions[static_cast<std::size_t>(index)] == TextDirection::LeftToRight) {
            levels[static_cast<std::size_t>(index)] = base_level % 2 == 1 ? 2 : 0;
        } else if (directions[static_cast<std::size_t>(index)] ==
                   TextDirection::RightToLeft) {
            levels[static_cast<std::size_t>(index)] = 1;
        }
    }
    // N1/N2 approximation: neutrals take a shared neighboring level, otherwise
    // fall back to the paragraph embedding level.
    for (int index = 0; index < count; ++index) {
        if (directions[static_cast<std::size_t>(index)] != TextDirection::Auto) {
            continue;
        }
        int previous = -1;
        for (int scan = index - 1; scan >= 0; --scan) {
            if (directions[static_cast<std::size_t>(scan)] != TextDirection::Auto) {
                previous = scan;
                break;
            }
        }
        int next = -1;
        for (int scan = index + 1; scan < count; ++scan) {
            if (directions[static_cast<std::size_t>(scan)] != TextDirection::Auto) {
                next = scan;
                break;
            }
        }
        if (previous >= 0 && next >= 0 &&
            levels[static_cast<std::size_t>(previous)] == levels[static_cast<std::size_t>(next)]) {
            levels[static_cast<std::size_t>(index)] =
                levels[static_cast<std::size_t>(previous)];
        }
    }
    int max_level = 0;
    for (int level : levels) {
        max_level = std::max(max_level, level);
    }
    for (int level = max_level; level >= 1; --level) {
        int index = 0;
        while (index < count) {
            if (levels[static_cast<std::size_t>(index)] < level) {
                ++index;
                continue;
            }
            int end = index + 1;
            while (end < count && levels[static_cast<std::size_t>(end)] >= level) {
                ++end;
            }
            std::reverse(order.begin() + index, order.begin() + end);
            index = end;
        }
    }
    return order;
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

std::vector<int> bidiCharOrder(std::string_view utf8_text, TextDirection base_direction) {
    struct BidiChar {
        int offset = 0;
        std::uint32_t codepoint = 0;
        int level = 0;
        bool neutral = true;
    };
    std::vector<BidiChar> characters;
    std::size_t index = 0;
    while (index < utf8_text.size()) {
        const auto byte = static_cast<unsigned char>(utf8_text[index]);
        std::uint32_t codepoint = byte;
        std::size_t length = 1;
        if ((byte & 0xE0U) == 0xC0U && index + 1 < utf8_text.size()) {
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
        characters.push_back(BidiChar{static_cast<int>(index), codepoint, 0, true});
        index += length;
    }
    if (characters.empty()) {
        return {};
    }
    if (base_direction == TextDirection::Auto) {
        base_direction = TextDirection::LeftToRight;
        for (const BidiChar& character : characters) {
            if ((character.codepoint >= 0x0590 && character.codepoint <= 0x08FF) ||
                (character.codepoint >= 0xFB1D && character.codepoint <= 0xFDFF) ||
                (character.codepoint >= 0xFE70 && character.codepoint <= 0xFEFF)) {
                base_direction = TextDirection::RightToLeft;
                break;
            }
            if ((character.codepoint >= 0x0041 && character.codepoint <= 0x005A) ||
                (character.codepoint >= 0x0061 && character.codepoint <= 0x007A) ||
                (character.codepoint >= 0x4E00 && character.codepoint <= 0x9FFF)) {
                break;
            }
        }
    }
    const int base_level = base_direction == TextDirection::RightToLeft ? 1 : 0;
    for (BidiChar& character : characters) {
        character.level = base_level;
        if ((character.codepoint >= 0x0590 && character.codepoint <= 0x08FF) ||
            (character.codepoint >= 0xFB1D && character.codepoint <= 0xFDFF) ||
            (character.codepoint >= 0xFE70 && character.codepoint <= 0xFEFF)) {
            character.level = 1;
            character.neutral = false;
        } else if ((character.codepoint >= 0x0041 && character.codepoint <= 0x005A) ||
                   (character.codepoint >= 0x0061 && character.codepoint <= 0x007A) ||
                   (character.codepoint >= 0x4E00 && character.codepoint <= 0x9FFF)) {
            character.level = base_level % 2 == 1 ? 2 : 0;
            character.neutral = false;
        } else if ((character.codepoint >= 0x30 && character.codepoint <= 0x39) ||
                   (character.codepoint >= 0x0660 && character.codepoint <= 0x0669)) {
            character.level = 2;
            character.neutral = false;
        }
    }
    for (std::size_t position = 0; position < characters.size(); ++position) {
        if (!characters[position].neutral) {
            continue;
        }
        int previous = -1;
        for (int scan = static_cast<int>(position) - 1; scan >= 0; --scan) {
            if (!characters[static_cast<std::size_t>(scan)].neutral) {
                previous = scan;
                break;
            }
        }
        int next = -1;
        for (std::size_t scan = position + 1; scan < characters.size(); ++scan) {
            if (!characters[scan].neutral) {
                next = static_cast<int>(scan);
                break;
            }
        }
        if (previous >= 0 && next >= 0 &&
            characters[static_cast<std::size_t>(previous)].level ==
                characters[static_cast<std::size_t>(next)].level) {
            characters[position].level = characters[static_cast<std::size_t>(previous)].level;
        }
    }
    std::vector<int> order(characters.size());
    for (std::size_t position = 0; position < characters.size(); ++position) {
        order[position] = static_cast<int>(position);
    }
    int max_level = 0;
    for (const BidiChar& character : characters) {
        max_level = std::max(max_level, character.level);
    }
    for (int level = max_level; level >= 1; --level) {
        std::size_t position = 0;
        while (position < characters.size()) {
            if (characters[position].level < level) {
                ++position;
                continue;
            }
            std::size_t end = position + 1;
            while (end < characters.size() && characters[end].level >= level) {
                ++end;
            }
            std::reverse(order.begin() + static_cast<std::ptrdiff_t>(position),
                         order.begin() + static_cast<std::ptrdiff_t>(end));
            position = end;
        }
    }
    std::vector<int> offsets;
    offsets.reserve(order.size());
    for (int position : order) {
        offsets.push_back(characters[static_cast<std::size_t>(position)].offset);
    }
    return offsets;
}

}  // namespace aurora
