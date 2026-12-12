#include <cstdio>
#include <cstdlib>

import std;
import aurora;

#include "aurora_test.inc"

// Render-target tests: Image::create + Window::renderInto, including partial
// (dirty-region) rendering that backs animated repaints and the native dirty
// blit path. A full render and a dirty-region render of the same state must
// agree pixel-for-pixel inside the dirty rectangle and leave the rest intact.



namespace {

namespace ui = aurora;

constexpr float kWidth = 320.0f;
constexpr float kHeight = 240.0f;
constexpr ui::Color kRed{230, 20, 20, 255};
constexpr ui::Color kBlue{20, 60, 230, 255};

class SolidBlockWidget final : public ui::Widget {
public:
    SolidBlockWidget() : ui::Widget("SolidBlockWidget") { setFixedSize({120.0f, 60.0f}); }
    void setColor(ui::Color color) {
        color_ = color;
        update();
    }
    void paintEvent(ui::PaintEvent& event) override { event.painter().fillRect(rect(), color_); }

private:
    ui::Color color_{kRed};
};

ui::WindowOptions makeOptions() {
    return ui::WindowOptions{.title = "Aurora UI render-target test",
                             .size = {kWidth, kHeight},
                             .minimumSize = {160.0f, 120.0f},
                             .resizable = false,
                             .centered = false,
                             .darkTitleBar = false,
                             .toolWindow = true};
}

bool samePixel(const ui::Color& left, const ui::Color& right) {
    return left.r == right.r && left.g == right.g && left.b == right.b && left.a == right.a;
}

}  // namespace

TEST_CASE("render.image_create_validates_dimensions") {
    const ui::Image valid = ui::Image::create(64, 32);
    CHECK(valid.size() == ui::Size(64.0f, 32.0f));
    CHECK(valid.pixelAt(0, 0).a == 0);
    CHECK(ui::Image::create(0, 10).isNull());
    CHECK(ui::Image::create(10, -1).isNull());
}

TEST_CASE("render.render_into_reuses_target") {
    ui::Window window(makeOptions());
    auto root = std::make_unique<ui::Panel>();
    root->setBackgroundRole(ui::ColorRole::Window);
    auto& block = root->emplaceChild<SolidBlockWidget>();
    block.setGeometry({30.0f, 40.0f, 120.0f, 60.0f});
    window.setContent(std::move(root));

    const ui::Image reference = window.renderToImage(1.0f);
    REQUIRE(!reference.isNull());
    ui::Image target = ui::Image::create(static_cast<int>(kWidth), static_cast<int>(kHeight));
    REQUIRE(!target.isNull());
    const auto status = window.renderInto(target, 1.0f);
    REQUIRE(status.has_value());

    CHECK_EQ(target.size(), reference.size());
    CHECK(samePixel(target.pixelAt(35, 45), reference.pixelAt(35, 45)));
    CHECK(samePixel(target.pixelAt(5, 5), reference.pixelAt(5, 5)));

    // Wrong target size must be rejected instead of silently clipping.
    ui::Image wrong = ui::Image::create(100, 100);
    const auto rejected = window.renderInto(wrong, 1.0f);
    REQUIRE(!rejected.has_value());
    CHECK(rejected.error().code == ui::ErrorCode::InvalidArgument);
}

TEST_CASE("render.dirty_region_matches_full_render") {
    ui::Window window(makeOptions());
    auto root = std::make_unique<ui::Panel>();
    root->setBackgroundRole(ui::ColorRole::Window);
    auto& block = root->emplaceChild<SolidBlockWidget>();
    block.setGeometry({30.0f, 40.0f, 120.0f, 60.0f});
    window.setContent(std::move(root));

    const ui::Image red_full = window.renderToImage(1.0f);
    REQUIRE(!red_full.isNull());
    ui::Image target = ui::Image::create(static_cast<int>(kWidth), static_cast<int>(kHeight));
    REQUIRE(!target.isNull());
    REQUIRE(window.renderInto(target, 1.0f).has_value());  // old (red) state

    block.setColor(kBlue);
    const ui::Image blue_full = window.renderToImage(1.0f);
    REQUIRE(!blue_full.isNull());
    // Partial repaint: only the top half of the block is dirty. The other half
    // must keep the old (red) pixels; the dirty half must match a full render.
    const ui::Rect dirty{30.0f, 40.0f, 120.0f, 30.0f};
    CHECK_EQ(dirty.x, 30.0f);
    CHECK_EQ(dirty.y, 40.0f);
    CHECK_EQ(dirty.width, 120.0f);
    CHECK_EQ(dirty.height, 30.0f);

    REQUIRE(window.renderInto(target, dirty, 1.0f).has_value());

    const int left = static_cast<int>(dirty.x);
    const int top = static_cast<int>(dirty.y);
    const int right = static_cast<int>(dirty.x + dirty.width);
    const int bottom = static_cast<int>(dirty.y + dirty.height);
    int compared_inside = 0;
    int compared_outside = 0;
    int mismatches_inside = 0;
    int mismatches_outside = 0;
    for (int y = 0; y < static_cast<int>(kHeight); ++y) {
        for (int x = 0; x < static_cast<int>(kWidth); ++x) {
            const ui::Color actual = target.pixelAt(x, y);
            const bool inside = x >= left && x < right && y >= top && y < bottom;
            if (inside) {
                ++compared_inside;
                if (!samePixel(actual, blue_full.pixelAt(x, y))) {
                    ++mismatches_inside;
                }
            } else {
                ++compared_outside;
                if (!samePixel(actual, red_full.pixelAt(x, y))) {
                    ++mismatches_outside;
                }
            }
        }
    }
    CHECK(compared_inside > 0);
    CHECK(compared_outside > 0);
    CHECK_EQ(mismatches_inside, 0);
    CHECK_EQ(mismatches_outside, 0);
}

