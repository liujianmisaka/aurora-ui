// Aurora UI render benchmark: scale/DPI-ish render timing smoke.
#include <chrono>
#include <cstdio>

import std;
import aurora;

namespace {

class LargeTableModel final : public aurora::TableModel {public:
    [[nodiscard]] int rowCount() const override { return 100000; }
    [[nodiscard]] int columnCount() const override { return 4; }
    [[nodiscard]] std::string cellText(int row, int column) const override {
        return std::to_string(row) + ":" + std::to_string(column);
    }
    [[nodiscard]] std::string headerText(int column) const override {
        return "Column " + std::to_string(column);
    }
};

class WideTableModel final : public aurora::TableModel {
public:
    [[nodiscard]] int rowCount() const override { return 100000; }
    [[nodiscard]] int columnCount() const override { return 30; }
    [[nodiscard]] std::string cellText(int row, int column) const override {
        return "R" + std::to_string(row) + "C" + std::to_string(column);
    }
    [[nodiscard]] std::string headerText(int column) const override {
        return "Column " + std::to_string(column);
    }
};

class BenchmarkD2DWidget final : public aurora::Widget {
public:
    BenchmarkD2DWidget() : Widget("BenchmarkD2DWidget") {}
    void paintD2D(aurora::D2DRenderer& renderer, aurora::Rect bounds) override {
        renderer.fillRect(bounds, aurora::Color::fromRgb(30, 80, 160));
        renderer.drawText(bounds.deflated(aurora::Insets::all(6.0f)), "D2D",
                          aurora::Color::fromRgb(255, 255, 255));
    }
};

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

    aurora::Window table_window(aurora::WindowOptions{
        .title = "Aurora UI 100k Table Benchmark",
        .size = {800.0f, 600.0f},
        .minimumSize = {320.0f, 240.0f},
        .resizable = false,
        .centered = false,
        .toolWindow = true,
    });
    auto& table = table_window.content().emplaceChild<aurora::TableView>();
    table.setGeometry({0.0f, 0.0f, 800.0f, 600.0f});
    table.setModel(std::make_shared<LargeTableModel>());
    table.setCurrentRow(99990);
    double large_table_ms = 0.0;
    for (int iteration = 0; iteration < 3; ++iteration) {
        const auto start = std::chrono::steady_clock::now();
        const aurora::Image image = table_window.renderToImage(1.0f);
        const auto end = std::chrono::steady_clock::now();
        const double milliseconds =
            std::chrono::duration<double, std::milli>(end - start).count();
        large_table_ms = iteration == 0 ? milliseconds
                                        : std::min(large_table_ms, milliseconds);
        if (image.isNull()) {
            std::fprintf(stderr, "large table render failed\n");
            return 1;
        }
    }
    std::printf("large_table_rows=100000 render_ms=%.2f\n", large_table_ms);

    aurora::Window wide_window(aurora::WindowOptions{
        .title = "Aurora UI 30-column Table Benchmark",
        .size = {800.0f, 600.0f},
        .minimumSize = {320.0f, 240.0f},
        .resizable = false,
        .centered = false,
        .toolWindow = true,
    });
    auto& wide_table = wide_window.content().emplaceChild<aurora::TableView>();
    wide_table.setGeometry({0.0f, 0.0f, 800.0f, 600.0f});
    wide_table.setModel(std::make_shared<WideTableModel>());
    wide_table.setCurrentRow(900);
    if (wide_window.renderToImage(1.0f).isNull()) return 1;  // Warm up before sampling.
    std::array<double, 7> samples{};
    for (double& sample : samples) {
        const auto start = std::chrono::steady_clock::now();
        const aurora::Image image = wide_window.renderToImage(1.0f);
        const auto end = std::chrono::steady_clock::now();
        const double milliseconds =
            std::chrono::duration<double, std::milli>(end - start).count();
        if (image.isNull()) {
            std::fprintf(stderr, "wide table render failed\n");
            return 1;
        }
        sample = milliseconds;
    }
    auto sorted = samples;
    std::ranges::sort(sorted);
    std::printf("wide_table_columns=30 render_ms=%.6f samples_ms=", sorted[sorted.size() / 2]);
    for (std::size_t i = 0; i < samples.size(); ++i) {
        std::printf("%s%.6f", i ? "," : "", samples[i]);
    }
    std::printf("\n");

