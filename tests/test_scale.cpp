#include <cstdio>

import std;
import aurora;

#include "aurora_test.inc"

namespace {
namespace ui = aurora;

ui::WindowOptions makeOptions() {
    return ui::WindowOptions{
        .title = "Aurora UI scale test",
        .size = {800.0f, 600.0f},
        .minimumSize = {320.0f, 240.0f},
        .resizable = false,
        .centered = false,
        .startMaximized = false,
        .darkTitleBar = false,
        .frame = ui::WindowFrame::Standard,
        .topMost = false,
        .toolWindow = true,
    };
}

}  // namespace

TEST_CASE("scale.large_widget_tree") {
    ui::Window window(makeOptions());
    auto& root = window.content();
    for (int index = 0; index < 1200; ++index) {
        auto& panel = root.emplaceChild<ui::Panel>();
        panel.setGeometry({static_cast<float>(index % 40) * 20.0f,
                           static_cast<float>((index / 40) % 30) * 20.0f, 18.0f, 18.0f});
    }
    CHECK_EQ(root.childCount(), 1200);
    const ui::Image image = window.renderToImage(1.0f);
    REQUIRE(!image.isNull());
    CHECK_EQ(image.size().width, 800.0f);
}
