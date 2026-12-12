#include <cstdio>

import std;
import aurora;

#include "aurora_test.inc"

// Integration tests for aurora::Window using a hidden (never shown) window and
// programmatic input dispatch. A single aurora::Application instance is created
// by main() before the test runner starts (see test_main.cpp); Windows are
// created and destroyed freely inside individual test cases.



namespace {

using aurora::Application;
using aurora::Color;
using aurora::Connection;
using aurora::Image;
using aurora::Key;
using aurora::Modifier;
using aurora::MouseButton;
using aurora::PaintEvent;
using aurora::Point;
using aurora::Rect;
using aurora::Size;
using aurora::Theme;
using aurora::Widget;
using aurora::Window;
using aurora::WindowOptions;

constexpr float kWindowWidth = 320.0f;
constexpr float kWindowHeight = 240.0f;
constexpr Color kSolidColor{0x12, 0x34, 0x56, 255};

aurora::WindowOptions makeOptions() {
    return aurora::WindowOptions{
        .title = "Aurora UI test window",
        .size = {kWindowWidth, kWindowHeight},
        .minimumSize = {100.0f, 80.0f},
        .resizable = true,
        .centered = false,  // never touch the desktop / monitor configuration
        .startMaximized = false,
        .darkTitleBar = false,
        .frame = aurora::WindowFrame::Standard,
        .topMost = false,
        .toolWindow = true,
    };
}

// Fills the left half of its rect with kSolidColor and leaves the right half
// untouched so the window background (theme palette.window) stays visible.
class SolidHalfWidget : public Widget {
public:
    SolidHalfWidget() : Widget("SolidHalfWidget") {}

    void paintEvent(PaintEvent& event) override {
        const Rect area = rect();
        event.painter().fillRect(Rect{0.0f, 0.0f, area.width * 0.5f, area.height}, kSolidColor);
    }
};

// Fills its whole rect with the current theme accent color.
class ThemeAccentWidget : public Widget {
public:
    ThemeAccentWidget() : Widget("ThemeAccentWidget") {}

    void paintEvent(PaintEvent& event) override { event.painter().fillRect(rect(), theme().palette.accent); }
};

// Restores the previous Application theme when the test ends (even on failure),
// so global UI state does not leak between test cases.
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

class HoverTarget : public Widget {
public:
    HoverTarget() : Widget("HoverTarget") {}
};

class MouseRecorder : public Widget {
public:
    MouseRecorder() : Widget("MouseRecorder") {}

    int presses = 0;
    int releases = 0;
    Point last_position;
    const Widget* last_target = nullptr;

    void mousePressEvent(aurora::MouseEvent& event) override {
        ++presses;
        last_position = event.position();
        last_target = event.target();
    }

    void mouseReleaseEvent(aurora::MouseEvent& event) override {
        ++releases;
        last_position = event.position();
        last_target = event.target();
    }
};

class PressAcceptor : public Widget {
public:
    PressAcceptor() : Widget("PressAcceptor") {}

    bool accept_press = true;
    bool accept_release = false;
    int presses = 0;
    int releases = 0;
    Point last_press_position;

    void mousePressEvent(aurora::MouseEvent& event) override {
        ++presses;
        last_press_position = event.position();
        if (accept_press) {
            event.accept();
        }
    }

    void mouseReleaseEvent(aurora::MouseEvent& event) override {
        ++releases;
        if (accept_release) {
            event.accept();
        }
    }
};

class ClickFocusWidget : public Widget {
public:
    ClickFocusWidget() : Widget("ClickFocusWidget") { setFocusPolicy(aurora::FocusPolicy::Click); }

    int focus_in = 0;
    int focus_out = 0;

    void mousePressEvent(aurora::MouseEvent& event) override {
        Widget::mousePressEvent(event);  // applies the Click focus policy
        event.accept();
    }

    void focusInEvent(aurora::FocusEvent& event) override {
        ++focus_in;
        event.accept();
    }

    void focusOutEvent(aurora::FocusEvent& event) override {
        ++focus_out;
        event.accept();
    }
};

class TabFocusWidget : public Widget {
public:
    TabFocusWidget() : Widget("TabFocusWidget") { setFocusPolicy(aurora::FocusPolicy::StrongFocus); }
};

class TextSinkWidget : public Widget {
public:
    TextSinkWidget() : Widget("TextSinkWidget") { setFocusPolicy(aurora::FocusPolicy::StrongFocus); }

