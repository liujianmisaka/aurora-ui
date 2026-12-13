#include "../tools/test_windows.inc"
#include <cstdio>

import std;
import aurora;

// Aurora UI micro-benchmarks.
//
// These are deliberately synthetic but exercise the same code paths as real
// windows: retained widget tree construction, layout, full-tree painting,
// event dispatch, text measurement and theme switching. Run with:
//
//   .\build\debug\bin\aurora_benchmarks.exe
//
// The output is intentionally plain text so it can be pasted into
// docs/05-性能与模块化.md and diffed between revisions.



namespace ui = aurora;
using Clock = std::chrono::steady_clock;

namespace {

struct Measurement {
    int iterations = 0;
    std::array<double, 5> samples_ms{};
};

template <typename Fn>
Measurement measure(int iterations, Fn&& fn) {
    const int warmup = std::max(1, iterations / 10);
    for (int index = 0; index < warmup; ++index) {
        fn(index);
    }
    Measurement measurement{iterations};
    for (auto& sample : measurement.samples_ms) {
        const auto start = Clock::now();
        for (int index = 0; index < iterations; ++index) {
            fn(index);
        }
        const auto finish = Clock::now();
        sample = std::chrono::duration<double, std::milli>(finish - start).count();
    }
    return measurement;
}

void report(const char* name, const Measurement& measurement) {
    auto sorted = measurement.samples_ms;
    std::ranges::sort(sorted);
    const double median = sorted[sorted.size() / 2];
    const double us_per_op = 1000.0 / static_cast<double>(measurement.iterations);
    std::printf("%-34s %7d ops %10.2f ms %10.3f us/op samples_us=", name,
                measurement.iterations, median, median * us_per_op);
    for (std::size_t i = 0; i < measurement.samples_ms.size(); ++i) {
        std::printf("%s%.3f", i ? "," : "", measurement.samples_ms[i] * us_per_op);
    }
    std::printf("\n");
}

template <typename Fn>
std::vector<double> sample_latencies(int iterations, Fn&& fn) {
    for (int index = 0; index < 5; ++index) {
        fn(index);
    }
    std::vector<double> samples;
    samples.reserve(static_cast<std::size_t>(iterations));
    for (int index = 0; index < iterations; ++index) {
        const auto start = Clock::now();
        fn(index);
        const auto finish = Clock::now();
        samples.push_back(std::chrono::duration<double, std::milli>(finish - start).count());
    }
    std::sort(samples.begin(), samples.end());
    return samples;
}

void report_latency(const char* name, const std::vector<double>& samples) {
    if (samples.empty()) {
        return;
    }
    const auto percentile = [&](double fraction) {
        const std::size_t index = static_cast<std::size_t>(
            std::min<double>(fraction, 1.0) * static_cast<double>(samples.size() - 1));
        return samples[index];
    };
    std::printf("%-34s p50 %8.3f ms p95 %8.3f ms max %8.3f ms\n", name, percentile(0.50),
                percentile(0.95), samples.back());
}

ui::Panel& makeCard(ui::Panel& grid, const std::string& title, int index) {
    auto& card = grid.emplaceChild<ui::Panel>();
    card.setBackgroundRole(ui::ColorRole::Surface);
    card.setCornerRadius(14.0f);
    card.setPadding(ui::Insets::all(16.0f));
    card.setLayout<ui::BoxLayout>(ui::Orientation::Vertical, 8.0f);

    auto& heading = card.emplaceChild<ui::Label>(title);
    heading.setFont(heading.theme().fonts.body.withWeight(ui::FontWeight::SemiBold));

    for (int row = 0; row < 2; ++row) {
        auto& label = card.emplaceChild<ui::Label>("The quick brown fox jumps over the lazy dog");
        label.setFont(label.theme().fonts.smallText);
        label.setColorRole(ui::ColorRole::TextSecondary);
    }

    auto& button = card.emplaceChild<ui::Button>(index % 2 == 0 ? "Primary action" : "Secondary");
    button.setVariant(index % 2 == 0 ? ui::ButtonVariant::Primary : ui::ButtonVariant::Default);

    if (index % 2 == 0) {
        auto& slider = card.emplaceChild<ui::Slider>();
        slider.setRange(0.0f, 100.0f);
        slider.setValue(static_cast<float>(45 + index * 7));
    } else {
        auto& check = card.emplaceChild<ui::CheckBox>("Remember this option");
        check.setChecked(index % 3 == 0);
    }

    auto& progress = card.emplaceChild<ui::ProgressBar>();
    progress.setValue(static_cast<float>(20 + index * 9) / 100.0f);
    return card;
}

std::unique_ptr<ui::Widget> buildScene() {
    auto root = std::make_unique<ui::Panel>();
    root->setBackgroundRole(ui::ColorRole::Window);
    root->setPadding(ui::Insets::all(20.0f));
    auto* root_layout = root->setLayout<ui::BoxLayout>(ui::Orientation::Vertical, 14.0f);
    root_layout->setMargins(ui::Insets::all(0.0f));

    auto& header = root->emplaceChild<ui::Panel>();
    header.setBackgroundRole(ui::ColorRole::Surface);
    header.setCornerRadius(14.0f);
    header.setPadding(ui::Insets{20.0f, 12.0f, 20.0f, 12.0f});
    header.setLayout<ui::BoxLayout>(ui::Orientation::Horizontal, 12.0f);

    auto& title = header.emplaceChild<ui::Label>("Aurora UI benchmark scene");
    title.setFont(title.theme().fonts.title);
    auto& spacer = header.emplaceChild<ui::Spacer>();
    spacer.setLayoutStretch(1);
    auto& theme_button = header.emplaceChild<ui::Button>("Theme");
    theme_button.setVariant(ui::ButtonVariant::Ghost);
    auto& about_button = header.emplaceChild<ui::Button>("About");
    about_button.setVariant(ui::ButtonVariant::Ghost);

    auto& body = root->emplaceChild<ui::Panel>();
    body.setBackgroundRole(std::nullopt);
    body.setLayoutStretch(1);
    body.setPadding(ui::Insets::all(0.0f));
    body.setLayout<ui::BoxLayout>(ui::Orientation::Horizontal, 14.0f);

    auto& sidebar = body.emplaceChild<ui::Panel>();
    sidebar.setBackgroundRole(ui::ColorRole::Surface);
    sidebar.setCornerRadius(14.0f);
    sidebar.setPadding(ui::Insets::all(14.0f));
    sidebar.setMinimumSize({250.0f, 0.0f});
    sidebar.setMaximumSize({250.0f, 10000.0f});
    sidebar.setLayout<ui::BoxLayout>(ui::Orientation::Vertical, 6.0f);

    auto& nav = sidebar.emplaceChild<ui::Label>("NAVIGATION");
    nav.setFont(nav.theme().fonts.smallText.withWeight(ui::FontWeight::SemiBold));
    for (int index = 0; index < 10; ++index) {
        auto& item = sidebar.emplaceChild<ui::Button>("Navigation item " + std::to_string(index + 1));
        item.setVariant(ui::ButtonVariant::Ghost);
    }
    auto& dark = sidebar.emplaceChild<ui::CheckBox>("Dark appearance");
    dark.setChecked(false);

    auto& content = body.emplaceChild<ui::Panel>();
    content.setBackgroundRole(std::nullopt);
    content.setPadding(ui::Insets::all(0.0f));
    content.setLayoutStretch(1);
    content.setLayout<ui::GridLayout>(3, 12.0f);

    for (int index = 0; index < 9; ++index) {
        makeCard(content, "Card " + std::to_string(index + 1), index);
    }
    return root;
}

std::unique_ptr<ui::Widget> buildTextOnlyScene() {
    auto root = std::make_unique<ui::Panel>();
    root->setBackgroundRole(ui::ColorRole::Window);
    root->setPadding(ui::Insets::all(20.0f));
    root->setLayout<ui::GridLayout>(4, 8.0f);
    for (int index = 0; index < 120; ++index) {
        auto& label = root->emplaceChild<ui::Label>(
            "Label " + std::to_string(index) + " — the quick brown fox jumps over the lazy dog");
        label.setFont(label.theme().fonts.body);
    }
    return root;
}

std::unique_ptr<ui::Widget> buildPanelsOnlyScene() {
    auto root = std::make_unique<ui::Panel>();
    root->setBackgroundRole(ui::ColorRole::Window);
    root->setPadding(ui::Insets::all(20.0f));
    root->setLayout<ui::GridLayout>(5, 10.0f);
    for (int index = 0; index < 60; ++index) {
        auto& panel = root->emplaceChild<ui::Panel>();
        panel.setBackgroundRole(index % 2 == 0 ? ui::ColorRole::Surface : ui::ColorRole::SurfaceAlt);
        panel.setCornerRadius(12.0f);
        panel.setMinimumSize({160.0f, 80.0f});
    }
    return root;
}

struct EmptyWidget final : ui::Widget {
    EmptyWidget() = default;
};

std::unique_ptr<ui::Widget> buildEmptyWidgetsScene() {
    auto root = std::make_unique<ui::Panel>();
    root->setBackgroundRole(ui::ColorRole::Window);
    root->setLayout<ui::GridLayout>(20, 4.0f);
    for (int index = 0; index < 400; ++index) {
        root->emplaceChild<EmptyWidget>();
    }
    return root;
}

// Raw painter micro-benchmarks: one widget, N primitive calls per paint. Used
// to separate GDI+ primitive cost from widget-tree traversal cost.
struct RawRoundedRectsWidget final : ui::Widget {
    explicit RawRoundedRectsWidget(int count) : count_(count) {}
    void paintEvent(ui::PaintEvent& event) override {
        auto& painter = event.painter();
        const ui::Color color{100, 150, 255, 120};
        for (int index = 0; index < count_; ++index) {
            const float x = static_cast<float>((index % 24) * 45);
            const float y = static_cast<float>((index / 24) * 32);
            painter.fillRoundedRect({x, y, 36.0f, 24.0f}, 8.0f, color);
        }
    }
    int count_ = 0;
};

struct RawTextWidget final : ui::Widget {
    explicit RawTextWidget(int count) : count_(count) {}
    void paintEvent(ui::PaintEvent& event) override {
        auto& painter = event.painter();
        for (int index = 0; index < count_; ++index) {
            const float x = static_cast<float>((index % 12) * 95);
            const float y = static_cast<float>((index / 12) * 22);
            painter.drawText({x, y, 92.0f, 20.0f}, "Benchmark label text", theme().fonts.body,
                             theme().palette.text, ui::TextAlignment{}, false, true);
        }
    }
    int count_ = 0;
};

struct RetainedTextWidget final : ui::Widget {
    explicit RetainedTextWidget(bool cached) : cached_(cached) {
        for (int index = 0; index < 500; ++index) {
            const float x = static_cast<float>((index % 12) * 80);
            const float y = static_cast<float>((index / 12) * 14);
            layer_.commands().drawText({x, y, 79, 14}, "Label", {40, 65, 90}, 12);
        }
    }
    void paintEvent(ui::PaintEvent& event) override {
        if (cached_) layer_.draw(event.painter(), rect());
        else layer_.commands().replay(event.painter());
    }
    ui::PaintLayer layer_;
    bool cached_;
};

struct RawFillRectsWidget final : ui::Widget {
    explicit RawFillRectsWidget(int count) : count_(count) {}
    void paintEvent(ui::PaintEvent& event) override {
        auto& painter = event.painter();
        const ui::Color color{100, 150, 255, 120};
        for (int index = 0; index < count_; ++index) {
            const float x = static_cast<float>((index % 40) * 28);
            const float y = static_cast<float>((index / 40) * 18);
            painter.fillRect({x, y, 24.0f, 14.0f}, color);
        }
    }
    int count_ = 0;
};

}  // namespace

