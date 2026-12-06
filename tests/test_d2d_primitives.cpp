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

