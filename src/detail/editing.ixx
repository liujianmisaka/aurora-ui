export module aurora.ui:editing;

import std;

export namespace aurora::detail {

[[nodiscard]] inline bool isHighSurrogate(wchar_t character) {
    return character >= 0xD800 && character <= 0xDBFF;
}

[[nodiscard]] inline bool isLowSurrogate(wchar_t character) {
    return character >= 0xDC00 && character <= 0xDFFF;
}

inline bool needsBidi(std::wstring_view text) {
    return std::ranges::any_of(text, [](wchar_t c) {
        return (c >= 0x0590 && c <= 0x08ff) || (c >= 0xfb1d && c <= 0xfdff) ||
               (c >= 0xfe70 && c <= 0xfefc) || (c >= 0x200f && c <= 0x2069);
    });
}
std::vector<int> clusterStops(std::wstring_view text);
int clusterStart(std::wstring_view text, int offset);
int previousGrapheme(std::wstring_view text, int offset);
int nextGrapheme(std::wstring_view text, int offset);
int utf8ClusterStart(std::string_view text, int offset);
std::size_t previousUtf8Offset(std::string_view text, std::size_t offset);
std::size_t nextUtf8Offset(std::string_view text, std::size_t offset);

// Limit the bypass to the current editor paint, including IME overlays.
struct EditableTextScope {
    static inline thread_local bool active = false;
    bool previous = std::exchange(active, true);
    ~EditableTextScope() { active = previous; }
};

}  // namespace aurora::detail