int main() {
    const bool background = aurora_test::backgroundWindows();
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    ui::Application application("aurora-benchmarks");
    ui::WindowOptions options;
    options.title = "Aurora UI benchmarks";
    options.size = {1180.0f, 820.0f};
    ui::Window window(options);
    window.setContent(buildScene());

    // Force layout once, then keep reusing the same image for paint-only runs.
    const ui::Size client = window.size();
    const int image_width = static_cast<int>(client.width);
    const int image_height = static_cast<int>(client.height);
    ui::Image target = ui::Image::create(image_width, image_height);
    ui::Image target_15 = ui::Image::create(static_cast<int>(std::round(client.width * 1.5f)),
                                            static_cast<int>(std::round(client.height * 1.5f)));

    if (target.isNull() || target_15.isNull()) {
        std::fprintf(stderr, "failed to create benchmark render targets\n");
        return 1;
    }
    if (auto status = window.renderInto(target, 1.0f); !status) {
        std::fprintf(stderr, "warmup render failed: %s\n", status.error().toString().c_str());
        return 1;
    }
    if (auto status = window.renderInto(target_15, 1.5f); !status) {
        std::fprintf(stderr, "warmup 1.5x render failed: %s\n", status.error().toString().c_str());
        return 1;
    }

    std::printf("Aurora UI benchmarks (client %.0fx%.0f DIP, scale %.2f)\n", client.width,
                client.height, static_cast<double>(window.scale()));
    std::printf("%-34s %7s %14s %12s\n", "scenario", "iters", "total", "per op");

    const auto bench_scene = [&](const char* name, std::unique_ptr<ui::Widget> scene, int iterations) {
        window.setContent(std::move(scene));
        (void)window.renderInto(target, 1.0f);
        report(name, measure(iterations, [&](int) {
                   (void)window.renderInto(target, 1.0f);
               }));
    };
    bench_scene("paint_text_only", buildTextOnlyScene(), 30);
    bench_scene("paint_panels_only", buildPanelsOnlyScene(), 30);
    bench_scene("paint_empty_400_widgets", buildEmptyWidgetsScene(), 30);
    bench_scene("raw_500_fill_rects", std::make_unique<RawFillRectsWidget>(500), 60);
    bench_scene("raw_500_rounded_rects", std::make_unique<RawRoundedRectsWidget>(500), 60);
    bench_scene("raw_500_draw_text", std::make_unique<RawTextWidget>(500), 40);

    bench_scene("display_500_text", std::make_unique<RetainedTextWidget>(false), 40);
    bench_scene("layer_500_text", std::make_unique<RetainedTextWidget>(true), 40);

    // Incremental repaint, as done by animations (gallery progress/slider).
    {
        auto progress_scene = std::make_unique<ui::Panel>();
        progress_scene->setBackgroundRole(ui::ColorRole::Window);
        progress_scene->setPadding(ui::Insets::all(24.0f));
        progress_scene->setLayout<ui::BoxLayout>(ui::Orientation::Vertical, 12.0f);
        auto& caption = progress_scene->emplaceChild<ui::Label>("Animation progress");
        caption.setFont(caption.theme().fonts.title);
        auto& progress = progress_scene->emplaceChild<ui::ProgressBar>();
        progress.setFixedSize({420.0f, 20.0f});
        ui::ProgressBar* progress_ptr = &progress;
        window.setContent(std::move(progress_scene));
        (void)window.renderInto(target, 1.0f);
        const ui::Rect dirty = progress_ptr->boundsInWindow();
        report("progress_tick_dirty_region", measure(200, [&](int index) {
                   progress_ptr->setValue(static_cast<float>(index % 100) / 100.0f);
                   (void)window.renderInto(target, dirty, 1.0f);
               }));
        report("progress_tick_full_window", measure(40, [&](int index) {
                   progress_ptr->setValue(static_cast<float>(index % 100) / 100.0f);
                   (void)window.renderInto(target, 1.0f);
               }));
    }

    window.setContent(buildScene());
    (void)window.renderInto(target, 1.0f);

    report("paint_only_1x", measure(60, [&](int) {
               (void)window.renderInto(target, 1.0f);
           }));
    report("paint_only_1.5x", measure(40, [&](int) {
               (void)window.renderInto(target_15, 1.5f);
           }));
    report("layout_and_paint_1x", measure(40, [&](int) {
               window.content().invalidateLayout();
               (void)window.renderInto(target, 1.0f);
           }));
    report("full_renderToImage_1x", measure(30, [&](int) {
               ui::Image image = window.renderToImage(1.0f);
               (void)image;
           }));

    // Direct2D batch backend. Uses the same scene and render-target size so the
    // numbers are directly comparable with the GDI+ rows above.
    {
        ui::WindowOptions d2d_options = options;
        d2d_options.direct2d_text = true;
        ui::Window d2d_window(d2d_options);
        d2d_window.setContent(buildScene());
        const ui::Size d2d_client = d2d_window.size();
        ui::Image d2d_target = ui::Image::create(static_cast<int>(d2d_client.width),
                                                 static_cast<int>(d2d_client.height));
        if (!d2d_target.isNull()) {
            (void)d2d_window.renderInto(d2d_target, 1.0f);
            report("d2d_paint_only_1x", measure(60, [&](int) {
                       (void)d2d_window.renderInto(d2d_target, 1.0f);
                   }));
            report_latency("d2d_paint_only_latency",
                           sample_latencies(40, [&](int) {
                               (void)d2d_window.renderInto(d2d_target, 1.0f);
                           }));
        }

        auto progress_scene = std::make_unique<ui::Panel>();
        progress_scene->setBackgroundRole(ui::ColorRole::Window);
        progress_scene->setPadding(ui::Insets::all(24.0f));
        progress_scene->setLayout<ui::BoxLayout>(ui::Orientation::Vertical, 12.0f);
        auto& caption = progress_scene->emplaceChild<ui::Label>("D2D animation progress");
        caption.setFont(caption.theme().fonts.title);
        auto& progress = progress_scene->emplaceChild<ui::ProgressBar>();
        progress.setFixedSize({420.0f, 20.0f});
        ui::ProgressBar* progress_ptr = &progress;
        d2d_window.setContent(std::move(progress_scene));
        if (ui::Image dirty_target = ui::Image::create(static_cast<int>(d2d_client.width),
                                                       static_cast<int>(d2d_client.height));
            !dirty_target.isNull()) {
            (void)d2d_window.renderInto(dirty_target, 1.0f);
            const ui::Rect dirty = progress_ptr->boundsInWindow();
            report("d2d_progress_tick_dirty", measure(200, [&](int index) {
                       progress_ptr->setValue(static_cast<float>(index % 100) / 100.0f);
                       (void)d2d_window.renderInto(dirty_target, dirty, 1.0f);
                   }));
            report_latency("d2d_progress_tick_latency",
                           sample_latencies(100, [&](int index) {
                               progress_ptr->setValue(static_cast<float>(index % 100) / 100.0f);
                               (void)d2d_window.renderInto(dirty_target, dirty, 1.0f);
                           }));
        }
    }

    // First frame includes D2D/WIC target creation and glyph/format caches.
    {
        ui::WindowOptions first_options = options;
        first_options.direct2d_text = true;
        const auto start = Clock::now();
        ui::Window first_window(first_options);
        first_window.setContent(buildScene());
        ui::Image first_target = ui::Image::create(image_width, image_height);
        if (!first_target.isNull()) {
            (void)first_window.renderInto(first_target, 1.0f);
        }
        const auto finish = Clock::now();
        std::printf("%-34s one-shot %8.2f ms\n", "d2d_first_frame",
                    std::chrono::duration<double, std::milli>(finish - start).count());
    }

    report("event_dispatch_mouse_move", measure(20000, [&](int index) {
               const float x = 30.0f + static_cast<float>(index % 1100);
               const float y = 30.0f + static_cast<float>((index * 37) % 760);
               window.dispatchMouseMove({x, y});
           }));
    report("event_dispatch_mouse_move_local", measure(20000, [&](int index) {
               // Typical pointer jitter inside one widget: no hover transition.
               const float x = 320.0f + static_cast<float>(index % 24);
               const float y = 300.0f + static_cast<float>((index / 24) % 24);
               window.dispatchMouseMove({x, y});
           }));
    report("event_dispatch_key", measure(20000, [&](int index) {
               const ui::Key key = index % 4 == 0 ? ui::Key::Tab : ui::Key::A;
               window.dispatchKeyPress(key);
           }));

    // Long-text caret hit: binary search over prefix widths instead of O(n²).
    {
        ui::Window text_window(options);
        auto& box = text_window.content().emplaceChild<ui::TextBox>();
        box.setGeometry({10.0f, 10.0f, 720.0f, 32.0f});
        std::string long_text;
        long_text.reserve(2000 * 8);
        for (int index = 0; index < 2000; ++index) {
            long_text += "text";
        }
        box.setText(long_text);
        if (!background) text_window.show();
        report("text_box_click_2000", measure(200, [&](int) {
                   text_window.dispatchMousePress({700.0f, 24.0f}, ui::MouseButton::Left);
               }));
        text_window.hide();
    }

    {
        ui::Window text_area_window(options);
        auto& area = text_area_window.content().emplaceChild<ui::TextArea>();
        area.setGeometry({10.0f, 10.0f, 720.0f, 120.0f});
        std::string long_line;
        long_line.reserve(2000 * 8);
        for (int index = 0; index < 2000; ++index) {
            long_line += "text";
        }
        area.setText(long_line);
        if (!background) text_area_window.show();
        report("text_area_click_2000", measure(200, [&](int) {
                   text_area_window.dispatchMousePress({700.0f, 24.0f},
                                                       ui::MouseButton::Left);
               }));
        text_area_window.hide();
    }

    const ui::Font body_font = ui::Theme::light().fonts.body;
    const std::string sample = "Aurora UI text measurement cache benchmark sample";
    report("measure_text_cached_repeat", measure(5000, [&](int) {
               (void)ui::measureText(sample, body_font, 420.0f);
           }));
    std::vector<std::string> samples;
    samples.reserve(5000);
    for (int index = 0; index < 5000; ++index) {
        samples.push_back("Sample text #" + std::to_string(index) + " with a variable suffix");
    }
    report("measure_text_unique", measure(5000, [&](int index) {
               (void)ui::measureText(samples[static_cast<std::size_t>(index % samples.size())],
                                     body_font, 420.0f);
           }));

    report("build_scene", measure(60, [&](int) {
               auto scene = buildScene();
               (void)scene;
           }));

    bool dark = false;
    report("theme_switch_apply", measure(30, [&](int) {
               dark = !dark;
               application.setTheme(dark ? ui::Theme::dark() : ui::Theme::light());
           }));

    // Keep the scene alive until the end; window/render targets destruct after
    // GDI+ objects created above, which is the supported order.
    application.setTheme(ui::Theme::light());
    window.applyTheme();
    return 0;
}