    std::string text;
    int calls = 0;
    bool target_matched = false;

    void textInputEvent(aurora::TextInputEvent& event) override {
        ++calls;
        text += event.text();
        target_matched = event.target() == this;
        event.accept();
    }
};

}  // namespace

TEST_CASE("window.properties") {
    Window window(makeOptions());
    CHECK(!window.isVisible());
    CHECK(window.nativeHandle() != nullptr);
    CHECK_NEAR(window.size().width, kWindowWidth, 1.0f);
    CHECK_NEAR(window.size().height, kWindowHeight, 1.0f);
    CHECK_NEAR(window.clientRect().width, window.size().width, 1.0e-3f);
    CHECK_NEAR(window.clientRect().height, window.size().height, 1.0e-3f);
    CHECK_EQ(window.title(), std::string("Aurora UI test window"));
    CHECK(window.dpi() > 0);
    CHECK(window.scale() > 0.0f);
    CHECK(window.content().parent() == nullptr);
    CHECK(window.focusWidget() == nullptr);

    window.setTitle("Changed title");
    CHECK_EQ(window.title(), std::string("Changed title"));

    window.setSize({200.0f, 150.0f});
    CHECK_NEAR(window.size().width, 200.0f, 1.0f);
    CHECK_NEAR(window.size().height, 150.0f, 1.0f);
    CHECK(!window.isVisible());
}

TEST_CASE("window.render_size_and_background_pixels") {
    Window window(makeOptions());
    window.setContent(std::make_unique<SolidHalfWidget>());
    CHECK_NEAR(window.size().width, kWindowWidth, 1.0f);

    const Image image = window.renderToImage(1.0f);
    REQUIRE(!image.isNull());
    // At scale 1.0 the image is exactly the logical client size in pixels.
    CHECK_EQ(aurora::roundToInt(image.size().width), aurora::roundToInt(window.size().width));
    CHECK_EQ(aurora::roundToInt(image.size().height), aurora::roundToInt(window.size().height));
    CHECK_EQ(aurora::roundToInt(image.size().width), static_cast<int>(kWindowWidth));

    const int pixel_width = aurora::roundToInt(image.size().width);
    const int pixel_height = aurora::roundToInt(image.size().height);

    // Left half: custom painted solid block.
    CHECK_EQ(image.pixelAt(10, 10), kSolidColor);
    CHECK_EQ(image.pixelAt(pixel_width / 4, pixel_height / 2), kSolidColor);
    CHECK_EQ(image.pixelAt(10, 10).a, std::uint8_t{255});
    // Right half: window background filled from the theme by the render pass.
    CHECK_EQ(image.pixelAt(pixel_width - 10, 10), window.theme().palette.window);
    CHECK_EQ(image.pixelAt(pixel_width - 10, pixel_height - 10), window.theme().palette.window);

    // Rendering is repeatable and does not depend on the window being shown.
    const Image again = window.renderToImage(1.0f);
    REQUIRE(!again.isNull());
    CHECK_EQ(again.size(), image.size());
    CHECK_EQ(again.pixelAt(10, 10), kSolidColor);

    // A scale override changes the pixel size but maps the same DIP coordinates.
    const Image scaled = window.renderToImage(1.5f);
    REQUIRE(!scaled.isNull());
    CHECK_EQ(aurora::roundToInt(scaled.size().width), aurora::roundToInt(window.size().width * 1.5f));
    CHECK_EQ(aurora::roundToInt(scaled.size().height), aurora::roundToInt(window.size().height * 1.5f));
    CHECK_EQ(scaled.pixelAt(15, 15), kSolidColor);
}

TEST_CASE("window.render_uses_application_theme") {
    Application* application = Application::instance();
    REQUIRE(application != nullptr);
    const Theme initial = application->theme();

    {
        Window window(makeOptions());
        window.setContent(std::make_unique<ThemeAccentWidget>());
        const Image image = window.renderToImage(1.0f);
        REQUIRE(!image.isNull());
        CHECK_EQ(image.pixelAt(10, 10), initial.palette.accent);
    }

    {
        ThemeRestorer restorer(*application);
        application->setTheme(Theme::dark());
        Window window(makeOptions());
        window.setContent(std::make_unique<ThemeAccentWidget>());
        const Image image = window.renderToImage(1.0f);
        REQUIRE(!image.isNull());
        CHECK_EQ(image.pixelAt(10, 10), Theme::dark().palette.accent);
        CHECK(image.pixelAt(10, 10) != initial.palette.accent);
    }

    // The restorer put the original theme back.
    CHECK_EQ(application->theme().palette.accent, initial.palette.accent);
}

