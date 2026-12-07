#include <cstdio>

import std;
import aurora;

#include "aurora_test.inc"

namespace {

namespace ui = aurora;

ui::WindowOptions makeOptions() {
    return ui::WindowOptions{
        .title = "Aurora UI style test",
        .size = {320.0f, 200.0f},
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

}  // namespace

TEST_CASE("style.sheet_resolution_and_widget_override") {
    ui::StyleSheet sheet;
    sheet.addRule("Button", ui::StyleState::Normal,
                  ui::StyleProperties{.background = ui::Color::fromRgb(200, 20, 20),
                                      .text = ui::Color::fromRgb(255, 255, 255),
                                      .radius = 2.0f});
    sheet.addRule("Button", ui::StyleState::Hover,
                  ui::StyleProperties{.background = ui::Color::fromRgb(220, 40, 40)});
    sheet.addRule("*", ui::StyleState::Normal,
                  ui::StyleProperties{.border = ui::Color::fromRgb(1, 2, 3)});
    CHECK_EQ(sheet.ruleCount(), 3u);

    const ui::StyleProperties normal = sheet.resolve("Button", ui::StyleState::Normal);
    CHECK(normal.background.has_value());
    CHECK(normal.text.has_value());
    CHECK(normal.border.has_value());
    const ui::StyleProperties hover = sheet.resolve("Button", ui::StyleState::Hover);
    CHECK(hover.background.has_value());

    ui::setGlobalStyleSheet(sheet);
    ui::Window window(makeOptions());
    auto& button = window.content().emplaceChild<ui::Button>("Styled");
    button.setGeometry({10.0f, 10.0f, 120.0f, 40.0f});
    const ui::Image image = window.renderToImage(1.0f);
    REQUIRE(!image.isNull());
    CHECK_EQ(image.pixelAt(30, 30), ui::Color::fromRgb(200, 20, 20));

    button.setStyle(ui::StyleProperties{.background = ui::Color::fromRgb(20, 80, 200)});
    const ui::Image overridden = window.renderToImage(1.0f);
    CHECK_EQ(overridden.pixelAt(30, 30), ui::Color::fromRgb(20, 80, 200));
    button.clearStyle();
    ui::clearGlobalStyleSheet();
}

TEST_CASE("style.parse_resource_text") {
    ui::StyleSheet sheet;
    const ui::Status status = sheet.loadFromString(
        "Button { background: #2563EB; text: #FFFFFF; radius: 6; }\n"
        "Button:hover { background: #1D4ED8; }\n");
    CHECK(status.has_value());
    CHECK_EQ(sheet.ruleCount(), 2u);
    const ui::StyleProperties normal = sheet.resolve("Button", ui::StyleState::Normal);
    CHECK(normal.background.has_value());
    CHECK(normal.text.has_value());
    CHECK_NEAR(normal.radius.value_or(0.0f), 6.0f, 1.0e-6f);
    const ui::StyleProperties hover = sheet.resolve("Button", ui::StyleState::Hover);
    CHECK(hover.background.has_value());

    ui::StyleSheet invalid;
    CHECK(!invalid.loadFromString("Button { background: nope; }").has_value());
}

TEST_CASE("style.load_resource_file") {
    const auto path = std::filesystem::temp_directory_path() / "aurora-style-test.aurora";
    std::error_code error;
    std::filesystem::remove(path, error);
    {
        std::ofstream stream(path, std::ios::binary | std::ios::trunc);
        stream << "Label { text: #112233; }\n";
        stream.flush();
    }
    REQUIRE(std::filesystem::exists(path));
    const ui::Result<ui::StyleSheet> loaded = ui::loadStyleSheetFromFile(path);
    CHECK(loaded.has_value());
    if (loaded) {
        const ui::StyleProperties props = loaded->resolve("Label", ui::StyleState::Normal);
        CHECK(props.text.has_value());
    }
    std::filesystem::remove(path, error);
}




