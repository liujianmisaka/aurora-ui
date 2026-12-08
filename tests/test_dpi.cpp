#include <cstdio>

import std;
import aurora;

#include "aurora_test.inc"

// High-DPI rendering regression tests.
//
// These tests lock the Painter::translate() matrix-order fix: widget positions
// are DIP coordinates that must be translated in DIP space *before* the global
// DPI scale is applied. If translate() is appended in device pixel space, child
// widgets drift at render scales != 1.0; the pixel bounding box of a 100x50 DIP
// block then no longer scales with the image.
//
// The block bounds are measured from the rendered image by scanning a row and a
// column through its middle and allowing +/-2 pixels for antialiased edges.



namespace {

namespace ui = aurora;

constexpr float kWindowWidth = 320.0f;
constexpr float kWindowHeight = 240.0f;
constexpr ui::Color kRed{255, 0, 0, 255};

ui::WindowOptions makeOptions() {
    return ui::WindowOptions{
        .title = "Aurora UI high-DPI test window",
        .size = {kWindowWidth, kWindowHeight},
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

// Fills its whole local rectangle with opaque red so the exact device-pixel
// extent can be measured from the rendered image.
class RedBlockWidget : public ui::Widget {
public:
    RedBlockWidget() : ui::Widget("RedBlockWidget") {}

    void paintEvent(ui::PaintEvent& event) override { event.painter().fillRect(rect(), kRed); }
};

struct PixelSpan {
    int first = -1;
    int last = -1;
};

[[nodiscard]] bool isRed(const ui::Color& color) {
    return color.a >= 250 && color.r >= 250 && color.g <= 8 && color.b <= 8;
}

// First/last red pixel of a horizontal scan line restricted to [x_begin, x_end).
[[nodiscard]] PixelSpan scanRow(const ui::Image& image, int y, int x_begin, int x_end) {
    PixelSpan span;
    for (int x = x_begin; x < x_end; ++x) {
        if (isRed(image.pixelAt(x, y))) {
            if (span.first < 0) {
                span.first = x;
            }
            span.last = x;
        }
    }
    return span;
}

// First/last red pixel of a vertical scan line restricted to [y_begin, y_end).
[[nodiscard]] PixelSpan scanColumn(const ui::Image& image, int x, int y_begin, int y_end) {
    PixelSpan span;
    for (int y = y_begin; y < y_end; ++y) {
        if (isRed(image.pixelAt(x, y))) {
            if (span.first < 0) {
                span.first = y;
            }
            span.last = y;
        }
    }
    return span;
}

// Asserts that the red block occupies the given DIP rectangle scaled by
// `scale`, allowing 2 device pixels of antialiasing tolerance on every edge.
void checkScaledBlock(const ui::Image& image, const ui::Window& window, float scale, ui::Rect block_in_window) {
    const int pixel_width = aurora::roundToInt(image.size().width);
    const int pixel_height = aurora::roundToInt(image.size().height);
    CHECK_EQ(pixel_width, aurora::roundToInt(window.size().width * scale));
    CHECK_EQ(pixel_height, aurora::roundToInt(window.size().height * scale));

    // Scan through the middle of the expected block (always inside it, even
    // after rounding of the edges).
    const float center_x_dip = block_in_window.x + block_in_window.width * 0.5f;
    const float center_y_dip = block_in_window.y + block_in_window.height * 0.5f;
    const int center_x = aurora::roundToInt(center_x_dip * scale);
    const int center_y = aurora::roundToInt(center_y_dip * scale);
    REQUIRE(center_x >= 0);
    REQUIRE(center_y >= 0);
    REQUIRE(center_x < pixel_width);
    REQUIRE(center_y < pixel_height);

    const PixelSpan horizontal = scanRow(image, center_y, 0, pixel_width);
    const PixelSpan vertical = scanColumn(image, center_x, 0, pixel_height);
    REQUIRE(horizontal.first >= 0);
    REQUIRE(vertical.first >= 0);

    // left/right/top/bottom edges in device pixels (right/bottom exclusive).
    CHECK_NEAR(static_cast<float>(horizontal.first), block_in_window.x * scale, 2.0f);
    CHECK_NEAR(static_cast<float>(horizontal.last + 1), block_in_window.right() * scale, 2.0f);
    CHECK_NEAR(static_cast<float>(vertical.first), block_in_window.y * scale, 2.0f);
    CHECK_NEAR(static_cast<float>(vertical.last + 1), block_in_window.bottom() * scale, 2.0f);
}

}  // namespace

TEST_CASE("dpi.child_geometry_scales_with_render_scale") {
    ui::Window window(makeOptions());
    auto& block = window.content().emplaceChild<RedBlockWidget>();
    block.setGeometry({100.0f, 50.0f, 100.0f, 50.0f});
    CHECK_EQ(block.mapToWindow(ui::Point{}), ui::Point(100.0f, 50.0f));

    for (const float scale : {1.0f, 1.5f, 1.75f}) {
        const ui::Image image = window.renderToImage(scale);
        REQUIRE(!image.isNull());
        checkScaledBlock(image, window, scale, ui::Rect{100.0f, 50.0f, 100.0f, 50.0f});
    }
}

TEST_CASE("dpi.nested_panels_offsets_add_up") {
    ui::Window window(makeOptions());
    auto& outer = window.content().emplaceChild<ui::Panel>();
    outer.setGeometry({20.0f, 10.0f, 280.0f, 200.0f});
    auto& inner = outer.emplaceChild<ui::Panel>();
    inner.setGeometry({30.0f, 20.0f, 200.0f, 150.0f});
    auto& block = inner.emplaceChild<RedBlockWidget>();
    block.setGeometry({100.0f, 50.0f, 100.0f, 50.0f});

    // Two nesting levels: 20 + 30 + 100 and 10 + 20 + 50.
    CHECK_EQ(block.mapToWindow(ui::Point{}), ui::Point(150.0f, 80.0f));

    for (const float scale : {1.0f, 1.5f, 1.75f}) {
        const ui::Image image = window.renderToImage(scale);
        REQUIRE(!image.isNull());
        checkScaledBlock(image, window, scale, ui::Rect{150.0f, 80.0f, 100.0f, 50.0f});
    }
}

TEST_CASE("dpi.render_scale_matrix") {
    ui::Window window(makeOptions());
    auto& block = window.content().emplaceChild<RedBlockWidget>();
    block.setGeometry({40.0f, 30.0f, 100.0f, 50.0f});
    for (float scale : {1.0f, 1.25f, 1.5f, 2.0f}) {
        const ui::Image image = window.renderToImage(scale);
        REQUIRE(!image.isNull());
        CHECK_EQ(static_cast<int>(image.size().width), static_cast<int>(std::lround(320.0f * scale)));
        CHECK_EQ(static_cast<int>(image.size().height), static_cast<int>(std::lround(240.0f * scale)));
        const PixelSpan row = scanRow(image, static_cast<int>(std::lround(55.0f * scale)),
                                      0, static_cast<int>(image.size().width));
        CHECK(row.first >= 0);
        CHECK(std::abs(row.first - static_cast<int>(std::lround(40.0f * scale))) <= 3);
        CHECK(std::abs(row.last - static_cast<int>(std::lround(140.0f * scale))) <= 3);
    }
}
