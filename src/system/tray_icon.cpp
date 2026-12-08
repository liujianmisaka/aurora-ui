// Aurora UI: Shell notification-area icon.
module;

#include <windows.h>
#include <shellapi.h>

module aurora;

import std;
import :internal;

namespace aurora {

namespace {

constexpr UINT kTrayCallbackMessage = WM_APP + 0x51;
constexpr UINT kTrayIconId = 1;
constexpr wchar_t kTrayWindowClass[] = L"AuroraTrayWindow";

NOTIFYICONDATAW makeTrayData(HWND window) {
    NOTIFYICONDATAW data{};
    data.cbSize = sizeof(data);
    data.hWnd = window;
    data.uID = kTrayIconId;
    return data;
}

LRESULT CALLBACK trayWindowProc(HWND window, UINT message, WPARAM wparam, LPARAM lparam) {
    if (message == WM_NCCREATE) {
        auto* create = reinterpret_cast<CREATESTRUCTW*>(lparam);
        ::SetWindowLongPtrW(window, GWLP_USERDATA,
                            reinterpret_cast<LONG_PTR>(create->lpCreateParams));
        return TRUE;
    }
    if (message == kTrayCallbackMessage) {
        auto* icon = reinterpret_cast<TrayIcon*>(
            ::GetWindowLongPtrW(window, GWLP_USERDATA));
        if (icon != nullptr) {
            switch (LOWORD(lparam)) {
                case WM_LBUTTONUP:
                    icon->clicked.emit();
                    break;
                case WM_LBUTTONDBLCLK:
                    icon->doubleClicked.emit();
                    break;
                case WM_RBUTTONUP:
                    icon->rightClicked.emit();
                    break;
                default:
                    break;
            }
        }
        return 0;
    }
    return ::DefWindowProcW(window, message, wparam, lparam);
}

ATOM trayWindowClass() {
    static const ATOM atom = [] {
        WNDCLASSW window_class{};
        window_class.lpfnWndProc = trayWindowProc;
        window_class.hInstance = ::GetModuleHandleW(nullptr);
        window_class.lpszClassName = kTrayWindowClass;
        return ::RegisterClassW(&window_class);
    }();
    return atom;
}

}  // namespace

TrayIcon::TrayIcon() = default;

TrayIcon::~TrayIcon() {
    hide();
}

bool TrayIcon::show(std::string tooltip) {
    hide();
    if (trayWindowClass() == 0) {
        return false;
    }
    HWND window = ::CreateWindowExW(0, kTrayWindowClass, L"AuroraTray", 0, 0, 0, 0, 0,
                                    HWND_MESSAGE, nullptr, nullptr, this);
    if (window == nullptr) {
        return false;
    }
    NOTIFYICONDATAW data = makeTrayData(window);
    data.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
    data.uCallbackMessage = kTrayCallbackMessage;
    data.hIcon = ::LoadIconW(nullptr, IDI_APPLICATION);
    const std::wstring wide_tooltip = utf8ToWide(tooltip);
    wcsncpy_s(data.szTip, wide_tooltip.c_str(), _TRUNCATE);
    if (::Shell_NotifyIconW(NIM_ADD, &data) == FALSE) {
        ::DestroyWindow(window);
        return false;
    }
    window_ = window;
    visible_ = true;
    return true;
}

void TrayIcon::hide() {
    if (window_ != nullptr) {
        NOTIFYICONDATAW data = makeTrayData(static_cast<HWND>(window_));
        (void)::Shell_NotifyIconW(NIM_DELETE, &data);
        ::DestroyWindow(static_cast<HWND>(window_));
        window_ = nullptr;
    }
    visible_ = false;
}

bool TrayIcon::showNotification(std::string title, std::string message) {
    if (!visible_ || window_ == nullptr) {
        return false;
    }
    NOTIFYICONDATAW data = makeTrayData(static_cast<HWND>(window_));
    data.uFlags = NIF_INFO;
    data.dwInfoFlags = NIIF_INFO;
    const std::wstring wide_title = utf8ToWide(title);
    const std::wstring wide_message = utf8ToWide(message);
    wcsncpy_s(data.szInfoTitle, wide_title.c_str(), _TRUNCATE);
    wcsncpy_s(data.szInfo, wide_message.c_str(), _TRUNCATE);
    return ::Shell_NotifyIconW(NIM_MODIFY, &data) != FALSE;
}

}  // namespace aurora