    aurora::PrintPageSettings print_settings;
    print_settings.page_size = {400.0f, 400.0f};
    print_settings.margins = {20.0f, 20.0f, 20.0f, 20.0f};
    const auto print_start = std::chrono::steady_clock::now();
    const std::vector<aurora::Image> print_pages = window.renderPrintPages(print_settings);
    const auto print_end = std::chrono::steady_clock::now();
    const double print_ms =
        std::chrono::duration<double, std::milli>(print_end - print_start).count();
    std::printf("print_pages=%zu print_render_ms=%.2f\n", print_pages.size(), print_ms);

    aurora::WindowOptions d2d_options{
        .title = "Aurora UI D2D widget benchmark",
        .size = {800.0f, 600.0f},
        .minimumSize = {320.0f, 240.0f},
        .resizable = false,
        .centered = false,
        .toolWindow = true,
    };
    d2d_options.d2d_widgets = true;
    aurora::Window d2d_window(d2d_options);
    for (int index = 0; index < 100; ++index) {
        auto& widget = d2d_window.content().emplaceChild<BenchmarkD2DWidget>();
        widget.setGeometry({static_cast<float>(index % 10) * 78.0f,
                            static_cast<float>(index / 10) * 56.0f, 70.0f, 48.0f});
    }
    double d2d_ms = 0.0;
    for (int iteration = 0; iteration < 3; ++iteration) {
        const auto start = std::chrono::steady_clock::now();
        const aurora::Image image = d2d_window.renderToImage(1.0f);
        const auto end = std::chrono::steady_clock::now();
        const double milliseconds =
            std::chrono::duration<double, std::milli>(end - start).count();
        if (image.isNull()) {
            std::fprintf(stderr, "D2D widget render failed\n");
            return 1;
        }
        d2d_ms = iteration == 0 ? milliseconds : std::min(d2d_ms, milliseconds);
    }
    std::printf("d2d_widgets=100 render_ms=%.2f\n", d2d_ms);

    aurora::WindowOptions large_options{
        .title = "Aurora UI large canvas benchmark",
        .size = {2048.0f, 1536.0f},
        .minimumSize = {320.0f, 240.0f},
        .resizable = false,
        .centered = false,
        .toolWindow = true,
    };
    aurora::Window large_window(large_options);
    for (int index = 0; index < 1000; ++index) {
        auto& label = large_window.content().emplaceChild<aurora::Label>(
            "Item " + std::to_string(index));
        label.setGeometry({static_cast<float>(index % 25) * 80.0f,
                           static_cast<float>(index / 25) * 32.0f, 76.0f, 24.0f});
    }
    double large_canvas_ms = 0.0;
    for (int iteration = 0; iteration < 3; ++iteration) {
        const auto start = std::chrono::steady_clock::now();
        const aurora::Image image = large_window.renderToImage(1.0f);
        const auto end = std::chrono::steady_clock::now();
        const double milliseconds =
            std::chrono::duration<double, std::milli>(end - start).count();
        if (image.isNull()) {
            std::fprintf(stderr, "large canvas render failed\n");
            return 1;
        }
        large_canvas_ms =
            iteration == 0 ? milliseconds : std::min(large_canvas_ms, milliseconds);
    }
    std::printf("large_canvas=2048x1536 widgets=1000 render_ms=%.2f\n", large_canvas_ms);

    const auto effect_start = std::chrono::steady_clock::now();
    aurora::D2DCompositor compositor;
    if (!compositor.begin({512.0f, 512.0f})) {
        std::fprintf(stderr, "D2D effect compositor unavailable\n");
        return 1;
    }
    compositor.clear(aurora::Color::fromRgb(20, 24, 32));
    for (int index = 0; index < 8; ++index) {
        compositor.fillRect({static_cast<float>(index * 56), 120.0f, 40.0f, 220.0f},
                            aurora::Color::fromRgb(40, 140, 220));
    }
    if (!compositor.applyGaussianBlur(8.0f)) {
        std::fprintf(stderr, "D2D effect graph failed\n");
        compositor.end();
        return 1;
    }
    compositor.end();
    const aurora::Image effect_image = compositor.toImage();
    const auto effect_end = std::chrono::steady_clock::now();
    if (effect_image.isNull()) {
        std::fprintf(stderr, "D2D effect output failed\n");
        return 1;
    }
    const double effect_ms =
        std::chrono::duration<double, std::milli>(effect_end - effect_start).count();
    std::printf("d2d_effect=512x512 blur_ms=%.2f\n", effect_ms);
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

