// Aurora UI module partition: media services.
export module aurora:media;

import std;
import :core;

export {
namespace aurora {

// MCI-backed audio player for WAV/MP3/other installed MCI codecs.
class AudioPlayer {
public:
    AudioPlayer();
    ~AudioPlayer();

    AudioPlayer(const AudioPlayer&) = delete;
    AudioPlayer& operator=(const AudioPlayer&) = delete;

    bool open(const std::filesystem::path& file);
    void close();
    [[nodiscard]] bool isOpen() const noexcept { return open_; }

    bool play();
    bool pause();
    bool resume();
    void stop();

    [[nodiscard]] double durationSeconds() const;
    [[nodiscard]] std::string lastError() const { return last_error_; }

private:
    bool command(std::wstring_view command_text);

    bool open_ = false;
    std::wstring alias_;
    std::string last_error_;
};

}  // namespace aurora
}