TEST_CASE("window.hover_tracking") {
    Window window(makeOptions());

    auto content = std::make_unique<Widget>();
    auto& target = content->emplaceChild<HoverTarget>();
    target.setGeometry({40.0f, 40.0f, 100.0f, 60.0f});
    Widget& content_ref = *content;
    window.setContent(std::move(content));

    CHECK(window.widgetAt(Point{60.0f, 60.0f}) == &target);
    CHECK(window.widgetAt(Point{200.0f, 20.0f}) == &content_ref);
    CHECK(window.widgetAt(Point{-50.0f, -50.0f}) == nullptr);

    window.dispatchMouseMove(Point{60.0f, 60.0f});
    CHECK(target.isHovered());
    CHECK(!content_ref.isHovered());

    // Moving inside the content but outside the target transfers hover.
    window.dispatchMouseMove(Point{200.0f, 20.0f});
    CHECK(!target.isHovered());
    CHECK(content_ref.isHovered());

    // Leaving the window clears hover entirely.
    window.dispatchMouseMove(Point{1000.0f, 1000.0f});
    CHECK(!target.isHovered());
    CHECK(!content_ref.isHovered());

    // ... and moving back in restores it.
    window.dispatchMouseMove(Point{60.0f, 60.0f});
    CHECK(target.isHovered());
}

TEST_CASE("window.mouse_press_release_bubbling") {
    Window window(makeOptions());

    auto content = std::make_unique<MouseRecorder>();
    auto& child = content->emplaceChild<PressAcceptor>();
    child.setGeometry({20.0f, 30.0f, 100.0f, 60.0f});
    MouseRecorder& parent_ref = *content;
    window.setContent(std::move(content));

    // Accepted press: only the child sees it.
    child.accept_press = true;
    window.dispatchMousePress(Point{60.0f, 50.0f}, MouseButton::Left);
    CHECK_EQ(child.presses, 1);
    CHECK_EQ(parent_ref.presses, 0);
    // Event coordinates are translated into the receiving widget's space.
    CHECK_NEAR(child.last_press_position.x, 40.0f, 1.0e-3f);
    CHECK_NEAR(child.last_press_position.y, 20.0f, 1.0e-3f);

    // Unaccepted release bubbles to the parent with parent-local coordinates.
    child.accept_release = false;
    window.dispatchMouseRelease(Point{60.0f, 50.0f}, MouseButton::Left);
    CHECK_EQ(child.releases, 1);
    CHECK_EQ(parent_ref.releases, 1);
    CHECK(parent_ref.last_target == &child);
    CHECK_NEAR(parent_ref.last_position.x, 60.0f, 1.0e-3f);
    CHECK_NEAR(parent_ref.last_position.y, 50.0f, 1.0e-3f);

    // Ignored press: the parent records it after the child.
    child.accept_press = false;
    window.dispatchMousePress(Point{60.0f, 50.0f}, MouseButton::Left);
    CHECK_EQ(child.presses, 2);
    CHECK_EQ(parent_ref.presses, 1);
    CHECK(parent_ref.last_target == &child);
    CHECK_NEAR(parent_ref.last_position.x, 60.0f, 1.0e-3f);
    window.dispatchMouseRelease(Point{60.0f, 50.0f}, MouseButton::Left);

    // A press outside the child is handled by the content root directly.
    window.dispatchMousePress(Point{250.0f, 200.0f}, MouseButton::Left);
    CHECK_EQ(child.presses, 2);
    CHECK_EQ(parent_ref.presses, 2);
    window.dispatchMouseRelease(Point{250.0f, 200.0f}, MouseButton::Left);
}

