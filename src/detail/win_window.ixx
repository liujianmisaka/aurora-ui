module;
#include <windows.h>

export module aurora.ui:win_window;

import std;
import aurora.core;
import :events;
import :widget;
import :advanced_controls;

export namespace aurora::detail {

// Converts a Win32 virtual-key code to the public Key enum (values are
// intentionally identical; unknown codes map to Key::Unknown).
[[nodiscard]] Key keyFromVirtualKey(WPARAM virtual_key);

// Window class name shared by Application (registration) and Window (creation).
inline constexpr wchar_t kTopLevelWindowClass[] = L"AuroraUI.TopLevelWindow";

// Native trampoline and access to implementation details shared by UIA providers.
struct WindowPrivate {
    static Rect propertyRowRect(PropertyGrid& grid, int row) {
        return grid.rowRect(row);
    }
    static std::weak_ptr<int> uiaAttachment(Widget* widget) {
        if (!widget->uia_attachment_) {
            widget->uia_attachment_ = std::make_shared<int>(0);
        }
        return widget->uia_attachment_;
    }
    static LRESULT CALLBACK wndProc(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam);
};

}  // namespace aurora::detail
