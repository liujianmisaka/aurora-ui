#include <cstdio>

import std;
import aurora;

// Deterministic fuzz smoke test: drives text layout, UTF-8 decoding, text
// editing and offscreen rendering with pseudo-random byte sequences. It is not
// a replacement for a coverage-guided fuzzer, but it runs on every CI build and
// catches crashes/asserts in the hot input paths.

namespace {

namespace ui = aurora;

ui::WindowOptions makeOptions() {
    return ui::WindowOptions{
        .title = "Aurora UI fuzz window",
        .size = {480.0f, 320.0f},
        .minimumSize = {160.0f, 120.0f},
        .resizable = false,
        .centered = false,
        .startMaximized = false,
        .darkTitleBar = false,
        .frame = ui::WindowFrame::Standard,
        .topMost = false,
        .toolWindow = true,
    };
}

class Rng {
public:
    explicit Rng(std::uint64_t seed) : state_(seed) {}
    [[nodiscard]] std::uint32_t next() {
        state_ ^= state_ << 13;
        state_ ^= state_ >> 7;
        state_ ^= state_ << 17;
        return static_cast<std::uint32_t>(state_);
    }
    [[nodiscard]] std::string bytes(std::size_t length, bool valid_utf8) {
        std::string result;
        result.reserve(length);
        for (std::size_t index = 0; index < length; ++index) {
            if (valid_utf8) {
                const std::uint32_t choice = next() % 4;
                if (choice == 0) {
                    result.push_back(static_cast<char>('a' + next() % 26));
                } else if (choice == 1) {
                    result.append("\xE4\xBD\xA0");  // 你
                } else if (choice == 2) {
                    result.append("\xF0\x9F\x98\x80");  // 😀
                } else {
                    result.push_back(static_cast<char>(' ' + next() % 90));
                }
            } else {
                result.push_back(static_cast<char>(next() & 0xFF));
            }
        }
        return result;
    }

private:
    std::uint64_t state_;
};

}  // namespace

int main() {
    ui::Application app("Aurora UI fuzz smoke");
    ui::Window window(makeOptions());
    auto& box = window.content().emplaceChild<ui::TextBox>();
    box.setGeometry({16.0f, 16.0f, 440.0f, 34.0f});
    auto& label = window.content().emplaceChild<ui::Label>("fuzz");
    label.setGeometry({16.0f, 64.0f, 440.0f, 200.0f});

    Rng rng(0xA0B0C0D0E0F01234ULL);
    for (int iteration = 0; iteration < 2500; ++iteration) {
        const std::string text = rng.bytes(static_cast<std::size_t>(rng.next() % 48), (rng.next() & 1U) != 0);
        box.setText(text);
        box.setPlaceholder(text);
        label.setText(text);
        window.dispatchTextInput(text);
        window.dispatchComposition(text, static_cast<int>(rng.next() % 32));
        window.dispatchComposition({}, 0);
        (void)window.renderToImage(1.0f);
    }
    return 0;
}