TEST_CASE("window.click_focus_policy") {
    Window window(makeOptions());

    auto content = std::make_unique<Widget>();
    auto& first = content->emplaceChild<ClickFocusWidget>();
    auto& second = content->emplaceChild<ClickFocusWidget>();
    first.setGeometry({0.0f, 0.0f, 120.0f, 80.0f});
    second.setGeometry({0.0f, 100.0f, 120.0f, 80.0f});
    window.setContent(std::move(content));

    CHECK(!first.hasFocus());
    CHECK(!second.hasFocus());

    // The window is hidden, but synthetic dispatch must still focus widgets.
    window.dispatchMousePress(Point{30.0f, 30.0f}, MouseButton::Left);
    CHECK(first.hasFocus());
    CHECK(!second.hasFocus());
    CHECK(window.focusWidget() == &first);
    CHECK_EQ(first.focus_in, 1);
    window.dispatchMouseRelease(Point{30.0f, 30.0f}, MouseButton::Left);

    // Clicking the same widget again must not re-emit focus-in.
    window.dispatchMousePress(Point{30.0f, 30.0f}, MouseButton::Left);
    CHECK_EQ(first.focus_in, 1);
    window.dispatchMouseRelease(Point{30.0f, 30.0f}, MouseButton::Left);

    // Focusing another widget moves focus and emits focus-out on the old one.
    window.dispatchMousePress(Point{30.0f, 130.0f}, MouseButton::Left);
    CHECK(!first.hasFocus());
    CHECK(second.hasFocus());
    CHECK(window.focusWidget() == &second);
    CHECK_EQ(first.focus_out, 1);
    CHECK_EQ(second.focus_in, 1);
    window.dispatchMouseRelease(Point{30.0f, 130.0f}, MouseButton::Left);
}

TEST_CASE("window.tab_focus_traversal") {
    Window window(makeOptions());

    auto content = std::make_unique<Widget>();
    auto& first = content->emplaceChild<TabFocusWidget>();
    auto& second = content->emplaceChild<TabFocusWidget>();
    first.setGeometry({10.0f, 10.0f, 100.0f, 40.0f});
    second.setGeometry({10.0f, 60.0f, 100.0f, 40.0f});
    window.setContent(std::move(content));

    int key_pressed_count = 0;
    Key last_key = Key::Unknown;
    Connection key_connection = window.keyPressed.connect([&](Key key, Modifier /*modifiers*/) {
        ++key_pressed_count;
        last_key = key;
    });

    // Click focus starts on the first tab-able widget.
    window.dispatchMousePress(Point{50.0f, 25.0f}, MouseButton::Left);
    window.dispatchMouseRelease(Point{50.0f, 25.0f}, MouseButton::Left);
    CHECK(first.hasFocus());
    CHECK(window.focusWidget() == &first);

    // Tab -> second.
    window.dispatchKeyPress(Key::Tab);
    CHECK(!first.hasFocus());
    CHECK(second.hasFocus());
    CHECK(window.focusWidget() == &second);
    CHECK_EQ(key_pressed_count, 1);
    CHECK_EQ(last_key, Key::Tab);

    // Tab wraps around to the first widget.
    window.dispatchKeyPress(Key::Tab);
    CHECK(first.hasFocus());
    CHECK(!second.hasFocus());

    // Shift+Tab walks backwards.
    window.dispatchKeyPress(Key::Tab, Modifier::Shift);
    CHECK(second.hasFocus());
    CHECK(!first.hasFocus());
    CHECK_EQ(key_pressed_count, 3);

    // With no focus at all, Tab focuses the first widget of the chain.
    second.clearFocus();
    CHECK(window.focusWidget() == nullptr);
    window.dispatchKeyPress(Key::Tab);
    CHECK(first.hasFocus());
    CHECK_EQ(key_pressed_count, 4);
}

TEST_CASE("window.text_input_routing") {
    Window window(makeOptions());

    auto content = std::make_unique<TextSinkWidget>();
    TextSinkWidget& sink = *content;
    window.setContent(std::move(content));

    // No focus widget: text input goes nowhere.
    window.dispatchTextInput("ignored");
    CHECK_EQ(sink.calls, 0);
    CHECK(sink.text.empty());

    window.dispatchMousePress(Point{20.0f, 20.0f}, MouseButton::Left);
    window.dispatchMouseRelease(Point{20.0f, 20.0f}, MouseButton::Left);
    CHECK(sink.hasFocus());

    window.dispatchTextInput("Hello");
    window.dispatchTextInput("\xE4\xBD\xA0\xE5\xA5\xBD");  // UTF-8 CJK is passed through verbatim
    CHECK_EQ(sink.calls, 2);
    CHECK_EQ(sink.text, std::string("Hello\xE4\xBD\xA0\xE5\xA5\xBD"));
    CHECK(sink.target_matched);

    // Empty input is ignored by the dispatcher.
    window.dispatchTextInput("");
    CHECK_EQ(sink.calls, 2);

    // Key release is routed to the focus widget without changing the text.
    window.dispatchKeyRelease(Key::A);
    CHECK_EQ(sink.calls, 2);
    CHECK_EQ(sink.text, std::string("Hello\xE4\xBD\xA0\xE5\xA5\xBD"));
}

