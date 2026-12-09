// Aurora UI: UBA-style character-level bidi ordering (weak/neutral/implicit
// rules; ASCII bracket-pair rule N0 included).
module aurora.core;

import std;

namespace aurora {

namespace {

enum class BidiType : std::uint8_t { L, R, AL, EN, AN, ES, CS, ET, ON, NSM };

BidiType classify(std::uint32_t codepoint) {
    if ((codepoint >= 0x0300 && codepoint <= 0x036F) ||
        (codepoint >= 0x1AB0 && codepoint <= 0x1AFF) ||
        (codepoint >= 0x1DC0 && codepoint <= 0x1DFF) ||
        (codepoint >= 0x20D0 && codepoint <= 0x20FF) ||
        (codepoint >= 0xFE20 && codepoint <= 0xFE2F)) {
        return BidiType::NSM;
    }
    if (codepoint >= 0x0590 && codepoint <= 0x05FF) {
        return BidiType::R;
    }
    if ((codepoint >= 0x0600 && codepoint <= 0x06FF) ||
        (codepoint >= 0x0750 && codepoint <= 0x077F) ||
        (codepoint >= 0x08A0 && codepoint <= 0x08FF) ||
        (codepoint >= 0xFB50 && codepoint <= 0xFDFF) ||
        (codepoint >= 0xFE70 && codepoint <= 0xFEFF)) {
        return BidiType::AL;
    }
    if (codepoint >= 0x0030 && codepoint <= 0x0039) {
        return BidiType::EN;
    }
    if ((codepoint >= 0x0660 && codepoint <= 0x0669) ||
        (codepoint >= 0x06F0 && codepoint <= 0x06F9)) {
        return BidiType::AN;
    }
    if (codepoint == 0x002B || codepoint == 0x002D) {
        return BidiType::ES;
    }
    if (codepoint == 0x002C || codepoint == 0x002E || codepoint == 0x003A ||
        codepoint == 0x002F) {
        return BidiType::CS;
    }
    if (codepoint == 0x0023 || codepoint == 0x0024 || codepoint == 0x0025 ||
        codepoint == 0x00A2 || codepoint == 0x00A3 || codepoint == 0x00A5) {
        return BidiType::ET;
    }
    if ((codepoint >= 0x0041 && codepoint <= 0x005A) ||
        (codepoint >= 0x0061 && codepoint <= 0x007A) ||
        (codepoint >= 0x00C0 && codepoint <= 0x02FF) ||
        (codepoint >= 0x0370 && codepoint <= 0x058F) ||
        (codepoint >= 0x0900 && codepoint <= 0x1FFF) ||
        (codepoint >= 0x2C00 && codepoint <= 0xD7FF) ||
        (codepoint >= 0xF900 && codepoint <= 0xFAFF)) {
        return BidiType::L;
    }
    return BidiType::ON;
}

bool is_neutral(BidiType type) {
    return type == BidiType::ON || type == BidiType::NSM;
}

int level_for_type(BidiType type, int base_level) {
    if (base_level % 2 == 0) {
        if (type == BidiType::R) {
            return 1;
        }
        if (type == BidiType::EN || type == BidiType::AN) {
            return 2;
        }
        return 0;
    }
    if (type == BidiType::L || type == BidiType::EN || type == BidiType::AN) {
        return 2;
    }
    return 1;
}

}  // namespace

std::vector<int> bidiCharOrderUba(std::string_view utf8_text, TextDirection base_direction) {
    struct Character {
        int offset = 0;
        std::uint32_t codepoint = 0;
        BidiType type = BidiType::ON;
        int level = 0;
    };
    std::vector<Character> characters;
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
        characters.push_back(
            Character{static_cast<int>(index), codepoint, classify(codepoint), 0});
        index += length;
    }
    if (characters.empty()) {
        return {};
    }
    if (base_direction == TextDirection::Auto) {
        base_direction = TextDirection::LeftToRight;
        for (const Character& character : characters) {
            if (character.type == BidiType::R || character.type == BidiType::AL) {
                base_direction = TextDirection::RightToLeft;
                break;
            }
            if (character.type == BidiType::L) {
                break;
            }
        }
    }
    const int base_level = base_direction == TextDirection::RightToLeft ? 1 : 0;