TEST_CASE("render.p18.raster_edge_preserves_right_and_bottom_text") {
    struct EdgeText final : ui::Widget {
        float extent = 0;
        void paintEvent(ui::PaintEvent& e) override {
            auto& p = e.painter();
            p.fillRect(rect(), {255, 255, 255, 255});
            p.drawText({200 - extent, 0, extent, 48}, "RIGHT", theme().fonts.body,
                       {0, 0, 0, 255}, {ui::TextHAlign::Right, ui::TextVAlign::Middle});
            p.drawText({0, 180 - extent, 110, extent}, "BOTTOM", theme().fonts.body,
                       {0, 0, 0, 255}, {ui::TextHAlign::Left, ui::TextVAlign::Bottom});
        }
    };
    ui::Window window(makeOptions());
    auto& edge = window.content().emplaceChild<EdgeText>();
    edge.setGeometry({0, 0, 240, 200});
    const auto measure = [&](int pixels, int scale) {
        edge.extent = static_cast<float>(pixels) / static_cast<float>(scale);
        const auto image = window.renderToImage(static_cast<float>(scale));
        const auto rgb = image.copyRgbPixels();
        REQUIRE(rgb.has_value());
        int right = -1, bottom = -1;
        const auto stride = static_cast<std::size_t>(image.size().width);
        for (int y = 0; y < 190 * scale; ++y) {
            for (int x = 0; x < 210 * scale; ++x) {
                if ((*rgb)[(static_cast<std::size_t>(y) * stride + x) * 3] < 128) {
                    if (y < 48 * scale) right = std::max(x, right);
                    if (y > 130 * scale) bottom = std::max(y, bottom);
                }
            }
        }
        return std::pair{right, bottom};
    };
    for (int scale : {1, 3}) {
        const auto reference = measure(240 * scale, scale);
        REQUIRE(reference.first > 180 * scale && reference.second > 150 * scale);
        for (int pixels : {4095, 4096, 4097, 4500}) {
            const auto ink = measure(pixels, scale);
            CHECK(std::abs(ink.first - reference.first) <= 2);
            CHECK(std::abs(ink.second - reference.second) <= 2);
        }
    }
}

namespace aurora::detail {
extern "C++" std::size_t rasterCacheHits() noexcept;
}

TEST_CASE("render.p18.cache_hits_only_static_text") {
    ui::Window window(makeOptions());
    auto& root = window.content();
    root.emplaceChild<ui::TextBox>("box").setGeometry({0, 0, 200, 40});
    root.emplaceChild<ui::TextArea>("area").setGeometry({0, 45, 200, 60});
    auto& rich = root.emplaceChild<ui::RichTextEditor>();
    rich.insertText("rich");
    rich.setGeometry({0, 110, 200, 65});
    const auto repeatedHits = [&] {
        REQUIRE(!window.renderToImage(1).isNull());
        const auto before = ui::detail::rasterCacheHits();
        REQUIRE(!window.renderToImage(1).isNull());
        return ui::detail::rasterCacheHits() - before;
    };
    CHECK_EQ(repeatedHits(), 0U);
    root.emplaceChild<ui::Label>("static").setGeometry({0, 180, 200, 32});
    char* disabled = nullptr;
    std::size_t length = 0;
    REQUIRE(_dupenv_s(&disabled, &length, "AURORA_NO_PAINT_CACHES") == 0);
    const auto hits = repeatedHits();
    CHECK(disabled ? hits == 0 : hits > 0);
    std::free(disabled);
}

