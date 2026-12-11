// Aurora UI: UBA-style character-level bidi ordering (weak/neutral/implicit
// rules; Unicode bracket-pair rule N0).
module aurora.core;

import std;

namespace aurora {

namespace {

enum class BidiType : std::uint8_t {
    L, R, AL, EN, AN, ES, CS, ET, ON, NSM,
    LRE, RLE, PDF, LRO, RLO, LRI, RLI, FSI, PDI
};

BidiType classify(std::uint32_t codepoint) {
    switch (codepoint) {
        case 0x202A:
            return BidiType::LRE;
        case 0x202B:
            return BidiType::RLE;
        case 0x202C:
            return BidiType::PDF;
        case 0x202D:
            return BidiType::LRO;
        case 0x202E:
            return BidiType::RLO;
        case 0x2066:
            return BidiType::LRI;
        case 0x2067:
            return BidiType::RLI;
        case 0x2068:
            return BidiType::FSI;
        case 0x2069:
            return BidiType::PDI;
        default:
            break;
    }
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

bool is_explicit_format(BidiType type) {
    return type == BidiType::LRE || type == BidiType::RLE || type == BidiType::PDF ||
           type == BidiType::LRO || type == BidiType::RLO || type == BidiType::LRI ||
           type == BidiType::RLI || type == BidiType::FSI || type == BidiType::PDI;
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
        bool removed = false;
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

    // X1-X8: explicit embedding/override and isolate levels. This is a
    // simplified UBA implementation: formatting characters are removed from the
    // visual run; isolate content uses a nested embedding level.
    {
        struct FormatState {
            int level = 0;
            BidiType override_type = BidiType::ON;
            bool isolate = false;
        };
        std::vector<FormatState> stack;
        int current_level = base_level;
        BidiType override_type = BidiType::ON;
        const auto push_format = [&](int level, BidiType override_value, bool isolate) {
            stack.push_back({current_level, override_type, isolate});
            current_level = std::clamp(level, 0, 125);
            override_type = override_value;
        };
        const auto next_odd = [](int level) { return level % 2 == 0 ? level + 1 : level + 2; };
        const auto next_even = [](int level) { return level % 2 == 0 ? level + 2 : level + 1; };
        for (std::size_t position = 0; position < characters.size(); ++position) {
            Character& character = characters[position];
            switch (character.type) {
                case BidiType::LRE:
                case BidiType::LRO:
                    push_format(next_even(current_level),
                                character.type == BidiType::LRO ? BidiType::L : BidiType::ON,
                                false);
                    character.removed = true;
                    break;
                case BidiType::RLE:
                case BidiType::RLO:
                    push_format(next_odd(current_level),
                                character.type == BidiType::RLO ? BidiType::R : BidiType::ON,
                                false);
                    character.removed = true;
                    break;
                case BidiType::LRI:
                    push_format(next_even(current_level), BidiType::ON, true);
                    character.removed = true;
                    break;
                case BidiType::RLI:
                    push_format(next_odd(current_level), BidiType::ON, true);
                    character.removed = true;
                    break;
                case BidiType::FSI: {
                    bool right_to_left = base_level % 2 == 1;
                    for (std::size_t scan = position + 1; scan < characters.size(); ++scan) {
                        if (characters[scan].type == BidiType::PDI) {
                            break;
                        }
                        if (characters[scan].type == BidiType::L) {
                            right_to_left = false;
                            break;
                        }
                        if (characters[scan].type == BidiType::R ||
                            characters[scan].type == BidiType::AL) {
                            right_to_left = true;
                            break;
                        }
                    }
                    push_format(right_to_left ? next_odd(current_level)
                                              : next_even(current_level),
                                BidiType::ON, true);
                    character.removed = true;
                    break;
                }
                case BidiType::PDF:
                    if (!stack.empty() && !stack.back().isolate) {
                        current_level = stack.back().level;
                        override_type = stack.back().override_type;
                        stack.pop_back();
                    }
                    character.removed = true;
                    break;
                case BidiType::PDI:
                    while (!stack.empty()) {
                        const bool was_isolate = stack.back().isolate;
                        current_level = stack.back().level;
                        override_type = stack.back().override_type;
                        stack.pop_back();
                        if (was_isolate) {
                            break;
                        }
                    }
                    character.removed = true;
                    break;
                default:
                    character.level = current_level;
                    if (override_type != BidiType::ON) {
                        character.type = override_type;
                    }
                    break;
            }
        }
        characters.erase(
            std::remove_if(characters.begin(), characters.end(),
                           [](const Character& character) { return character.removed; }),
            characters.end());
        if (characters.empty()) {
            return {};
        }
    }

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
    // N0: paired brackets take the direction of their content, falling back to
    // the embedding direction. Covers the common Unicode bracket pairs.
    {
        struct BracketStackEntry {
            std::size_t position = 0;
            std::uint32_t opening = 0;
        };
        std::vector<BracketStackEntry> stack;
        std::vector<std::pair<std::size_t, std::size_t>> pairs;
        const auto closing_for = [](std::uint32_t opening) -> std::uint32_t {
            switch (opening) {
                case 0x0028:
                    return 0x0029;  // ( )
                case 0x005B:
                    return 0x005D;  // [ ]
                case 0x007B:
                    return 0x007D;  // { }
                case 0x003C:
                    return 0x003E;  // < >
                case 0x00AB:
                    return 0x00BB;  // « »
                case 0x2039:
                    return 0x203A;  // ‹ ›
                case 0x2045:
                    return 0x2046;  // ⁅ ⁆
                case 0x207D:
                    return 0x207E;  // ⁽ ⁾
                case 0x208D:
                    return 0x208E;  // ₍ ₎
                case 0x2329:
                    return 0x232A;  // 〈 〉
                case 0x3008:
                    return 0x3009;  // 〈 〉
                case 0x300A:
                    return 0x300B;  // 《 》
                case 0x300C:
                    return 0x300D;  // 「 」
                case 0x300E:
                    return 0x300F;  // 『 』
                case 0x3010:
                    return 0x3011;  // 【 】
                case 0x3014:
                    return 0x3015;  // 〔 〕
                case 0x3016:
                    return 0x3017;  // 〖 〗
                case 0x3018:
                    return 0x3019;  // 〘 〙
                case 0x301A:
                    return 0x301B;  // 〚 〛
                case 0xFE59:
                    return 0xFE5A;  // ﹙ ﹚
                case 0xFE5B:
                    return 0xFE5C;  // ﹛ ﹜
                case 0xFE5D:
                    return 0xFE5E;  // ﹝ ﹞
                default:
                    return 0;
            }
        };
        const auto is_opening = [&](std::uint32_t codepoint) {
            return closing_for(codepoint) != 0;
        };
        const auto is_closing = [&](std::uint32_t codepoint) {
            switch (codepoint) {
                case 0x0029: case 0x005D: case 0x007D: case 0x003E:
                case 0x00BB: case 0x203A: case 0x2046: case 0x207E:
                case 0x208E: case 0x232A: case 0x3009: case 0x300B:
                case 0x300D: case 0x300F: case 0x3011: case 0x3015:
                case 0x3017: case 0x3019: case 0x301B: case 0xFE5A:
                case 0xFE5C: case 0xFE5E:
                    return true;
                default:
                    return false;
            }
        };
        for (std::size_t position = 0; position < characters.size(); ++position) {
            const std::uint32_t codepoint = characters[position].codepoint;
            if (is_opening(codepoint)) {
                stack.push_back({position, codepoint});
            } else if (is_closing(codepoint)) {
                // BD16: only the top of the bracket stack can pair. A closing
                // bracket that does not match the top is ignored rather than
                // searching lower stack entries.
                if (!stack.empty() && closing_for(stack.back().opening) == codepoint) {
                    pairs.emplace_back(stack.back().position, position);
                    stack.pop_back();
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
    // I1/I2: implicit levels, starting from each character's explicit level.
    for (Character& character : characters) {
        if (character.level % 2 == 0) {
            if (character.type == BidiType::R) {
                character.level += 1;
            } else if (character.type == BidiType::EN || character.type == BidiType::AN) {
                character.level += 2;
            }
        } else {
            if (character.type == BidiType::L || character.type == BidiType::EN ||
                character.type == BidiType::AN) {
                character.level += 1;
            }
        }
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

char32_t bidiMirrorCodepoint(char32_t codepoint) noexcept {
    switch (codepoint) {
        case U'\u0028':
            return U'\u0029';
        case U'\u0029':
            return U'\u0028';
        case U'\u005B':
            return U'\u005D';
        case U'\u005D':
            return U'\u005B';
        case U'\u007B':
            return U'\u007D';
        case U'\u007D':
            return U'\u007B';
        case U'\u003C':
            return U'\u003E';
        case U'\u003E':
            return U'\u003C';
        case U'\u00AB':
            return U'\u00BB';
        case U'\u00BB':
            return U'\u00AB';
        case U'\u2039':
            return U'\u203A';
        case U'\u203A':
            return U'\u2039';
        case U'\u2045':
            return U'\u2046';
        case U'\u2046':
            return U'\u2045';
        case U'\u207D':
            return U'\u207E';
        case U'\u207E':
            return U'\u207D';
        case U'\u208D':
            return U'\u208E';
        case U'\u208E':
            return U'\u208D';
        case U'\u3008':
            return U'\u3009';
        case U'\u3009':
            return U'\u3008';
        case U'\u300A':
            return U'\u300B';
        case U'\u300B':
            return U'\u300A';
        case U'\u300C':
            return U'\u300D';
        case U'\u300D':
            return U'\u300C';
        case U'\u300E':
            return U'\u300F';
        case U'\u300F':
            return U'\u300E';
        case U'\u3010':
            return U'\u3011';
        case U'\u3011':
            return U'\u3010';
        case U'\u3014':
            return U'\u3015';
        case U'\u3015':
            return U'\u3014';
        case U'\uFF08':
            return U'\uFF09';
        case U'\uFF09':
            return U'\uFF08';
        case U'\uFF3B':
            return U'\uFF3D';
        case U'\uFF3D':
            return U'\uFF3B';
        case U'\uFF5B':
            return U'\uFF5D';
        case U'\uFF5D':
            return U'\uFF5B';
        default:
            return codepoint;
    }
}

std::string bidiMirrorText(std::string_view utf8_text) {
    std::wstring wide = utf8ToWide(utf8_text);
    for (wchar_t& character : wide) {
        if (static_cast<std::uint32_t>(character) <= 0xFFFFU) {
            character = static_cast<wchar_t>(
                bidiMirrorCodepoint(static_cast<char32_t>(character)));
        }
    }
    return wideToUtf8(wide);
}

}  // namespace aurora

