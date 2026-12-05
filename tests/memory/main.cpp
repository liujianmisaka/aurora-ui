#include <windows.h>
#include <psapi.h>

#include <cstdio>

import std;
import aurora;

// Memory/soak smoke: repeatedly builds and tears down a window with a mixed
// widget tree. It catches unbounded per-window leaks; GDI+/DirectWrite caches
// are process-wide and therefore excluded from the upper bound by allowing a
// fixed headroom.

namespace {

namespace ui = aurora;

ui::WindowOptions makeOptions() {
    return ui::WindowOptions{
        .title = "Aurora UI memory soak",
        .size = {480.0f, 360.0f},
        .minimumSize = {160.0f, 120.0f},
        .resizable = true,
        .centered = false,
        .startMaximized = false,
        .darkTitleBar = false,
        .frame = ui::WindowFrame::Standard,
        .topMost = false,
        .toolWindow = true,
    };
}

[[nodiscard]] std::size_t privateBytes() {
    PROCESS_MEMORY_COUNTERS counters{};
    if (::GetProcessMemoryInfo(::GetCurrentProcess(), &counters, sizeof(counters)) == FALSE) {
        return 0;
    }
    return counters.PagefileUsage;
}

int run() {
    ui::Application app("Aurora UI memory soak");
    const std::size_t baseline = privateBytes();
    for (int iteration = 0; iteration < 24; ++iteration) {
        ui::Window window(makeOptions());
        auto& root = window.content();
        for (int index = 0; index < 80; ++index) {
            if (index % 4 == 0) {
                auto& button = root.emplaceChild<ui::Button>("Memory " + std::to_string(index));
                button.setGeometry({static_cast<float>((index % 10) * 44),
                                    static_cast<float>((index / 10) * 32), 40.0f, 28.0f});
            } else if (index % 4 == 1) {
                auto& box = root.emplaceChild<ui::TextBox>("text " + std::to_string(index));
                box.setGeometry({static_cast<float>((index % 10) * 44),
                                 static_cast<float>((index / 10) * 32), 40.0f, 28.0f});
            } else if (index % 4 == 2) {
                auto& label = root.emplaceChild<ui::Label>("label " + std::to_string(index));
                label.setGeometry({static_cast<float>((index % 10) * 44),
                                   static_cast<float>((index / 10) * 32), 40.0f, 28.0f});
            } else {
                auto& check = root.emplaceChild<ui::CheckBox>("check " + std::to_string(index));
                check.setGeometry({static_cast<float>((index % 10) * 44),
                                   static_cast<float>((index / 10) * 32), 40.0f, 28.0f});
            }
        }
        (void)window.renderToImage(1.0f);
        window.close();
    }
    const std::size_t current = privateBytes();
    if (baseline != 0 && current > baseline + 64U * 1024U * 1024U) {
        std::fprintf(stderr, "memory growth exceeded headroom: %zu -> %zu bytes\n", baseline, current);
        return 1;
    }
    return 0;
}

}  // namespace

int main() {
    return run();
}
