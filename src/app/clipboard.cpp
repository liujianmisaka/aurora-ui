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

module aurora.ui;

import std;
import :internal;

namespace aurora {

Result<std::string> clipboardText() {
    if (!OpenClipboard(nullptr)) {
        return std::unexpected(Error::fromWin32("OpenClipboard"));
    }
    std::string result;
    if (HANDLE handle = GetClipboardData(CF_UNICODETEXT); handle != nullptr) {
        const auto* text = static_cast<const wchar_t*>(GlobalLock(handle));
        if (text != nullptr) {
            result = wideToUtf8(text);
            GlobalUnlock(handle);
        }
    }
    CloseClipboard();
    return result;
}

Status setClipboardText(std::string_view utf8_text) {
    const std::wstring wide = utf8ToWide(utf8_text);
    if (!OpenClipboard(nullptr)) {
        return std::unexpected(Error::fromWin32("OpenClipboard"));
    }
    if (!EmptyClipboard()) {
        const Error error = Error::fromWin32("EmptyClipboard");
        CloseClipboard();
        return std::unexpected(error);
    }
    const SIZE_T bytes = (wide.size() + 1) * sizeof(wchar_t);
    HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE, bytes);
    if (memory == nullptr) {
        const Error error = Error::fromWin32("GlobalAlloc");
        CloseClipboard();
        return std::unexpected(error);
    }
    void* destination = GlobalLock(memory);
    if (destination == nullptr) {
        GlobalFree(memory);
        const Error error = Error::fromWin32("GlobalLock");
        CloseClipboard();
        return std::unexpected(error);
    }
    std::memcpy(destination, wide.c_str(), bytes);
    GlobalUnlock(memory);
    if (SetClipboardData(CF_UNICODETEXT, memory) == nullptr) {
        GlobalFree(memory);
        const Error error = Error::fromWin32("SetClipboardData");
        CloseClipboard();
        return std::unexpected(error);
    }
    CloseClipboard();
    return {};
}

}  // namespace aurora
