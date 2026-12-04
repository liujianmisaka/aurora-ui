// Regression tests for defects found by the independent R1 review.
//
// Each case locks one fix recorded in docs/04-审查与修正记录.md so that a future
// change which reintroduces the defect fails a test instead of only crashing an
// application:
//
//  - R1-01 (P0): removing a focused/hovered child from its parent left dangling
//    Window focus/hover/capture pointers behind; the next synthetic input then
//    dereferenced freed memory.
//  - R1-02: C0 control characters delivered as text input were inserted into a
//    TextBox; Ctrl+C in a password field must not leak the plain text either.
//  - R1-04: a slot disconnecting itself destroyed its own callable mid-call.
//  - R1-05: ScopedConnection move-assignment did not disconnect the old slot.
//  - R1-06: a theme Metrics change only invalidated the content root size hint,
//    so existing controls kept a stale cached height.
//  - R1-07: accept()/reject() must terminate even without an outer showModal()
//    loop (the force_close path).
//  - R1-13: ListBox emits itemClicked() on a single click (ComboBox commit).
//  - R1-09: a vertical BoxLayout must ask heightForWidth() for wrapping labels.
//  - R1-20: Application::post() defers work to the next processEvents() call.
//
// Like the other integration tests, everything runs on hidden windows: nothing is
// shown on the desktop and all input is dispatched synthetically.
#include "aurora_test.hpp"

#include <chrono>
#include <cstddef>
#include <memory>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "aurora/app/application.hpp"
#include "aurora/app/clipboard.hpp"
#include "aurora/app/window.hpp"
#include "aurora/core/event.hpp"
#include "aurora/core/signal.hpp"
#include "aurora/core/types.hpp"
#include "aurora/layout/box_layout.hpp"
#include "aurora/paint/font.hpp"
#include "aurora/paint/image.hpp"
#include "aurora/paint/painter.hpp"
#include "aurora/theme/theme.hpp"
#include "aurora/widgets/button.hpp"
#include "aurora/widgets/label.hpp"
#include "aurora/widgets/list_box.hpp"
#include "aurora/widgets/panel.hpp"
#include "aurora/widgets/text_box.hpp"
#include "aurora/widgets/widget.hpp"

namespace {

using aurora::Application;
using aurora::BoxLayout;
using aurora::Button;
using aurora::Connection;
using aurora::DialogResult;
using aurora::Image;
using aurora::Key;
using aurora::Label;
using aurora::ListBox;
using aurora::Modifier;
using aurora::Orientation;
using aurora::Panel;
using aurora::Point;
using aurora::ScopedConnection;
using aurora::Signal;
using aurora::TextBox;
using aurora::Theme;
using aurora::Widget;
using aurora::Window;
using aurora::WindowOptions;

constexpr float kWindowWidth = 320.0f;
constexpr float kWindowHeight = 240.0f;

WindowOptions makeOptions() {
    return aurora::WindowOptions{
        .title = "Aurora UI regression test window",
        .size = {kWindowWidth, kWindowHeight},
        .minimumSize = {160.0f, 120.0f},
        .resizable = false,
        .centered = false,  // never touch the desktop / monitor configuration
        .startMaximized = false,
        .darkTitleBar = false,
        .frame = aurora::WindowFrame::Standard,
        .topMost = false,
        .toolWindow = true,
    };
}

// Custom interactive control used by the dangling-reference regression: it takes
// click focus and accepts the press, exactly like a real focusable widget.
class FocusHoverTarget : public Widget {
public:
    FocusHoverTarget() : Widget("FocusHoverTarget") { setFocusPolicy(aurora::FocusPolicy::Click); }

    int presses = 0;
    int releases = 0;

    void mousePressEvent(aurora::MouseEvent& event) override {
        Widget::mousePressEvent(event);  // applies the Click focus policy
        ++presses;
        event.accept();
    }

    void mouseReleaseEvent(aurora::MouseEvent& event) override {
        ++releases;
        event.accept();
    }
};

// A window whose closeEvent always ignores the request: only accept()/reject()
// (the force_close path) may terminate it.
class IgnoreCloseWindow : public Window {
public:
    using Window::Window;

protected:
    void closeEvent(aurora::CloseEvent& /*event*/) override {}
};

[[nodiscard]] bool containsControlCharacter(const std::string& text) {
    for (const char character : text) {
        const auto byte = static_cast<unsigned char>(character);
        if (byte < 0x20U || byte == 0x7FU) {
            return true;
        }
    }
    return false;
}

// Restores the previous Application theme when the scope exits (even on a
// REQUIRE abort) so global UI state does not leak between test cases.
class ThemeRestorer {
public:
    explicit ThemeRestorer(Application& application) : application_(application), saved_(application.theme()) {}
    ~ThemeRestorer() { application_.setTheme(saved_); }

