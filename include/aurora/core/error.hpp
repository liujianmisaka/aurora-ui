#pragma once

#include <cstdint>
#include <expected>
#include <string>
#include <string_view>

namespace aurora {

enum class ErrorCode : std::uint8_t {
    Unknown,
    Win32,
    InvalidArgument,
    NotFound,
    InvalidFormat,
    Io,
    Clipboard,
    NotImplemented,
};

[[nodiscard]] std::string_view errorCodeName(ErrorCode code) noexcept;

// Recoverable failure descriptor. Fatal initialization failures throw
// std::runtime_error instead (see Application).
struct Error {
    ErrorCode code = ErrorCode::Unknown;
    std::string message;

    [[nodiscard]] static Error make(ErrorCode code, std::string message);
    [[nodiscard]] static Error fromWin32(std::string_view context);
    [[nodiscard]] std::string toString() const;
};

template <typename T>
using Result = std::expected<T, Error>;

using Status = std::expected<void, Error>;

[[nodiscard]] std::string win32ErrorMessage(unsigned long code);

}  // namespace aurora