TEST_CASE("window.destroy_and_recreate") {
    Application* application = Application::instance();
    REQUIRE(application != nullptr);
    CHECK(application->windows().empty());

    {
        Window first(makeOptions());
        first.setContent(std::make_unique<SolidHalfWidget>());
        CHECK_EQ(application->windows().size(), std::size_t{1});
        const Image image = first.renderToImage(1.0f);
        REQUIRE(!image.isNull());
        CHECK_EQ(image.pixelAt(10, 10), kSolidColor);
    }
    // The Window destructor unregisters itself from the Application.
    CHECK(application->windows().empty());

    {
        // A second Window in the same process must work exactly like the first.
        Window second(makeOptions());
        second.setContent(std::make_unique<ThemeAccentWidget>());
        CHECK_EQ(application->windows().size(), std::size_t{1});
        const Image image = second.renderToImage(1.0f);
        REQUIRE(!image.isNull());
        CHECK_EQ(image.pixelAt(10, 10), second.theme().palette.accent);
    }
    CHECK(application->windows().empty());
}

TEST_CASE("window.signal_disconnect_safety") {
    int closed_calls = 0;
    int destroyed_calls = 0;
    Connection closed_connection;
    Connection destroyed_connection;
    {
        Window window(makeOptions());
        auto content = std::make_unique<Widget>();
        destroyed_connection = content->destroyed.connect([&destroyed_calls] { ++destroyed_calls; });
        closed_connection = window.closed.connect([&closed_calls] { ++closed_calls; });
        window.setContent(std::move(content));
        CHECK(closed_connection.connected());
        CHECK(destroyed_connection.connected());
        CHECK_EQ(destroyed_calls, 0);
    }
    // WM_DESTROY emits `closed`; destroying the content emits Widget::destroyed.
    CHECK_EQ(closed_calls, 1);
    CHECK_EQ(destroyed_calls, 1);
    CHECK(!closed_connection.connected());
    CHECK(!destroyed_connection.connected());
}

TEST_CASE("window.closed_slot_can_disconnect_itself") {
    int calls = 0;
    Connection connection;
    {
        Window window(makeOptions());
        connection = window.closed.connect([&] {
            ++calls;
            connection.disconnect();
        });
    }
    CHECK_EQ(calls, 1);
    CHECK(!connection.connected());
}

TEST_CASE("window.p19.presentation_and_recovery") {
    using Backend = aurora::PresentationBackend;
    auto options = makeOptions();
    options.d2d_present = options.dxgi_present = true;
    Window window(options);
    CHECK(window.presentationInfo().requested == Backend::Direct2D);
    window.setPresentationBackend(Backend::Dxgi, 99999);
    window.show();
    const auto fallback = window.presentationInfo();
    CHECK(fallback.requested == Backend::Dxgi);
    CHECK(fallback.actual == Backend::GdiPlus);
    CHECK(fallback.frames > 0 && fallback.fallbacks > 0);
    REQUIRE(!window.renderToImage().isNull());
    CHECK(window.presentationInfo().frames == fallback.frames);
    for (const auto target : {Backend::Direct2D, Backend::Dxgi, Backend::GdiPlus}) {
        const auto before = window.presentationInfo();
        window.setPresentationBackend(target);
        window.show();
        const auto after = window.presentationInfo();
        CHECK(after.requested == target);
        CHECK(after.frames > before.frames);
        CHECK((after.actual == target && after.fallbacks == before.fallbacks) ||
              (after.actual == Backend::GdiPlus && after.fallbacks > before.fallbacks));
        std::printf("P19 present requested=%d actual=%d\n", static_cast<int>(target),
                    static_cast<int>(after.actual));
        window.resetPresentationResources();
        window.show();
        CHECK(window.presentationInfo().frames > after.frames);
        CHECK(window.presentationInfo().resets > after.resets);
    }
    window.hide();
}