    ThemeRestorer(const ThemeRestorer&) = delete;
    ThemeRestorer& operator=(const ThemeRestorer&) = delete;

private:
    Application& application_;
    Theme saved_;
};

}  // namespace

// R1-01 (P0): Window pointer invalidation when a focused/hovered widget is
// destroyed by removing it from its parent (not by replacing window content).
TEST_CASE("regressions.removing_focused_child_clears_window_references") {
    Window window(makeOptions());

    auto& panel = window.content().emplaceChild<Panel>();
    panel.setGeometry({20.0f, 20.0f, 280.0f, 200.0f});
    auto& control = panel.emplaceChild<FocusHoverTarget>();
    control.setGeometry({20.0f, 20.0f, 120.0f, 60.0f});

    const Image image = window.renderToImage(1.0f);  // forces a layout pass
    REQUIRE(!image.isNull());

    const Point center = control.mapToWindow(control.rect().center());
    window.dispatchMouseMove(center);
    window.dispatchMousePress(center);
    window.dispatchMouseRelease(center);
    CHECK_EQ(control.presses, 1);
    CHECK_EQ(control.releases, 1);
    CHECK(control.hasFocus());
    CHECK(control.isHovered());
    CHECK(window.focusWidget() == &control);

    // Removing the child destroys it; before the fix the Window kept a dangling
    // focus/hover/capture pointer to the freed widget.
    CHECK(panel.removeChild(control));
    CHECK_EQ(panel.childCount(), std::size_t{0});
    CHECK(window.focusWidget() == nullptr);

    // Synthetic input after the destruction must not touch freed memory.
    window.dispatchMouseMove(Point{300.0f, 230.0f});  // empty area
    window.dispatchMouseMove(center);                // where the widget used to be
    window.dispatchKeyPress(Key::A);
    window.dispatchMousePress(center);
    window.dispatchMouseRelease(center);
    CHECK(window.focusWidget() == nullptr);
    // The destroyed widget is no longer part of the hit-test tree.
    CHECK(window.widgetAt(center) == &panel);
}

// R1-02: Control characters must never reach the TextBox buffer, no matter
// whether they arrive through WM_CHAR or the programmatic text-input path. A
// password field additionally must not copy its plain text to the clipboard.
TEST_CASE("regressions.text_box_filters_control_characters") {
    Window window(makeOptions());
    auto& text_box = window.content().emplaceChild<TextBox>();
    text_box.setGeometry({20.0f, 20.0f, 280.0f, 34.0f});

    const Image image = window.renderToImage(1.0f);
    REQUIRE(!image.isNull());

    const Point center = text_box.mapToWindow(text_box.rect().center());
    window.dispatchMousePress(center);
    window.dispatchMouseRelease(center);
    REQUIRE(text_box.hasFocus());

    // Ctrl+A/C/V/X produce WM_CHAR codes 0x01 / 0x03 / 0x16 / 0x18. Feed a full
    // C0 block plus DEL: nothing may be inserted.
    window.dispatchTextInput(
        "\x01\x02\x03\x04\x05\x06\x07\x08\x09\x0A\x0B\x0C\x0D\x0E\x0F"
        "\x10\x11\x12\x13\x14\x15\x16\x17\x18\x19\x1A\x1B\x1C\x1D\x1E\x1F\x7F");
    CHECK(text_box.text().empty());
    CHECK(!containsControlCharacter(text_box.text()));

    // Printable characters survive; the embedded control byte is filtered out.
    // (The literal is split so the trailing 'b' is not parsed as a hex digit.)
    window.dispatchTextInput("a\x16" "b");
    CHECK_EQ(text_box.text(), std::string("ab"));
    CHECK(!containsControlCharacter(text_box.text()));

    // R1-16: Ctrl+C in a password box must not leak the plain text.
    text_box.setPassword(true);
    text_box.setText("s3cret");
    window.dispatchKeyPress(Key::A, Modifier::Control);
    window.dispatchKeyPress(Key::C, Modifier::Control);
    CHECK_EQ(text_box.text(), std::string("s3cret"));
    const auto clipped = aurora::clipboardText();
    CHECK(!clipped.has_value() || clipped->find("s3cret") == std::string::npos);
}

