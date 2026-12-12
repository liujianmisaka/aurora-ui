#include <cstdio>
import std;
import aurora;
#include "aurora_test.inc"

namespace {
namespace ui = aurora;

TEST_CASE("international.p22.graphemes_across_editors") {
    ui::Window window(ui::WindowOptions{});
    auto& box = window.content().emplaceChild<ui::TextBox>();
    auto& area = window.content().emplaceChild<ui::TextArea>();
    auto& rich = window.content().emplaceChild<ui::RichTextEditor>();
    box.setGeometry({0, 0, 500, 40});
    area.setGeometry({0, 45, 500, 120});
    rich.setGeometry({0, 180, 500, 120});
    for (const std::string cluster : {"e\u0301", "👍🏽", "🇨🇦", "👩‍💻", "👨‍👩‍👧‍👦", "1️⃣", "한", "각"}) {
        const auto text = "A" + cluster + "B";
        const int end = 1 + static_cast<int>(ui::utf8ToWide(cluster).size());
        box.setText(text);
        box.setFocus();
        box.setCaretPosition(1);
        window.dispatchKeyPress(ui::Key::Right);
        CHECK(box.selectionStartIndex() == end);
        window.dispatchKeyPress(ui::Key::Backspace);
        CHECK(box.text() == "AB");
        area.setText(text);
        area.setFocus();
        area.setCursorPosition(0, end);
        window.dispatchKeyPress(ui::Key::Left);
        CHECK(area.cursorColumn() == 1);
        window.dispatchKeyPress(ui::Key::Delete);
        CHECK(area.text() == "AB");
        rich.setRuns({{.text = text}});
        rich.setFocus();
        rich.setSelectionRange(1, 1);
        window.dispatchKeyPress(ui::Key::Delete);
        CHECK(rich.text() == "AB");
    }
    box.setText("x👩‍💻y");
    box.setMaxLength(4);
    CHECK(box.text() == "x");
    rich.setRuns({{.text = "Ae"}, {.text = "\u0301B", .bold = true}});
    rich.setSelectionRange(4, 4);
    rich.backspace();
    CHECK(rich.text() == "AB");
}

TEST_CASE("international.p22.composition_cursor_cancel_and_commit") {
    ui::Window window(ui::WindowOptions{});
    auto& box = window.content().emplaceChild<ui::TextBox>("A");
    auto& rich = window.content().emplaceChild<ui::RichTextEditor>();
    box.setGeometry({5, 5, 360, 42});
    rich.setGeometry({5, 55, 360, 100});
    box.setFocus();
    window.dispatchComposition("👩‍💻中", 2);
    CHECK(box.compositionCursor() == 0);
    CHECK(box.text() == "A");
    window.dispatchTextInput("中");
    CHECK(!box.isComposing());
    CHECK(box.text() == "A中");
    rich.setFocus();
    window.dispatchComposition("拼音", 1);
    CHECK(rich.isComposing());
    box.setFocus();
    CHECK(!rich.isComposing());
    CHECK(rich.text().empty());
}
}  // namespace

TEST_CASE("international.p22.byte_offsets_and_paragraph_history") {
    CHECK(ui::graphemeBoundaries("A👩‍💻B") == std::vector<int>({0, 1, 12, 13}));
    CHECK(ui::graphemeBoundaries("") == std::vector<int>({0}));
    ui::RichTextEditor editor;
    editor.setParagraphs({
        {.runs = {{.text = "One", .bold = true}}, .format = {.list = ui::ListStyle::Numbered}},
        {.runs = {{.text = "Two", .italic = true}}, .format = {.indent = 24}},
    });
    CHECK(editor.text() == "One\nTwo");
    editor.setSelectionRange(2, 5);
    editor.insertText("👩‍💻");
    CHECK(editor.text() == "On👩‍💻wo");
    CHECK(editor.paragraphs().size() == 1);
    CHECK(editor.runs().front().bold && editor.runs().back().italic);
    CHECK(editor.undo());
    CHECK(editor.selectedText() == "e\nT");
    REQUIRE(editor.paragraphs().size() == 2);
    CHECK(editor.paragraphs()[1].format.indent == 24);
    CHECK(editor.redo());
    editor.setSelectionRange(6, 6);
    CHECK(editor.selectionStart() == 2);
    editor.insertText("\n");
    REQUIRE(editor.paragraphs().size() == 2);
    CHECK(editor.paragraphs()[1].format.list == ui::ListStyle::Numbered);
    CHECK(editor.replaceAll("wo", "tail") == 1);
    CHECK(editor.runs().front().bold);
    CHECK(editor.runs().back().italic);
    editor.selectAll();
    editor.setSelectionBold(true);
    CHECK(editor.undo());
    CHECK(!editor.runs().back().bold);
    editor.backspace();
    CHECK(editor.text().empty());
    CHECK(!editor.canRedo());
    CHECK(editor.undo());
    CHECK(editor.text() == "On\n👩‍💻tail");
}
