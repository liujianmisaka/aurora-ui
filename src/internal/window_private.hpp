// Generated internal header (includes stripped).
#pragma once

#include "native.hpp"

namespace aurora {

class Window;

namespace detail {

// Window class name shared by Application (registration) and Window (creation).
inline constexpr wchar_t kTopLevelWindowClass[] = L"AuroraUI.TopLevelWindow";

// Native trampoline. Kept outside the public Window class so that <windows.h>
// stays out of public headers while the WndProc can still reach Window internals.
struct WindowPrivate {
    static LRESULT CALLBACK wndProc(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam);
};

}  // namespace detail
}  // namespace aurora
