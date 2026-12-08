#include <cstdio>

import std;
import aurora;

#include "aurora_test.inc"

// Exercises the batched Direct2D primitive paths that the gallery does not
// necessarily hit: gradient, path geometry and image upload.

namespace {

namespace ui = aurora;

ui::WindowOptions makeOptions() {
    return ui::WindowOptions{
        .title = "Aurora UI D2D primitives",
        .size = {320.0f, 240.0f},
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

class PrimitiveWidget final : public ui::Widget {
public:
    PrimitiveWidget() : Widget("PrimitiveWidget") {}

    [[nodiscard]] ui::Size sizeHint() const override { return {320.0f, 240.0f}; }

    void paintEvent(ui::PaintEvent& event) override {
        ui::Painter& painter = event.painter();
        painter.fillLinearGradient(rect(), ui::Color::fromHex("#FF0000").value_or(ui::Color{}),
                                   ui::Color::fromHex("#0000FF").value_or(ui::Color{}),
                                   ui::Orientation::Horizontal);
        ui::Path path;
        path.moveTo({20.0f, 20.0f});
        path.lineTo({180.0f, 40.0f});
        path.lineTo({100.0f, 180.0f});
        path.close();
        painter.fillPath(path, ui::Color::fromHex("#22AA66").value_or(ui::Color{}));
        painter.drawPath(path, ui::Color::fromHex("#101010").value_or(ui::Color{}), 2.0f);
        ui::Image image = ui::Image::create(8, 8);
        painter.drawImage({200.0f, 120.0f, 48.0f, 48.0f}, image);
    }
};

}  // namespace

TEST_CASE("d2d.gradient_path_image") {
    ui::WindowOptions options = makeOptions();
    options.direct2d_text = true;
    ui::Window window(options);
    auto& widget = window.content().emplaceChild<PrimitiveWidget>();
    widget.setGeometry({0.0f, 0.0f, 320.0f, 240.0f});
    const ui::Image image = window.renderToImage(1.0f);
    CHECK(!image.isNull());
    CHECK(image.size().width > 0);
    CHECK(image.size().height > 0);
    const ui::Color left = image.pixelAt(4, 4);
    const ui::Color right = image.pixelAt(static_cast<int>(image.size().width) - 4, 4);
    CHECK(left.r > left.b);
    CHECK(right.b > right.r);
    const ui::Color inside = image.pixelAt(100, 85);
    CHECK(inside.g > inside.r);

    ui::Image partial = ui::Image::create(320, 240);
    const ui::Status status =
        window.renderInto(partial, ui::Rect{0.0f, 0.0f, 160.0f, 120.0f}, 1.0f);
    CHECK(status.has_value());
    CHECK(partial.pixelAt(80, 60).a > 0);
}


TEST_CASE("d2d.offscreen_compositor_target") {
    aurora::D2DRenderer renderer;
    REQUIRE(renderer.beginOffscreen({100.0f, 80.0f}));
    renderer.clear(aurora::Color::fromRgb(255, 255, 255));
    renderer.fillRect({10.0f, 10.0f, 40.0f, 30.0f}, aurora::Color::fromRgb(255, 0, 0));
    renderer.drawRect({0.0f, 0.0f, 100.0f, 80.0f}, aurora::Color::fromRgb(0, 0, 0), 2.0f);
    renderer.end();
    const aurora::Image image = renderer.toImage();
    REQUIRE(!image.isNull());
    CHECK_EQ(image.size().width, 100.0f);
    CHECK_EQ(image.size().height, 80.0f);
    CHECK_EQ(image.pixelAt(20, 20), aurora::Color::fromRgb(255, 0, 0));
    CHECK_EQ(image.pixelAt(80, 60), aurora::Color::fromRgb(255, 255, 255));
}

namespace {

class D2DTestWidget final : public aurora::Widget {
public:
    D2DTestWidget() : Widget("D2DTestWidget") {}
    void paintD2D(aurora::D2DRenderer& renderer, aurora::Rect bounds) override {
        renderer.fillRect(bounds, aurora::Color::fromRgb(255, 0, 0));
    }
};

}  // namespace

TEST_CASE("d2d.widget_paint_layer") {
    aurora::WindowOptions options{
        .title = "D2D widget", .size = {320.0f, 160.0f},
        .minimumSize = {160.0f, 80.0f}, .resizable = false, .centered = false,
        .startMaximized = false, .darkTitleBar = false,
        .frame = aurora::WindowFrame::Standard, .topMost = false, .toolWindow = true,
    };
    options.d2d_widgets = true;
    aurora::Window window(options);
    auto& widget = window.content().emplaceChild<D2DTestWidget>();
    widget.setGeometry({20.0f, 20.0f, 100.0f, 50.0f});
    const aurora::Image image = window.renderToImage(1.0f);
    REQUIRE(!image.isNull());
    CHECK_EQ(image.pixelAt(40, 40), aurora::Color::fromRgb(255, 0, 0));
}

TEST_CASE("d2d.effect_graph_gaussian_blur") {
    aurora::D2DCompositor compositor;
    REQUIRE(compositor.begin({64.0f, 64.0f}));
    compositor.clear(aurora::Color::fromRgb(255, 255, 255));
    compositor.fillRect({16.0f, 16.0f, 32.0f, 32.0f}, aurora::Color::fromRgb(255, 0, 0));
    REQUIRE(compositor.applyGaussianBlur(4.0f));
    compositor.end();
    const aurora::Image image = compositor.toImage();
    REQUIRE(!image.isNull());
    CHECK_EQ(image.size().width, 64.0f);
    CHECK_EQ(image.size().height, 64.0f);
    const aurora::Color edge = image.pixelAt(12, 32);
    const aurora::Color center = image.pixelAt(32, 32);
    CHECK(center.r > 200);
    CHECK(edge.r > 200);
    CHECK(edge.g < 250 || edge.b < 250);
}

TEST_CASE("d2d.compositor_draw_image") {
    aurora::D2DRenderer source_renderer;
    REQUIRE(source_renderer.beginOffscreen({16.0f, 16.0f}));
    source_renderer.clear(aurora::Color::fromRgb(0, 0, 255));
    source_renderer.end();
    const aurora::Image source = source_renderer.toImage();
    REQUIRE(!source.isNull());

    aurora::D2DCompositor compositor;
    REQUIRE(compositor.begin({64.0f, 64.0f}));
    compositor.clear(aurora::Color::fromRgb(255, 255, 255));
    compositor.drawImage({16.0f, 16.0f, 32.0f, 32.0f}, source, 1.0f);
    compositor.end();
    const aurora::Image image = compositor.toImage();
    REQUIRE(!image.isNull());
    CHECK_EQ(image.pixelAt(32, 32), aurora::Color::fromRgb(0, 0, 255));
    CHECK_EQ(image.pixelAt(4, 4), aurora::Color::fromRgb(255, 255, 255));
}

TEST_CASE("d2d.rich_text_layout_bidi") {
    aurora::WindowOptions options{
        .title = "D2D rich text", .size = {420.0f, 120.0f},
        .minimumSize = {200.0f, 80.0f}, .resizable = false, .centered = false,
        .startMaximized = false, .darkTitleBar = false,
        .frame = aurora::WindowFrame::Standard, .topMost = false, .toolWindow = true,
    };
    options.d2d_widgets = true;
    aurora::Window window(options);
    auto& label = window.content().emplaceChild<aurora::RichTextLabel>();
    label.setGeometry({20.0f, 20.0f, 380.0f, 40.0f});
    label.appendRun(aurora::TextRun{.text = "\xD9\x85\xD8\xB1\xD8\xAD\xD8\xA8\xD8\xA7 "});
    label.appendRun(aurora::TextRun{.text = "ABC"});
    const aurora::Image image = window.renderToImage(1.0f);
    REQUIRE(!image.isNull());
    int dark = 0;
    for (int y = 20; y < 60; ++y) {
        for (int x = 20; x < 400; ++x) {
            if (image.pixelAt(x, y).r < 128) {
                ++dark;
            }
        }
    }
    CHECK(dark > 0);
}
