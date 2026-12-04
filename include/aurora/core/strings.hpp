#pragma once

#include <string>
#include <string_view>

namespace aurora {

// UTF-8 is the public string encoding everywhere. Invalid byte sequences are
// replaced with U+FFFD rather than throwing (UI code must never fail on text).
[[nodiscard]] std::wstring utf8ToWide(std::string_view text);
[[nodiscard]] std::string wideToUtf8(std::wstring_view text);

[[nodiscard]] std::string asciiLower(std::string_view text);
[[nodiscard]] bool startsWith(std::string_view text, std::string_view prefix);

}  // namespace aurora