// R1-04: a slot may call Connection::disconnect() on itself and keep using its
// captured state for the remainder of the call. The slot callable must stay
// alive until it returns (and then be reclaimed by emit's compaction).
TEST_CASE("regressions.signal_slot_disconnects_itself_safely") {
    Signal<void()> signal;
    auto payload = std::make_shared<int>(21);
    int observed = 0;
    Connection connection;
    connection = signal.connect([&observed, &connection, guard = payload] {
        connection.disconnect();
        // Safe only while the callable (and this capture) is still alive.
        observed += *guard;
    });
    REQUIRE(payload.use_count() == 2);  // local + captured copy

    signal.emit();
    CHECK_EQ(observed, 21);
    CHECK(!connection.connected());
    CHECK(signal.empty());
    // The dead slot was compacted and its callback destroyed.
    CHECK_EQ(payload.use_count(), 1L);

    // Subsequent emissions are no-ops and must not crash.
    signal.emit();
    CHECK_EQ(observed, 21);
}

// R1-05: ScopedConnection move-assignment is RAII: the previous connection must
// be disconnected before the new one takes over.
TEST_CASE("regressions.scoped_connection_move_assign_disconnects_old_slot") {
    Signal<void()> signal;
    int first_calls = 0;
    int second_calls = 0;
    ScopedConnection first(signal.connect([&first_calls] { ++first_calls; }));
    ScopedConnection second(signal.connect([&second_calls] { ++second_calls; }));
    REQUIRE(first.connected());
    REQUIRE(second.connected());
    CHECK_EQ(signal.size(), std::size_t{2});

    first = std::move(second);
    CHECK(first.connected());
    CHECK(!second.connected());
    CHECK_EQ(signal.size(), std::size_t{1});

    signal.emit();
    CHECK_EQ(first_calls, 0);  // the old connection was disconnected
    CHECK_EQ(second_calls, 1);
}

// R1-06: changing a theme Metric must invalidate every descendant size hint, not
// just the content root. Render first so the Button caches its 36 DIP height,
// then switch the theme and require the laid-out height to follow the new
// controlHeight metric.
TEST_CASE("regressions.theme_metrics_change_relayouts_descendants") {
    Application* application = Application::instance();
    REQUIRE(application != nullptr);
    const Theme base = application->theme();
    ThemeRestorer restorer(*application);

    Window window(makeOptions());
    window.content().setLayout<BoxLayout>(Orientation::Vertical, 8.0f);
    auto& button = window.content().emplaceChild<Button>("Confirm");

    // Populate the cached size hint with the default metrics (36 DIP).
    const Image before = window.renderToImage(1.0f);
    REQUIRE(!before.isNull());
    CHECK_NEAR(button.size().height, base.metrics.controlHeight, 0.5f);

    Theme custom = base;
    custom.metrics.controlHeight = 80.0f;
    application->setTheme(custom);
    window.applyTheme();

    const Image after = window.renderToImage(1.0f);
    REQUIRE(!after.isNull());
    CHECK_NEAR(button.size().height, 80.0f, 0.5f);

    // Restore the default theme; the layout must follow again.
    application->setTheme(base);
    window.applyTheme();
    const Image restored = window.renderToImage(1.0f);
    REQUIRE(!restored.isNull());
    CHECK_NEAR(button.size().height, base.metrics.controlHeight, 0.5f);
}

