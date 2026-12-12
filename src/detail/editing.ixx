export module aurora.ui:editing;

import std;

export namespace aurora::detail {

[[nodiscard]] inline bool isHighSurrogate(wchar_t character) {
    return character >= 0xD800 && character <= 0xDBFF;
}

[[nodiscard]] inline bool isLowSurrogate(wchar_t character) {
    return character >= 0xDC00 && character <= 0xDFFF;
}

inline std::size_t previousUtf8Offset(const std::string& text, std::size_t offset) {
    if (offset == 0) {
        return 0;
    }
    --offset;
    while (offset > 0 && (static_cast<unsigned char>(text[offset]) & 0xC0U) == 0x80U) {
        --offset;
    }
    return offset;
}

inline std::size_t nextUtf8Offset(const std::string& text, std::size_t offset) {
    if (offset >= text.size()) {
        return text.size();
    }
    ++offset;
    while (offset < text.size() && (static_cast<unsigned char>(text[offset]) & 0xC0U) == 0x80U) {
        ++offset;
    }
    return offset;
}

// Limit the bypass to the current editor paint, including IME overlays.
struct EditableTextScope {
    static inline thread_local bool active = false;
    bool previous = std::exchange(active, true);
    ~EditableTextScope() { active = previous; }
};

}  // namespace aurora::detail
