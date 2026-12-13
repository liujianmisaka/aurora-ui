module;

#include <windows.h>
#include <objidl.h>
#include <gdiplus.h>

export module aurora.ui:win_state;

import std;
import aurora.core;
import :app;
import :widget;
import :paint;
import :win_presentation;

export namespace aurora {

struct Window::Impl {
    WindowOptions options;
    HWND hwnd = nullptr;
    bool background = false;
    bool shown = false;
    bool active = false;
    bool registered = false;
    bool modal = false;
    bool modal_running = false;
    std::shared_ptr<int> modal_owner;  // Expires with this native window, even if HWND is reused.
    bool force_close = false;
    float opacity = 1.0f;
    std::string title_key;
    Image overlay_image;
    float overlay_opacity = 1.0f;
    bool layout_requested = true;
    bool layout_busy = false;
    bool dirty_full = true;
    bool tracking_mouse_leave = false;
    // Last dark-title-bar value pushed to DWM; avoids redundant frame changes.
    std::optional<bool> applied_dark_title;
    DialogResult dialog_result = DialogResult::Rejected;
    int dpi = 96;
    float scale = 1.0f;
    Size client_dip{0.0f, 0.0f};
    std::unique_ptr<Widget> content;
    std::unique_ptr<Gdiplus::Bitmap> backbuffer;
    // Bound to backbuffer; must be destroyed before the bitmap.
    std::unique_ptr<Gdiplus::Graphics> backbuffer_graphics;
    int backbuffer_width = 0;
    int backbuffer_height = 0;
    Rect dirty{};
    Widget* hover_widget = nullptr;
    Widget* capture_widget = nullptr;
    Widget* focus_widget = nullptr;
    wchar_t pending_high_surrogate = 0;
    // UI Automation root provider, created lazily on WM_GETOBJECT.
    void* uia_provider = nullptr;
    std::vector<ScopedConnection> animation_connections;
    detail::FramePresenter presenter;
};

namespace detail {
[[nodiscard]] inline float scaleForDpi(int dpi) {
    return static_cast<float>(dpi) / 96.0f;
}

[[nodiscard]] inline RECT windowRectForClient(Size client_dip, DWORD style, DWORD ex_style, int dpi) {
    const auto scaled = [dpi](float dip) {
        return static_cast<LONG>(std::lround(dip * static_cast<float>(dpi) / 96.0f));
    };
    RECT rect{0, 0, scaled(client_dip.width), scaled(client_dip.height)};
    if (!::AdjustWindowRectExForDpi(&rect, style, FALSE, ex_style, static_cast<UINT>(dpi))) {
        ::AdjustWindowRectEx(&rect, style, FALSE, ex_style);
    }
    return rect;
}
}  // namespace detail

}  // namespace aurora
