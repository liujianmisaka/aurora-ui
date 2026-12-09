// Aurora UI: MCI audio player.
module;

#include <windows.h>
#include <mmsystem.h>

module aurora.media;

import std;
import aurora.core;
import aurora.ui;

namespace aurora {

namespace {

std::atomic<std::uint32_t> next_alias{1};

}  // namespace

AudioPlayer::AudioPlayer() = default;

AudioPlayer::~AudioPlayer() {
    close();
}

bool AudioPlayer::command(std::wstring_view command_text) {
    const std::wstring text(command_text);
    const MCIERROR result =
        ::mciSendStringW(text.c_str(), nullptr, 0, nullptr);
    if (result == 0) {
        last_error_.clear();
        return true;
    }
    wchar_t message[256]{};
    if (::mciGetErrorStringW(result, message, 256) != FALSE) {
        last_error_ = wideToUtf8(message);
    } else {
        last_error_ = "MCI error";
    }
    return false;
}

bool AudioPlayer::open(const std::filesystem::path& file) {
    close();
    const std::wstring path = file.wstring();
    if (path.empty()) {
        last_error_ = "empty media path";
        return false;
    }
    alias_ = L"aurora_audio_" + std::to_wstring(next_alias.fetch_add(1));
    const std::wstring command_text =
        L"open \"" + path + L"\" alias " + alias_;
    if (!command(command_text)) {
        alias_.clear();
        return false;
    }
    open_ = true;
    return true;
}

void AudioPlayer::close() {
    if (open_) {
        (void)command(L"close " + alias_);
    }
    open_ = false;
    alias_.clear();
}

bool AudioPlayer::play() {
    return open_ && command(L"play " + alias_);
}
bool AudioPlayer::pause() {
    return open_ && command(L"pause " + alias_);
}

bool AudioPlayer::resume() {
    return open_ && command(L"resume " + alias_);
}

void AudioPlayer::stop() {
    if (open_) {
        (void)command(L"stop " + alias_);
    }
}

double AudioPlayer::durationSeconds() const {
    if (!open_) {
        return 0.0;
    }
    wchar_t buffer[64]{};
    const std::wstring command_text = L"status " + alias_ + L" length";
    const MCIERROR result =
        ::mciSendStringW(command_text.c_str(), buffer, 64, nullptr);
    if (result != 0) {
        return 0.0;
    }
    return static_cast<double>(std::wcstoll(buffer, nullptr, 10)) / 1000.0;
}

}  // namespace aurora
