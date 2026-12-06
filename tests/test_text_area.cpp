#include <cstdio>

import std;
import aurora;

#include "aurora_test.inc"

namespace {

namespace ui = aurora;

ui::WindowOptions makeOptions() {
    return ui::WindowOptions{
        .title = "Aurora UI text area test",
        .size = {480.0f, 320.0f},
        .minimumSize = {240.0f, 160.0f},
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

TEST_CASE("text_area.multiline_editing_and_navigation") {
    ui::Window window(makeOptions());
    auto& area = window.content().emplaceChild<ui::TextArea>("hello\nworld");
    area.setGeometry({20.0f, 20.0f, 360.0f, 180.0f});

    CHECK_EQ(area.lineCount(), 2);
    CHECK_EQ(area.text(), std::string("hello\nworld"));
    CHECK_EQ(area.cursorLine(), 0);
    CHECK_EQ(area.cursorColumn(), 0);

    area.setFocus();
    window.dispatchTextInput("A");
    CHECK_EQ(area.text(), std::string("Ahello\nworld"));
    CHECK_EQ(area.cursorColumn(), 1);

    window.dispatchKeyPress(ui::Key::End);
    CHECK_EQ(area.cursorColumn(), 6);
    window.dispatchKeyPress(ui::Key::Enter);
    CHECK_EQ(area.lineCount(), 3);
    CHECK_EQ(area.cursorLine(), 1);
    CHECK_EQ(area.cursorColumn(), 0);
    CHECK_EQ(area.text(), std::string("Ahello\n\nworld"));

    window.dispatchTextInput("X");
    CHECK_EQ(area.text(), std::string("Ahello\nX\nworld"));

    window.dispatchKeyPress(ui::Key::Backspace);
    CHECK_EQ(area.text(), std::string("Ahello\n\nworld"));
    window.dispatchKeyPress(ui::Key::Backspace);
    CHECK_EQ(area.lineCount(), 2);
    CHECK_EQ(area.cursorLine(), 0);
    CHECK_EQ(area.cursorColumn(), 6);

    area.setCursorPosition(1, 2);
    CHECK_EQ(area.cursorLine(), 1);
    CHECK_EQ(area.cursorColumn(), 2);
    area.setCursorPosition(99, 99);
    CHECK_EQ(area.cursorLine(), 1);
    CHECK_EQ(area.cursorColumn(), 5);

    const ui::Image image = window.renderToImage(1.0f);
    REQUIRE(!image.isNull());
}

TEST_CASE("text_area.read_only_blocks_edits") {
    ui::Window window(makeOptions());
    auto& area = window.content().emplaceChild<ui::TextArea>("locked");
    area.setGeometry({20.0f, 20.0f, 300.0f, 120.0f});
    area.setReadOnly(true);
    area.setFocus();
    window.dispatchTextInput("x");
    window.dispatchKeyPress(ui::Key::Enter);
    CHECK_EQ(area.text(), std::string("locked"));
    CHECK_EQ(area.lineCount(), 1);
}

