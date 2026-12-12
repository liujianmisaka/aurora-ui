module;

#include <windows.h>

module aurora.ui;

import std;
import :win_state;

namespace aurora {

void Window::ensureLayout() {
    if (!impl_->content || impl_->layout_busy) {
        return;
    }
    if (!impl_->layout_requested) {
        return;
    }
    impl_->layout_busy = true;
    const Size client_size = impl_->client_dip;
    for (int iteration = 0; iteration < 8 && impl_->layout_requested; ++iteration) {
        impl_->layout_requested = false;
        impl_->content->setGeometry({0.0f, 0.0f, client_size.width, client_size.height});
        impl_->content->forEachPreorder([](Widget& widget) {
            if (widget.layout() != nullptr && widget.layout_dirty_) {
                widget.layoutEvent();
                widget.layout_dirty_ = false;
            }
        });
    }
    impl_->layout_busy = false;
}

void Window::requestLayout() {
    impl_->layout_requested = true;
    impl_->dirty_full = true;
    if (impl_->hwnd != nullptr) {
        ::InvalidateRect(impl_->hwnd, nullptr, FALSE);
    }
}

void Window::invalidateWidget(Rect content_rect) {
    if (impl_->hwnd == nullptr) {
        return;
    }
    if (impl_->dirty_full) {
        return;
    }
    impl_->dirty = impl_->dirty.united(content_rect);
    RECT pixel_dirty{
        static_cast<LONG>(std::floor(content_rect.x * impl_->scale)),
        static_cast<LONG>(std::floor(content_rect.y * impl_->scale)),
        static_cast<LONG>(std::ceil((content_rect.x + content_rect.width) * impl_->scale)),
        static_cast<LONG>(std::ceil((content_rect.y + content_rect.height) * impl_->scale))};
    ::InvalidateRect(impl_->hwnd, &pixel_dirty, FALSE);
}

}  // namespace aurora
