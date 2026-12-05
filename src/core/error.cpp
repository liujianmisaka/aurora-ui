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

std::string_view errorCodeName(ErrorCode code) noexcept {
    switch (code) {
        case ErrorCode::Unknown:
            return "Unknown";
        case ErrorCode::Win32:
            return "Win32";
        case ErrorCode::InvalidArgument:
            return "InvalidArgument";
        case ErrorCode::NotFound:
            return "NotFound";
        case ErrorCode::InvalidFormat:
            return "InvalidFormat";
        case ErrorCode::Io:
            return "Io";
        case ErrorCode::Clipboard:
            return "Clipboard";
        case ErrorCode::NotImplemented:
            return "NotImplemented";
    }
    return "Unknown";
}

Error Error::make(ErrorCode error_code, std::string error_message) {
    return Error{error_code, std::move(error_message)};
}

Error Error::fromWin32(std::string_view context) {
    const DWORD code = GetLastError();
    return Error{ErrorCode::Win32, std::format("{} failed: {}", context, win32ErrorMessage(code))};
}

std::string Error::toString() const {
    return std::format("{}: {}", errorCodeName(code), message);
}

std::string win32ErrorMessage(unsigned long code) {
    wchar_t* buffer = nullptr;
    const DWORD length = FormatMessageW(
        FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, nullptr, code,
        MAKELANGID(LANG_NEUTRAL, SUBLANG_DEFAULT), reinterpret_cast<wchar_t*>(&buffer), 0, nullptr);
    if (length == 0 || buffer == nullptr) {
        return std::format("Win32 error {}", code);
    }
    std::wstring wide(buffer, length);
    LocalFree(buffer);
    while (!wide.empty() && (wide.back() == L'\r' || wide.back() == L'\n' || wide.back() == L' ')) {
        wide.pop_back();
    }
    return std::format("{} (0x{:08X})", wideToUtf8(wide), static_cast<unsigned int>(code));
}

}  // namespace aurora
