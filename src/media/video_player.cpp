// Aurora UI: MCIWnd-backed video/audio player.
module;

#include <windows.h>
#include <vfw.h>

module aurora.media;

import std;
import aurora.core;
import aurora.ui;

namespace aurora {

VideoPlayer::VideoPlayer() : Widget("VideoPlayer") {}

VideoPlayer::~VideoPlayer() {
    close();
}

bool VideoPlayer::open(const std::filesystem::path& file) {
    close();
    if (window() == nullptr || file.empty()) {
        return false;
    }
    HWND parent = static_cast<HWND>(window()->nativeHandle());
    if (parent == nullptr) {
        return false;
    }
    HWND mci = MCIWndCreate(parent, ::GetModuleHandleW(nullptr),
                               WS_CHILD | WS_VISIBLE | MCIWNDF_NOPLAYBAR,
                               file.wstring().c_str());
    if (mci == nullptr) {
        return false;
    }
    window_ = mci;
    updateBounds();
    return true;
}

void VideoPlayer::close() {
    if (window_ != nullptr) {
        MCIWndDestroy(static_cast<HWND>(window_));
        window_ = nullptr;
    }
}

void VideoPlayer::play() {
    if (window_ != nullptr) {
        (void)MCIWndPlay(static_cast<HWND>(window_));
    }
}

void VideoPlayer::pause() {
    if (window_ != nullptr) {
        (void)MCIWndPause(static_cast<HWND>(window_));
    }
}

void VideoPlayer::stop() {
    if (window_ != nullptr) {
        (void)MCIWndStop(static_cast<HWND>(window_));
    }
}

Size VideoPlayer::sizeHint() const {
    return {320.0f, 240.0f};
}

void VideoPlayer::paintEvent(PaintEvent& event) {
    event.painter().fillRect(rect(), theme().palette.surface);
}

void VideoPlayer::resizeEvent(ResizeEvent& event) {
    updateBounds();
    Widget::resizeEvent(event);
}

void VideoPlayer::updateBounds() {
    if (window_ == nullptr || window() == nullptr) {
        return;
    }
    const Point origin = mapToWindow({0.0f, 0.0f});
    const float scale = window()->scale();
    ::SetWindowPos(static_cast<HWND>(window_), HWND_TOP,
                   static_cast<int>(origin.x * scale), static_cast<int>(origin.y * scale),
                   static_cast<int>(rect().width * scale),
                   static_cast<int>(rect().height * scale), SWP_NOACTIVATE);
}

}  // namespace aurora

