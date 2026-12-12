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


TEST_CASE("text_area.undo_redo") {
    ui::Window window(makeOptions());
    auto& area = window.content().emplaceChild<ui::TextArea>();
    area.setGeometry({20.0f, 20.0f, 360.0f, 180.0f});
    area.setFocus();
    window.dispatchTextInput("abc");
    CHECK_EQ(area.text(), std::string("abc"));
    CHECK(area.canUndo());
    area.undo();
    CHECK_EQ(area.text(), std::string());
    CHECK(area.canRedo());
    area.redo();
    CHECK_EQ(area.text(), std::string("abc"));
}

TEST_CASE("text_area.grapheme_navigation") {
    ui::Window window(makeOptions());
    auto& area = window.content().emplaceChild<ui::TextArea>();
    area.setGeometry({20.0f, 20.0f, 360.0f, 180.0f});
    const std::string emoji = "\xF0\x9F\x98\x80";
    area.setText(emoji);
    area.setFocus();
    area.setCursorPosition(0, 2);
    window.dispatchKeyPress(ui::Key::Left);
    CHECK_EQ(area.cursorColumn(), 0);
    window.dispatchKeyPress(ui::Key::Right);
    CHECK_EQ(area.cursorColumn(), 2);
    window.dispatchKeyPress(ui::Key::Backspace);
    CHECK_EQ(area.text(), std::string());
}

TEST_CASE("text_area.rtl_direction") {
    ui::Window window(makeOptions());
    auto& area = window.content().emplaceChild<ui::TextArea>();
    area.setGeometry({20.0f, 20.0f, 360.0f, 120.0f});
    area.setText("\xD7\xA9\xD7\x9C\xD7\x95\xD7\x9D");
    area.setTextDirection(ui::TextDirection::RightToLeft);
    CHECK(area.textDirection() == ui::TextDirection::RightToLeft);
    area.setFocus();
    area.setCursorPosition(0, 4);
    const ui::Rect caret = area.caretRect();
    CHECK(caret.x > area.boundsInWindow().x + area.boundsInWindow().width * 0.5f);
    const ui::Image image = window.renderToImage(1.0f);
    REQUIRE(!image.isNull());
}

TEST_CASE("text_area.find_and_replace") {
    ui::Window window(makeOptions());
    auto& area = window.content().emplaceChild<ui::TextArea>("alpha beta\nGamma beta");
    area.setGeometry({20.0f, 20.0f, 360.0f, 160.0f});
    CHECK(area.findText("beta"));
    CHECK_EQ(area.cursorLine(), 0);
    CHECK_EQ(area.cursorColumn(), 6);
    CHECK(area.findText("gamma"));
    CHECK_EQ(area.cursorLine(), 1);
    CHECK_EQ(area.cursorColumn(), 0);
    CHECK(!area.findText("missing"));
    CHECK_EQ(area.replaceAll("beta", "B"), 2);
    CHECK_EQ(area.text(), std::string("alpha B\nGamma B"));
    CHECK_EQ(area.replaceAll("beta", "B"), 0);
    area.undo();
    CHECK_EQ(area.text(), std::string("alpha beta\nGamma beta"));
}

TEST_CASE("text_area.auto_rtl_direction") {
    ui::Window window(makeOptions());
    auto& area = window.content().emplaceChild<ui::TextArea>();
    area.setGeometry({20.0f, 20.0f, 300.0f, 100.0f});
    area.setText("\xD9\x85\xD8\xB1\xD8\xAD\xD8\xA8\xD8\xA7");
    area.setFocus();
    CHECK(area.textDirection() == ui::TextDirection::Auto);
    const ui::Rect caret = area.caretRect();
    CHECK(caret.x > 150.0f);
    REQUIRE(!window.renderToImage(1.0f).isNull());
}

TEST_CASE("text_area.p18.replace_newlines_as_one_edit") {
    for (const auto* separator : {"\n", "\r\n"}) {
        ui::TextArea area("a,b\nc,d");
        CHECK_EQ(area.replaceAll(",", separator), 2);
        CHECK_EQ(area.text(), std::string("a\nb\nc\nd"));
        CHECK_EQ(area.lineCount(), 4);
        area.setCursorPosition(3, 1);
        CHECK_EQ(area.cursorLine(), 3);
        area.undo();
        CHECK_EQ(area.text(), std::string("a,b\nc,d"));
        CHECK(!area.canUndo());
        area.redo();
        CHECK_EQ(area.lineCount(), 4);
    }
}

TEST_CASE("text_area.p18.cluster_navigation_deletion_and_mouse") {
    ui::Window window(makeOptions());
    auto& area = window.content().emplaceChild<ui::TextArea>();
    area.setGeometry({0, 0, 320, 140});
    area.setFocus();
    for (const std::string cluster : {"e\xcc\x81", "e\xcc\x81\xcc\x80",
                                      "\xf0\x9f\x98\x80", "\xf0\x9f\x98\x80\xcc\x81"}) {
        const int end = static_cast<int>(ui::utf8ToWide(cluster).size());
        area.setText(cluster + "!");
        area.setCursorPosition(0, end);
        window.dispatchKeyPress(ui::Key::Left);
        CHECK_EQ(area.cursorColumn(), 0);
        window.dispatchKeyPress(ui::Key::Right);
        CHECK_EQ(area.cursorColumn(), end);
        window.dispatchKeyPress(ui::Key::Backspace);
        CHECK_EQ(area.text(), std::string("!"));
        area.undo();
        area.setCursorPosition(0, 0);
        window.dispatchKeyPress(ui::Key::Delete);
        CHECK_EQ(area.text(), std::string("!"));
        area.setText(cluster);
        for (int x = 6; x <= 44; x += 2) {
            const ui::Point at{static_cast<float>(x), 15};
            window.dispatchMousePress(at);
            window.dispatchMouseRelease(at);
            CHECK(area.cursorColumn() == 0 || area.cursorColumn() == end);
        }
    }
}