    // W1: NSM takes the previous type.
    for (std::size_t position = 0; position < characters.size(); ++position) {
        if (characters[position].type == BidiType::NSM) {
            characters[position].type =
                position > 0 ? characters[position - 1].type : BidiType::ON;
        }
    }
    // W2: EN after AL becomes AN.
    for (std::size_t position = 0; position < characters.size(); ++position) {
        if (characters[position].type != BidiType::EN) {
            continue;
        }
        for (std::size_t scan = position; scan > 0; --scan) {
            const BidiType previous = characters[scan - 1].type;
            if (previous == BidiType::AL) {
                characters[position].type = BidiType::AN;
                break;
            }
            if (previous == BidiType::L || previous == BidiType::R) {
                break;
            }
        }
    }
    // W3: AL -> R.
    for (Character& character : characters) {
        if (character.type == BidiType::AL) {
            character.type = BidiType::R;
        }
    }
    // W4: separators between equal numbers.
    for (std::size_t position = 1; position + 1 < characters.size(); ++position) {
        const BidiType type = characters[position].type;
        const BidiType previous = characters[position - 1].type;
        const BidiType next = characters[position + 1].type;
        if (type == BidiType::ES && previous == BidiType::EN && next == BidiType::EN) {
            characters[position].type = BidiType::EN;
        } else if (type == BidiType::CS && previous == next &&
                   (previous == BidiType::EN || previous == BidiType::AN)) {
            characters[position].type = previous;
        }
    }
    // W5: ET adjacent to EN becomes EN.
    for (std::size_t position = 0; position < characters.size(); ++position) {
        if (characters[position].type != BidiType::ET) {
            continue;
        }
        const bool previous_en = position > 0 && characters[position - 1].type == BidiType::EN;
        const bool next_en =
            position + 1 < characters.size() && characters[position + 1].type == BidiType::EN;
        if (previous_en || next_en) {
            characters[position].type = BidiType::EN;
        }
    }
    // W6: remaining separators -> ON.
    for (Character& character : characters) {
        if (character.type == BidiType::ES || character.type == BidiType::CS ||
            character.type == BidiType::ET) {
            character.type = BidiType::ON;
        }
    }
    // N0: ASCII bracket pairs take the direction of their content, falling back
    // to the embedding direction. This is the paired-bracket part of UBA N0.
    {
        struct BracketStackEntry {
            std::size_t position = 0;
            char opening = 0;
        };
        std::vector<BracketStackEntry> stack;
        std::vector<std::pair<std::size_t, std::size_t>> pairs;
        const auto closing_for = [](char opening) -> char {
            switch (opening) {
                case '(':
                    return ')';
                case '[':
                    return ']';
                case '{':
                    return '}';
                case '<':
                    return '>';
                default:
                    return 0;
            }
        };
        const auto is_opening = [](std::uint32_t codepoint) {
            return codepoint == '(' || codepoint == '[' || codepoint == '{' ||
                   codepoint == '<';
        };
        const auto is_closing = [](std::uint32_t codepoint) {
            return codepoint == ')' || codepoint == ']' || codepoint == '}' ||
                   codepoint == '>';
        };
        for (std::size_t position = 0; position < characters.size(); ++position) {
            const std::uint32_t codepoint = characters[position].codepoint;
            if (is_opening(codepoint)) {
                stack.push_back({position, static_cast<char>(codepoint)});
            } else if (is_closing(codepoint)) {
                const char expected = static_cast<char>(codepoint);
                for (std::size_t scan = stack.size(); scan > 0; --scan) {
                    if (closing_for(stack[scan - 1].opening) == expected) {
                        pairs.emplace_back(stack[scan - 1].position, position);
                        stack.resize(scan - 1);
                        break;
                    }
                }
            }
        }
        for (const auto& [open, close] : pairs) {
            bool contains_rtl = false;
            bool contains_ltr = false;
            for (std::size_t position = open + 1; position < close; ++position) {
                const BidiType type = characters[position].type;
                if (type == BidiType::R || type == BidiType::EN || type == BidiType::AN) {
                    contains_rtl = true;
                } else if (type == BidiType::L) {
                    contains_ltr = true;
                }
            }
            BidiType resolved = base_level % 2 == 1 ? BidiType::R : BidiType::L;
            if (contains_rtl != contains_ltr) {
                resolved = contains_rtl ? BidiType::R : BidiType::L;
            }
            characters[open].type = resolved;
            characters[close].type = resolved;
        }
    }
    // N1/N2: resolve neutrals.
    for (std::size_t position = 0; position < characters.size(); ++position) {
        if (!is_neutral(characters[position].type)) {
            continue;
        }
        int previous = -1;
        for (int scan = static_cast<int>(position) - 1; scan >= 0; --scan) {
            const BidiType type = characters[static_cast<std::size_t>(scan)].type;
            if (type == BidiType::L || type == BidiType::R || type == BidiType::EN ||
                type == BidiType::AN) {
                previous = scan;
                break;
            }
        }
        int next = -1;
        for (std::size_t scan = position + 1; scan < characters.size(); ++scan) {
            const BidiType type = characters[scan].type;
            if (type == BidiType::L || type == BidiType::R || type == BidiType::EN ||
                type == BidiType::AN) {
                next = static_cast<int>(scan);
                break;
            }
        }
        if (previous >= 0 && next >= 0 &&
            characters[static_cast<std::size_t>(previous)].type ==
                characters[static_cast<std::size_t>(next)].type) {
            characters[position].type = characters[static_cast<std::size_t>(previous)].type;
        } else {
            characters[position].type = base_level % 2 == 1 ? BidiType::R : BidiType::L;
        }
    }
    // I1/I2: implicit levels.
    for (Character& character : characters) {
        character.level = level_for_type(character.type, base_level);
    }
    std::vector<int> order(characters.size());
    for (std::size_t position = 0; position < characters.size(); ++position) {
        order[position] = static_cast<int>(position);
    }
    int max_level = 0;
    for (const Character& character : characters) {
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
