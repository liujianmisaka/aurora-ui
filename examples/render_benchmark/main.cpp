// Aurora UI render benchmark: scale/DPI-ish render timing smoke.
#include <chrono>
#include <cstdio>

import std;
import aurora;

namespace {

int run() {
    aurora::Application application("Aurora UI Render Benchmark");
    aurora::Window window(aurora::WindowOptions{
        .title = "Render Benchmark",
        .size = {800.0f, 600.0f},
        .minimumSize = {320.0f, 240.0f},
        .resizable = false,
        .centered = false,
        .toolWindow = true,
    });
    auto& root = window.content();
    auto& panel = root.emplaceChild<aurora::Panel>();
    panel.setGeometry({0.0f, 0.0f, 800.0f, 600.0f});
    for (int index = 0; index < 600; ++index) {
        auto& label = root.emplaceChild<aurora::Label>("Row " + std::to_string(index));
        label.setGeometry({static_cast<float>(index % 8) * 100.0f,
                           static_cast<float>((index / 8) % 6) * 100.0f + 10.0f, 90.0f, 20.0f});
    }

    const std::vector<aurora::GpuAdapterInfo> adapters = aurora::enumerateGpuAdapters();
    std::printf("gpu_adapters=%zu\n", adapters.size());
    for (const aurora::GpuAdapterInfo& adapter : adapters) {
        std::printf("adapter=%s software=%d dedicated=%llu\n", adapter.name.c_str(),
                    adapter.software ? 1 : 0,
                    static_cast<unsigned long long>(adapter.dedicated_video_memory));
    }

    const std::array<float, 5> scales{1.0f, 1.25f, 1.5f, 2.0f, 2.5f};
    std::printf("widgets=601\n");
    for (float scale : scales) {
        const auto start = std::chrono::steady_clock::now();
        const aurora::Image image = window.renderToImage(scale);
        const auto end = std::chrono::steady_clock::now();
        const double milliseconds =
            std::chrono::duration<double, std::milli>(end - start).count();
        std::printf("scale=%.2f size=%dx%d render_ms=%.2f\n", scale,
                    static_cast<int>(image.size().width), static_cast<int>(image.size().height),
                    milliseconds);
    }
    return 0;
}

}  // namespace

int main() {
    try {
        return run();
    } catch (const std::exception& error) {
        std::fprintf(stderr, "render_benchmark failed: %s\n", error.what());
        return 1;
    }
}

