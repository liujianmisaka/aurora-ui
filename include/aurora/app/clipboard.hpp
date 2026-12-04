#pragma once

#include <string>
#include <string_view>

#include "aurora/core/error.hpp"

namespace aurora {

[[nodiscard]] Result<std::string> clipboardText();
[[nodiscard]] Status setClipboardText(std::string_view utf8_text);

}  // namespace aurora
