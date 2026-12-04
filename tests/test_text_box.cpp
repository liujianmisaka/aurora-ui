// Control-level integration tests for aurora::TextBox.
//
// The editor keeps its caret/selection state private, so every test drives it
// through the same synthetic input path a real user takes: click to focus, then
// dispatchKeyPress()/dispatchTextInput() and observe text() / textChanged.
#include "aurora_test.hpp"

#include <string>
#include <string_view>

#include "aurora/app/window.hpp"
#include "aurora/core/signal.hpp"
#include "aurora/paint/image.hpp"
#include "aurora/widgets/text_box.hpp"

namespace {

namespace ui = aurora;

constexpr float kWindowWidth = 320.0f;
constexpr float kWindowHeight = 240.0f;

// UTF-8 literals kept as byte escapes so the source file stays plain ASCII.
constexpr std::string_view kCjkHello = "\xE4\xBD\xA0\xE5\xA5\xBD";                    // 你好
constexpr std::string_view kCjkWorld = "\xE4\xBD\xA0\xE5\xA5\xBD\xE4\xB8\x96\xE7\x95\x8C";  // 你好世界
constexpr std::string_view kCjkHelloWorldPrefix = "\xE4\xBD\xA0\xE5\xA5\xBD\xE4\xB8\x96";   // 你好世
constexpr std::string_view kCjkHelloOnly = "\xE4\xBD\xA0\xE5\xA5\xBD";               // 你好
constexpr std::string_view kGrinningFace = "\xF0\x9F\x98\x80";                        // U+1F600

ui::WindowOptions makeOptions() {
    return ui::WindowOptions{
        .title = "Aurora UI TextBox test window",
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

ui::Point centerInWindow(const ui::Widget& widget) {
    return widget.mapToWindow(widget.rect().center());
}

void clickAt(ui::Window& window, ui::Point position) {
    window.dispatchMousePress(position);
    window.dispatchMouseRelease(position);
}

}  // namespace

TEST_CASE("text_box.click_focus_and_typing") {
    ui::Window window(makeOptions());
    auto& box = window.content().emplaceChild<ui::TextBox>();
    box.setGeometry({20.0f, 20.0f, 260.0f, 34.0f});

    int changes = 0;
    ui::Connection connection = box.textChanged.connect([&changes] { ++changes; });
    CHECK(connection.connected());
    CHECK(!box.hasFocus());

    // Clicking focuses the editor; focusing does not change the text.
    clickAt(window, centerInWindow(box));
    CHECK(box.hasFocus());
    CHECK(window.focusWidget() == &box);
    CHECK_EQ(changes, 0);
    CHECK(box.text().empty());

    window.dispatchTextInput("Hello");
    CHECK_EQ(box.text(), std::string("Hello"));
    CHECK_EQ(changes, 1);

    // UTF-8 multi-byte input is inserted verbatim.
    window.dispatchTextInput(kCjkHello);
    CHECK_EQ(box.text(), std::string("Hello") + std::string(kCjkHello));
    CHECK_EQ(changes, 2);

    // Empty text input is ignored by the dispatcher.
    window.dispatchTextInput("");
    CHECK_EQ(changes, 2);

    // Input without focus goes nowhere.
    box.clearFocus();
    CHECK(!box.hasFocus());
    window.dispatchTextInput("ignored");
    CHECK_EQ(box.text(), std::string("Hello") + std::string(kCjkHello));
    CHECK_EQ(changes, 2);
}

TEST_CASE("text_box.caret_navigation_and_editing") {
    ui::Window window(makeOptions());
    auto& box = window.content().emplaceChild<ui::TextBox>();
    box.setGeometry({20.0f, 20.0f, 260.0f, 34.0f});
    box.setText("abcdef");
    CHECK_EQ(box.text(), std::string("abcdef"));

    int changes = 0;
    box.textChanged.connect([&changes] { ++changes; });

    clickAt(window, centerInWindow(box));
    CHECK(box.hasFocus());
    // The click places the caret from the pointer position; make it deterministic.
    window.dispatchKeyPress(ui::Key::Home);
    window.dispatchKeyPress(ui::Key::Right);
    window.dispatchTextInput("X");
    CHECK_EQ(box.text(), std::string("aXbcdef"));
    CHECK_EQ(changes, 1);

    // End moves the caret behind the last character.
    window.dispatchKeyPress(ui::Key::End);
    window.dispatchTextInput("!");
    CHECK_EQ(box.text(), std::string("aXbcdef!"));
    CHECK_EQ(changes, 2);

    // Home + Right + Delete removes the character after the caret.
    window.dispatchKeyPress(ui::Key::Home);
    window.dispatchKeyPress(ui::Key::Right);
    window.dispatchKeyPress(ui::Key::Delete);
    CHECK_EQ(box.text(), std::string("abcdef!"));
    CHECK_EQ(changes, 3);

    // Backspace removes the character before the caret.
    window.dispatchKeyPress(ui::Key::Backspace);
    CHECK_EQ(box.text(), std::string("bcdef!"));
    CHECK_EQ(changes, 4);

    // Backspace at the start and Left at the start are no-ops.
    window.dispatchKeyPress(ui::Key::Left);
    window.dispatchKeyPress(ui::Key::Backspace);
    CHECK_EQ(box.text(), std::string("bcdef!"));
    CHECK_EQ(changes, 4);

    // Inserting at the caret start prepends.
    window.dispatchTextInput(">");
    CHECK_EQ(box.text(), std::string(">bcdef!"));
    CHECK_EQ(changes, 5);
}

TEST_CASE("text_box.select_all_and_replace_selection") {
    ui::Window window(makeOptions());
    auto& box = window.content().emplaceChild<ui::TextBox>();
    box.setGeometry({20.0f, 20.0f, 260.0f, 34.0f});
    box.setText("hello world");

    int changes = 0;
    box.textChanged.connect([&changes] { ++changes; });

    clickAt(window, centerInWindow(box));
    window.dispatchKeyPress(ui::Key::A, ui::Modifier::Control);
    window.dispatchTextInput("X");
    CHECK_EQ(box.text(), std::string("X"));
    // Erasing the selection and inserting the replacement is one text change.
    CHECK_EQ(changes, 1);

    // The replacement is selected as well; Backspace clears it.
    window.dispatchKeyPress(ui::Key::A, ui::Modifier::Control);
    window.dispatchKeyPress(ui::Key::Backspace);
    CHECK(box.text().empty());
    CHECK_EQ(changes, 2);
}

TEST_CASE("text_box.read_only_blocks_editing") {
    ui::Window window(makeOptions());
    auto& box = window.content().emplaceChild<ui::TextBox>();
    box.setGeometry({20.0f, 20.0f, 260.0f, 34.0f});
    box.setText("fixed");
    box.setReadOnly(true);
    CHECK(box.isReadOnly());

    int changes = 0;
    box.textChanged.connect([&changes] { ++changes; });

    // Read-only editors stay focusable and selectable, but reject edits.
    clickAt(window, centerInWindow(box));
    CHECK(box.hasFocus());
    window.dispatchTextInput("abc");
    window.dispatchKeyPress(ui::Key::Backspace);
    window.dispatchKeyPress(ui::Key::Delete);
    window.dispatchKeyPress(ui::Key::A, ui::Modifier::Control);
    window.dispatchTextInput("XYZ");
    CHECK_EQ(box.text(), std::string("fixed"));
    CHECK_EQ(changes, 0);

    box.setReadOnly(false);
    CHECK(!box.isReadOnly());
    window.dispatchKeyPress(ui::Key::End);
    window.dispatchTextInput("!");
    CHECK_EQ(box.text(), std::string("fixed!"));
    CHECK_EQ(changes, 1);
}

TEST_CASE("text_box.max_length_truncation") {
    ui::Window window(makeOptions());
    auto& box = window.content().emplaceChild<ui::TextBox>();
    box.setGeometry({20.0f, 20.0f, 260.0f, 34.0f});

    box.setMaxLength(5);
    CHECK_EQ(box.maxLength(), 5);
    // setText() applies the limit as well.
    box.setText("abcdefgh");
    CHECK_EQ(box.text(), std::string("abcde"));

    clickAt(window, centerInWindow(box));
    window.dispatchKeyPress(ui::Key::End);
    window.dispatchTextInput("xyz");
    CHECK_EQ(box.text(), std::string("abcde"));

    // Free one slot, then type two characters: only one fits.
    window.dispatchKeyPress(ui::Key::Home);
    window.dispatchKeyPress(ui::Key::Delete);
    CHECK_EQ(box.text(), std::string("bcde"));
    window.dispatchKeyPress(ui::Key::End);
    window.dispatchTextInput("fg");
    CHECK_EQ(box.text(), std::string("bcdef"));

    // Zero disables the limit.
    box.setMaxLength(0);
    CHECK_EQ(box.maxLength(), 0);
    window.dispatchTextInput("123");
    CHECK_EQ(box.text(), std::string("bcdef123"));

    // CJK characters count as one UTF-16 unit each.
    box.setText("");
    box.setMaxLength(3);
    window.dispatchTextInput(kCjkWorld);
    CHECK_EQ(box.text(), std::string(kCjkHelloWorldPrefix));
    box.setMaxLength(2);
    CHECK_EQ(box.text(), std::string(kCjkHelloOnly));

    // A limit that would split a surrogate pair drops the whole code point.
    box.setMaxLength(1);
    box.setText("");
    box.setText(std::string(kGrinningFace));
    CHECK(box.text().empty());
}

TEST_CASE("text_box.password_mode_and_placeholder") {
    ui::Window window(makeOptions());
    auto& box = window.content().emplaceChild<ui::TextBox>();
    box.setGeometry({20.0f, 20.0f, 260.0f, 34.0f});

    box.setPlaceholder("Enter password");
    CHECK_EQ(box.placeholder(), std::string("Enter password"));
    box.setPassword(true);
    CHECK(box.isPassword());
    // Password mode only masks the display; the public text stays intact.
    box.setText("secret");
    CHECK_EQ(box.text(), std::string("secret"));

    clickAt(window, centerInWindow(box));
    CHECK(box.hasFocus());
    window.dispatchTextInput("123");
    CHECK_EQ(box.text(), std::string("secret123"));

    const ui::Image masked = window.renderToImage(1.0f);
    REQUIRE(!masked.isNull());
    box.setPassword(false);
    CHECK(!box.isPassword());
    const ui::Image plain = window.renderToImage(1.0f);
    REQUIRE(!plain.isNull());
    CHECK_EQ(plain.size(), masked.size());

    // The masked and unmasked renderings differ somewhere in the text area.
    bool difference_found = false;
    for (int y = 26; y < 48 && !difference_found; ++y) {
        for (int x = 30; x < 150; ++x) {
            if (masked.pixelAt(x, y) != plain.pixelAt(x, y)) {
                difference_found = true;
                break;
            }
        }
    }
    CHECK(difference_found);
}

TEST_CASE("text_box.set_text_and_submit_signals") {
    ui::Window window(makeOptions());
    auto& box = window.content().emplaceChild<ui::TextBox>();
    box.setGeometry({20.0f, 20.0f, 260.0f, 34.0f});

    int changes = 0;
    box.textChanged.connect([&changes] { ++changes; });
    box.setText("one");
    CHECK_EQ(box.text(), std::string("one"));
    CHECK_EQ(changes, 1);
    box.setText("two");
    CHECK_EQ(box.text(), std::string("two"));
    CHECK_EQ(changes, 2);

    int submits = 0;
    box.submitted.connect([&submits] { ++submits; });
    clickAt(window, centerInWindow(box));
    CHECK(box.hasFocus());
    window.dispatchKeyPress(ui::Key::Enter);
    CHECK_EQ(submits, 1);
    window.dispatchKeyPress(ui::Key::Enter);
    CHECK_EQ(submits, 2);
}
