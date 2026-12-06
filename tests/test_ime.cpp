#include <cstdio>

import std;
import aurora;

#include "aurora_test.inc"

// IME composition plumbing: the window dispatches composition events to the
// focused TextBox without modifying the committed text until a result arrives.

namespace {

namespace ui = aurora;

constexpr std::string_view kCjkHello = "\xE4\xBD\xA0\xE5\xA5\xBD";  // 你好

ui::WindowOptions makeOptions() {
    return ui::WindowOptions{
        .title = "Aurora UI IME test window",
        .size = {320.0f, 160.0f},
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

TEST_CASE("ime.composition_does_not_modify_committed_text") {
    ui::Window window(makeOptions());
    auto& box = window.content().emplaceChild<ui::TextBox>();
    box.setGeometry({20.0f, 20.0f, 260.0f, 34.0f});
    box.setFocus();
    CHECK(box.hasFocus());

    window.dispatchComposition(kCjkHello, 2);
    CHECK(box.isComposing());
    CHECK_EQ(box.composition(), std::string(kCjkHello));
    CHECK_EQ(box.compositionCursor(), 2);
    CHECK(box.text().empty());

    window.dispatchComposition({}, 0);
    CHECK(!box.isComposing());
    CHECK(box.composition().empty());
    CHECK(box.text().empty());
}

TEST_CASE("ime.caret_rect_tracks_composition") {
    ui::Window window(makeOptions());
    auto& box = window.content().emplaceChild<ui::TextBox>();
    box.setGeometry({20.0f, 20.0f, 260.0f, 34.0f});
    box.setFocus();
    (void)window.renderToImage(1.0f);

    const ui::Rect before = box.caretRect();
    CHECK(before.width > 0.0f);
    CHECK(before.x >= 20.0f);
    window.dispatchComposition(kCjkHello, 2);
    (void)window.renderToImage(1.0f);
    const ui::Rect after = box.caretRect();
    CHECK(after.width > 0.0f);
    CHECK(after.height > 0.0f);
}

TEST_CASE("ime.result_commits_text") {
    ui::Window window(makeOptions());
    auto& box = window.content().emplaceChild<ui::TextBox>();
    box.setGeometry({20.0f, 20.0f, 260.0f, 34.0f});
    box.setFocus();

    window.dispatchComposition(kCjkHello, 2);
    CHECK_EQ(box.text(), std::string());
    window.dispatchComposition({}, 0);
    window.dispatchTextInput(kCjkHello);
    CHECK_EQ(box.text(), std::string(kCjkHello));
}

TEST_CASE("ime.text_area_composition_and_caret") {
    ui::Window window(makeOptions());
    auto& area = window.content().emplaceChild<ui::TextArea>("line");
    area.setGeometry({20.0f, 20.0f, 260.0f, 100.0f});
    area.setFocus();
    window.dispatchComposition(kCjkHello, 2);
    CHECK(area.isComposing());
    CHECK_EQ(area.composition(), std::string(kCjkHello));
    CHECK_EQ(area.compositionCursor(), 2);
    CHECK_EQ(area.text(), std::string("line"));
    const ui::Rect caret = area.caretRect();
    CHECK(caret.width > 0.0f);
    CHECK(caret.height > 0.0f);
    (void)window.renderToImage(1.0f);
    window.dispatchComposition({}, 0);
    CHECK(!area.isComposing());
    window.dispatchTextInput(kCjkHello);
    CHECK_EQ(area.text(), std::string("\xE4\xBD\xA0\xE5\xA5\xBDline"));
}