// R1-07: accept() (or reject()) must terminate the window even without an outer
// showModal() loop and even when the window ignores ordinary close requests. The
// dialog result is kept and `closed` fires once when the native window is
// destroyed.
TEST_CASE("regressions.window_accept_terminates_without_modal_loop") {
    Application* application = Application::instance();
    REQUIRE(application != nullptr);

    IgnoreCloseWindow window(makeOptions());
    int closed_calls = 0;
    Connection connection = window.closed.connect([&closed_calls] { ++closed_calls; });
    CHECK_EQ(closed_calls, 0);
    CHECK(window.nativeHandle() != nullptr);

    // A plain close() is ignored by closeEvent: the window must stay alive.
    window.close();
    for (int attempt = 0; attempt < 50 && closed_calls == 0; ++attempt) {
        application->processEvents();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    CHECK_EQ(closed_calls, 0);
    CHECK(window.nativeHandle() != nullptr);

    // accept() must force-close it regardless (Accepted + posted WM_CLOSE).
    window.accept();
    for (int attempt = 0; attempt < 300 && closed_calls == 0; ++attempt) {
        application->processEvents();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }

    CHECK_EQ(closed_calls, 1);
    CHECK_EQ(window.dialogResult(), DialogResult::Accepted);
    // WM_NCDESTROY cleared the native handle; the stack object stays alive and
    // its destructor must not touch the destroyed HWND.
    CHECK(window.nativeHandle() == nullptr);
}

// R1-13: a single click on a ListBox row selects it and emits itemClicked with
// the clicked index; currentIndex/currentChanged agree.
TEST_CASE("regressions.list_box_click_emits_item_clicked") {
    Window window(makeOptions());
    auto& list = window.content().emplaceChild<ListBox>();
    list.setGeometry({20.0f, 20.0f, 240.0f, 120.0f});
    list.addItem("Alpha");
    list.addItem("Beta");
    list.addItem("Gamma");
    REQUIRE(list.count() == 3);

    const Image image = window.renderToImage(1.0f);  // forces a layout pass
    REQUIRE(!image.isNull());
    REQUIRE(list.currentIndex() == -1);

    const Theme& theme = window.theme();
    const float row_height = theme.metrics.listItemHeight;
    REQUIRE(row_height > 0.0f);

    // Center of a row in window coordinates: the list is a direct child of the
    // content root, so mapToWindow() adds the fixed geometry offsets.
    const auto row_center = [&list, row_height](int row) {
        return list.mapToWindow(
            Point{list.size().width * 0.5f, (static_cast<float>(row) + 0.5f) * row_height});
    };

    std::vector<int> clicked_indices;
    std::vector<int> current_indices;
    list.itemClicked.connect([&clicked_indices](int index) { clicked_indices.push_back(index); });
    list.currentChanged.connect([&current_indices](int index) { current_indices.push_back(index); });

    window.dispatchMousePress(row_center(1));
    window.dispatchMouseRelease(row_center(1));
    CHECK(list.hasFocus());
    REQUIRE(clicked_indices.size() == 1);
    CHECK_EQ(clicked_indices[0], 1);
    CHECK_EQ(list.currentIndex(), 1);
    REQUIRE(current_indices.size() == 1);
    CHECK_EQ(current_indices[0], 1);

    // A second click on another row commits that row as well.
    window.dispatchMousePress(row_center(2));
    window.dispatchMouseRelease(row_center(2));
    REQUIRE(clicked_indices.size() == 2);
    CHECK_EQ(clicked_indices[1], 2);
    CHECK_EQ(list.currentIndex(), 2);
    REQUIRE(current_indices.size() == 2);
    CHECK_EQ(current_indices[1], 2);
}

// R1-09: a vertical BoxLayout only knows the final cross-axis width during
// arrange, so it must call heightForWidth() for wrapping labels. Otherwise the
// label keeps its single-line height and the following sibling overlaps it.
TEST_CASE("regressions.box_layout_height_for_width_wraps_label") {
    Window window(makeOptions());
    auto& panel = window.content().emplaceChild<Panel>();
    panel.setGeometry({0.0f, 0.0f, kWindowWidth, kWindowHeight});
    panel.setLayout<BoxLayout>(Orientation::Vertical, 8.0f);

    const std::string long_text =
        "Aurora UI wraps long label text automatically so that descriptive copy fits "
        "inside narrow containers without being clipped at the right edge. "
        "This sentence is intentionally long enough to span several lines.";
    auto& label = panel.emplaceChild<Label>(long_text);
    label.setWrap(true);
    auto& button = panel.emplaceChild<Button>("OK");

    const Image image = window.renderToImage(1.0f);  // forces a layout pass
    REQUIRE(!image.isNull());

    const float line_height = aurora::textLineHeight(label.font());
    REQUIRE(line_height > 0.0f);

    // The label fills the panel width...
    CHECK_NEAR(label.size().width, kWindowWidth, 1.0f);
    // ...and its height reflects the wrapped text, not the one-line size hint
    // (2 DIP tolerance for font metric rounding).
    CHECK(label.size().height > line_height + 2.0f);
    CHECK_NEAR(label.size().height, label.heightForWidth(kWindowWidth), 2.0f);
    // The button is pushed below the wrapped label instead of overlapping it.
    CHECK_NEAR(button.position().y, label.size().height + 8.0f, 1.0f);
    CHECK_NEAR(button.size().height, window.theme().metrics.controlHeight, 1.0f);
}

// R1-20: Application::post() defers a task until the event loop (or the next
// explicit processEvents() pump) runs it, making deletion from a signal slot safe.
TEST_CASE("regressions.application_post_runs_on_process_events") {
    Application* application = Application::instance();
    REQUIRE(application != nullptr);

    bool ran = false;
    application->post([&ran] { ran = true; });
    CHECK(!ran);  // queued, not executed synchronously

    const int dispatched = application->processEvents();
    CHECK(dispatched >= 1);
    CHECK(ran);
}
