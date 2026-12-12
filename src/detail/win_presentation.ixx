module;

#include <windows.h>
#include <objidl.h>
#include <gdiplus.h>

export module aurora.ui:win_presentation;

import std;
import aurora.core;
import :app;

export namespace aurora::detail {

// Per-window ownership. No swap-chain or drawing-device type crosses this seam.
class FramePresenter {
public:
    FramePresenter();
    ~FramePresenter();
    void select(PresentationBackend requested, int adapter);
    void reset() noexcept;
    void present(HWND hwnd, HDC dc, Gdiplus::Bitmap* bitmap, int width, int height,
                 Rect dirty, float scale);
    [[nodiscard]] PresentationInfo info() const noexcept { return info_; }

private:
    struct Device;
    std::unique_ptr<Device> device_;
    int adapter_ = -1;
    PresentationInfo info_;
};

}  // namespace aurora::detail