TEST_CASE("render.p18.cache_evicts_least_recently_used_text") {
    struct TextTile final : ui::Widget {
        int index = 0;
        void paintEvent(ui::PaintEvent& event) override {
            event.painter().drawText({0, 0, 1024, 1024}, std::format("tile-{}", index),
                                     theme().fonts.body, {0, 0, 0, 255});
        }
    };
    ui::Window window(makeOptions());
    auto& tile = window.content().emplaceChild<TextTile>();
    tile.setGeometry({0, 0, 240, 100});
    const auto hit = [&](int index) {
        tile.index = index;
        const auto before = ui::detail::rasterCacheHits();
        REQUIRE(!window.renderToImage(1).isNull());
        return ui::detail::rasterCacheHits() > before;
    };
    // Eight 4 MiB tiles fill the 32 MiB cache. Touching tile 0 protects it
    // when tile 8 is inserted, so tile 1 must be evicted instead.
    for (int index = 0; index < 8; ++index) CHECK(!hit(index));
    char* disabled = nullptr;
    std::size_t length = 0;
    REQUIRE(_dupenv_s(&disabled, &length, "AURORA_NO_PAINT_CACHES") == 0);
    const bool enabled = disabled == nullptr;
    std::free(disabled);
    CHECK_EQ(hit(0), enabled);
    CHECK(!hit(8));
    CHECK_EQ(hit(0), enabled);
    CHECK(!hit(1));
}

TEST_CASE("render.p24.cache_evicts_small_one_off_labels") {
    struct VariableLabel final : ui::Widget {
        std::size_t count = 1;
        void paintEvent(ui::PaintEvent& e) override {
            for (std::size_t i = 0; i < count; ++i)
                e.painter().drawText({0, 0, 60, 20}, std::format("unit-{}", i), theme().fonts.body, {0, 0, 0});
        }
    };
    ui::Window window(makeOptions());
    auto& label = window.content().emplaceChild<VariableLabel>();
    label.setGeometry({0, 0, 60, 20});
    label.count = 769;
    REQUIRE(!window.renderToImage(1).isNull());
    const auto hits = ui::detail::rasterCacheHits();
    label.count = 1;
    REQUIRE(!window.renderToImage(1).isNull());
    CHECK_EQ(ui::detail::rasterCacheHits(), hits);
}

TEST_CASE("render.p26.reused_text_survives_streaming_and_theme_changes") {
    struct Restore {
        ui::Application* app;
        ui::Theme old;
        ~Restore() { app->setTheme(old); }
    };
    auto* app = ui::Application::instance();
    REQUIRE(app);
    Restore restore{app, app->theme()};
    struct Captions final : ui::Widget {
        int first = 0;
        int count = 400;
        void paintEvent(ui::PaintEvent& e) override {
            auto& p = e.painter();
            for (int i = 0; i < count; ++i) {
                const float x = static_cast<float>((i % 20) * 16);
                const float y = static_cast<float>((i / 20) * 8);
                p.drawText({x, y, 16, 8}, std::to_string(first + i), ui::Font{"Segoe UI", 6},
                           theme().palette.text, {}, false, true);
            }
            p.drawText({2, 198, 210, 26}, "العربية 42 中文 abc", theme().fonts.body, theme().palette.accent,
                       {ui::TextHAlign::Right, ui::TextVAlign::Middle, ui::TextDirection::RightToLeft}, false, true);
        }
    };
    ui::Window window(makeOptions());
    auto& captions = window.content().emplaceChild<Captions>();
    captions.setGeometry({0, 0, kWidth, kHeight});
    char* disabled = nullptr;
    std::size_t len = 0;
    REQUIRE(_dupenv_s(&disabled, &len, "AURORA_NO_PAINT_CACHES") == 0);
    const bool enabled = !disabled;
    std::free(disabled);

    // Two pages of 200 short labels should fit on the first replay,
    // without first having to miss and expand the budget.
    REQUIRE(!window.renderToImage(1).isNull());
    const auto cold = ui::detail::rasterCacheHits();
    REQUIRE(!window.renderToImage(1).isNull());
    CHECK_EQ(ui::detail::rasterCacheHits() - cold, enabled ? 401U : 0U);

    captions.count = 480;
    for (float scale : {1.f, 1.5f, 1.75f}) {
        app->setTheme(ui::Theme::light());
        captions.first = 1000;
        const auto initial = window.renderToImage(scale).copyRgbPixels();
        REQUIRE(initial.has_value());
        for (int offset : {2000, 3000, 4000, 1000, 1000}) {
            captions.first = offset;
            REQUIRE(!window.renderToImage(scale).isNull());
        }
        const auto hits = ui::detail::rasterCacheHits();
        const auto warm = window.renderToImage(scale).copyRgbPixels();
        REQUIRE(warm.has_value());
        CHECK(*warm == *initial);
        CHECK_EQ(ui::detail::rasterCacheHits() - hits, enabled ? 481U : 0U);
        app->setTheme(ui::Theme::dark());
        const auto dark = window.renderToImage(scale).copyRgbPixels();
        REQUIRE(dark.has_value());
        CHECK(*dark != *initial);
        app->setTheme(ui::Theme::light());
        const auto restored = window.renderToImage(scale).copyRgbPixels();
        REQUIRE(restored.has_value());
        CHECK(*restored == *initial);
    }
}
