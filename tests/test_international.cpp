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

TEST_CASE("international.p22.directwrite_geometry_and_fallback") {
    ui::TextLayout layout("ABC مرحبا 👍🏽 Z", ui::Font("Aurora_Absent_22", 22), 600);
    REQUIRE(layout.valid());
    CHECK(layout.systemFallback());
    CHECK(!layout.family().empty());
    CHECK(layout.family() != "Aurora_Absent_22");
    CHECK(layout.size().width > 90);
    const auto first = layout.caretRect(4);
    const auto second = layout.caretRect(5);
    CHECK(first.x > second.x);
    CHECK(layout.hitTest({second.x - 0.25f, second.y + 4}) == 5);
    CHECK(layout.selectionRects(0, 6).size() >= 2);
    CHECK(layout.caretRect(11).x == layout.caretRect(10).x);
    ui::TextLayout wrapped("one two three four five", ui::Font::systemUi(20), 74,
                           ui::TextDirection::Auto, true);
    REQUIRE(wrapped.valid());
    CHECK(wrapped.caretRect(15).y > wrapped.caretRect(0).y);
    CHECK(wrapped.size().height > layout.size().height);
}

TEST_CASE("international.p22.mixed_editor_click_and_preedit_geometry") {
    ui::Window window(ui::WindowOptions{});
    auto& area = window.content().emplaceChild<ui::TextArea>("abc مرحبا");
    area.setGeometry({20, 20, 450, 125});
    area.setFocus();
    area.setCursorPosition(0, 5);
    const auto caret = area.caretRect();
    area.setCursorPosition(0, 6);
    CHECK(area.caretRect().x < caret.x);
    window.dispatchMousePress({caret.x - 0.2f, caret.y + 2});
    window.dispatchMouseRelease({caret.x - 0.2f, caret.y + 2});
    CHECK(area.cursorColumn() == 5);
    window.dispatchKeyPress(ui::Key::Left);
    CHECK(area.cursorColumn() == 6);
    window.dispatchKeyPress(ui::Key::Right);
    CHECK(area.cursorColumn() == 5);
    area.setCursorPosition(0, 0);
    const auto origin = area.caretRect();
    window.dispatchComposition("abcd", 3);
    CHECK(area.caretRect().x > origin.x + 7);
    window.dispatchComposition("", 0);
    CHECK_NEAR(area.caretRect().x, origin.x, 0.5f);
    auto& rich = window.content().emplaceChild<ui::RichTextEditor>();
    rich.setGeometry({15, 160, 420, 200});
    rich.setParagraphs({{.runs = {{.text = "Hello"}}, .format = {.indent = 45}}});
    rich.setFocus();
    REQUIRE(!window.renderToImage().isNull());
    CHECK(rich.caretRect().x > 60);
    const float original = rich.caretRect().x;
    window.dispatchComposition("abcd", 2);
    REQUIRE(!window.renderToImage().isNull());
    CHECK(rich.caretRect().x > original + 4);
}

TEST_CASE("international.p22.draw_layout_and_snap_all_utf_units") {
    ui::TextBox box("ab👩‍💻z");
    for (int i = 2; i < 7; ++i) {
        box.setCaretPosition(i);
        CHECK_EQ(box.selectionStartIndex(), 2);
    }
    ui::RichTextEditor rich;
    rich.setRuns({{.text = "ab👩‍💻z"}});
    for (int i = 2; i < 13; ++i) {
        rich.setSelectionRange(i, i);
        CHECK_EQ(rich.selectionStart(), 2);
    }
    class Shaped final : public ui::Widget {
    public:
        bool drawn = false;
        void paintEvent(ui::PaintEvent& event) override {
            auto& p = event.painter();
            p.fillRect(rect(), {255, 255, 255});
            const std::array spans{ui::TextStyleRange{0, 3, true, false, ui::Color{255, 0, 0}}};
            ui::TextLayout layout("ABC مرحبا", ui::Font::systemUi(26), 300,
                                  ui::TextDirection::Auto, false, ui::TextHAlign::Left, spans);
            drawn = p.drawLayout({4, 4}, layout, {0, 0, 0});
        }
    };
    ui::Window window(ui::WindowOptions{});
    auto& widget = window.content().emplaceChild<Shaped>();
    widget.setGeometry({20, 20, 310, 64});
    auto frame = window.renderToImage(1);
    REQUIRE(!frame.isNull());
    CHECK(widget.drawn);
    int red = 0, black = 0;
    for (int y = 21; y < 82; ++y) {
        for (int x = 21; x < 325; ++x) {
            const auto c = frame.pixelAt(x, y);
            if (c.r > 180 && c.g < 90 && c.b < 90) ++red;
            if (c.r < 100 && c.g < 100 && c.b < 100) ++black;
        }
    }
    CHECK(red > 20);
    CHECK(black > 20);
}

TEST_CASE("international.p22.visual_navigation_and_search") {
    ui::Window window(ui::WindowOptions{});
    auto& box = window.content().emplaceChild<ui::TextBox>("ab مرحبا");
    box.setFocus();
    box.setCaretPosition(4);
    window.dispatchKeyPress(ui::Key::Left, ui::Modifier::Shift);
    CHECK(box.selectionStartIndex() == 4);
    CHECK(box.selectionEndIndex() == 5);
    auto& rich = window.content().emplaceChild<ui::RichTextEditor>();
    rich.setGeometry({0, 50, 360, 100});
    rich.setRuns({{.text = "ab مرحبا"}});
    rich.setSelectionRange(5, 5);
    rich.setFocus();
    window.dispatchKeyPress(ui::Key::Left);
    CHECK(rich.selectionStart() == 7 && !rich.hasSelection());
    rich.setRuns({{.text = "e\u0301"}});
    CHECK(!rich.findText("e"));
    CHECK(rich.findText("e\u0301"));
}
