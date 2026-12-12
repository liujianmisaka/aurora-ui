export module aurora.core:strings;

import std;
import :types;
import :error;

export {
namespace aurora {

// UTF-8 is the public string encoding everywhere. Invalid byte sequences are
// replaced with U+FFFD rather than throwing (UI code must never fail on text).
[[nodiscard]] std::wstring utf8ToWide(std::string_view text);
[[nodiscard]] std::string wideToUtf8(std::wstring_view text);
// Optional UI-thread dispatcher installed by Application. Background workers
// can use postToUiThread(); it returns false when no dispatcher is installed
// (for example in a headless test process), in which case the caller may run
// the task directly.
using UiTask = std::function<void()>;
void setUiTaskDispatcher(std::function<void(UiTask)> dispatcher);
[[nodiscard]] bool postToUiThread(UiTask task);
// Scans the first strong character and returns RTL for Hebrew/Arabic blocks,
// LTR for Latin/CJK, and Auto when the string has no strong direction.
[[nodiscard]] TextDirection detectTextDirection(std::string_view utf8_text);
// Simplified UBA run-level reordering: returns logical run indices in visual
// left-to-right order. Runs are classified by their first strong character.
[[nodiscard]] std::vector<int> bidiRunOrder(std::span<const std::string_view> runs,
                                           TextDirection base_direction = TextDirection::Auto);
// Simplified character-level UBA reorder: returns UTF-8 byte offsets in visual
// left-to-right order (strong/neutral levels + L2 reversal).
[[nodiscard]] std::vector<int> bidiCharOrder(std::string_view utf8_text,
                                             TextDirection base_direction = TextDirection::Auto);
// UBA-style character order with weak/neutral/implicit and ASCII bracket-pair
// rules. Returns UTF-8 byte offsets in visual order.
[[nodiscard]] std::vector<int> bidiCharOrderUba(std::string_view utf8_text,
                                                TextDirection base_direction = TextDirection::Auto);
// Mirrors a bracket/punctuation codepoint for RTL visual order. Returns the
// unchanged codepoint when no mirrored counterpart exists.
[[nodiscard]] char32_t bidiMirrorCodepoint(char32_t codepoint) noexcept;
// Applies bracket mirroring to every codepoint of a UTF-8 string.
[[nodiscard]] std::string bidiMirrorText(std::string_view utf8_text);

[[nodiscard]] std::string asciiLower(std::string_view text);
[[nodiscard]] bool startsWith(std::string_view text, std::string_view prefix);

}  // namespace aurora
}  // export
