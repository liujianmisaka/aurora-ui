// Integration tests for container controls: TabView (tab switching, page
// visibility, keyboard/mouse navigation) and Dialog (construction, body/button
// layout, offscreen rendering). Also covers the Qt-style Connection lifetime
// semantics on an actual widget signal.
//
// Dialogs are never exec()'d here: the modal nested message loop would block the
// test runner. renderToImage() exercises construction, layout and painting.
#include "aurora_test.hpp"

#include <memory>
#include <string>

#include "aurora/app/window.hpp"
#include "aurora/core/signal.hpp"
#include "aurora/paint/image.hpp"
#include "aurora/theme/theme.hpp"
#include "aurora/widgets/button.hpp"
#include "aurora/widgets/dialog.hpp"
#include "aurora/widgets/label.hpp"
#include "aurora/widgets/panel.hpp"
#include "aurora/widgets/tab_view.hpp"

namespace {

namespace ui = aurora;

constexpr float kWindowWidth = 320.0f;
constexpr float kWindowHeight = 240.0f;

ui::WindowOptions makeOptions() {
    return ui::WindowOptions{
        .title = "Aurora UI container test window",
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

void clickAt(ui::Window& window, ui::Point position) {
    window.dispatchMousePress(position);
    window.dispatchMouseRelease(position);
}

// Adds a tab with an empty Panel page and returns the page widget.
ui::Panel& addTab(ui::TabView& tabs, const char* title, int* index_out = nullptr) {
    auto page = std::make_unique<ui::Panel>();
    ui::Panel& page_ref = *page;
    const int index = tabs.addTab(title, std::move(page));
    if (index_out != nullptr) {
        *index_out = index;
    }
    return page_ref;
}

}  // namespace

TEST_CASE("tab_view.add_switch_and_page_visibility") {
    ui::Window window(makeOptions());
    auto& tabs = window.content().emplaceChild<ui::TabView>();
    tabs.setGeometry({10.0f, 10.0f, 300.0f, 200.0f});

    int changes = 0;
    int last_index = -9;
    ui::Connection connection = tabs.currentChanged.connect([&](int index) {
        ++changes;
        last_index = index;
    });
    CHECK(connection.connected());

    ui::Panel& first_page = addTab(tabs, "One");
    CHECK_EQ(changes, 1);
    CHECK_EQ(last_index, 0);
    CHECK_EQ(tabs.tabCount(), 1);
    CHECK_EQ(std::string(tabs.tabTitle(0)), std::string("One"));
    CHECK_EQ(tabs.currentIndex(), 0);
    CHECK(tabs.currentPage() == &first_page);
    CHECK(first_page.isVisible());
    // The page fills the area below the tab strip.
    CHECK_NEAR(first_page.geometry().y, tabs.tabHeaderHeight(), 0.01f);
    CHECK_NEAR(first_page.geometry().height, 200.0f - tabs.tabHeaderHeight(), 0.01f);
    CHECK_NEAR(first_page.geometry().width, 300.0f, 0.01f);

    ui::Panel& second_page = addTab(tabs, "Two");
    ui::Panel& third_page = addTab(tabs, "Three");
    CHECK_EQ(changes, 1);  // adding tabs after the first does not switch pages
    CHECK(!second_page.isVisible());
    CHECK(!third_page.isVisible());

    tabs.setCurrentIndex(1);
    CHECK_EQ(changes, 2);
    CHECK_EQ(last_index, 1);
    CHECK(!first_page.isVisible());
    CHECK(second_page.isVisible());
    CHECK(!third_page.isVisible());

    // Values above the last page clamp to the last page.
    tabs.setCurrentIndex(99);
    CHECK_EQ(tabs.currentIndex(), 2);
    CHECK_EQ(changes, 3);
    CHECK(third_page.isVisible());

    // -1 means "no page": every page is hidden.
    tabs.setCurrentIndex(-1);
    CHECK_EQ(tabs.currentIndex(), -1);
    CHECK(tabs.currentPage() == nullptr);
    CHECK_EQ(changes, 4);
    CHECK(!first_page.isVisible());
    CHECK(!second_page.isVisible());
    CHECK(!third_page.isVisible());

    // A null page is rejected and does not append a tab.
    CHECK_EQ(tabs.addTab("Bad", nullptr), -1);
    CHECK_EQ(tabs.tabCount(), 3);
}

TEST_CASE("tab_view.mouse_and_keyboard_navigation") {
    ui::Window window(makeOptions());
    auto& tabs = window.content().emplaceChild<ui::TabView>();
    tabs.setGeometry({10.0f, 10.0f, 300.0f, 200.0f});
    addTab(tabs, "A");
    addTab(tabs, "B");
    addTab(tabs, "C");

    int changes = 0;
    tabs.currentChanged.connect([&](int index) {
        (void)index;
        ++changes;
    });

    // The tab strip is tabHeaderHeight() DIP high; short titles are laid out at
    // the 64 DIP minimum width, so the second tab spans x = 64 .. 128.
    CHECK_NEAR(tabs.tabHeaderHeight(), window.theme().metrics.tabHeight, 0.01f);
    clickAt(window, tabs.mapToWindow({96.0f, 20.0f}));
    CHECK_EQ(tabs.currentIndex(), 1);
    CHECK_EQ(changes, 1);
    clickAt(window, tabs.mapToWindow({160.0f, 20.0f}));
    CHECK_EQ(tabs.currentIndex(), 2);
    CHECK_EQ(changes, 2);
    clickAt(window, tabs.mapToWindow({32.0f, 20.0f}));
    CHECK_EQ(tabs.currentIndex(), 0);
    CHECK_EQ(changes, 3);

    // Clicking the page area below the strip does not switch tabs.
    clickAt(window, tabs.mapToWindow({100.0f, 100.0f}));
    CHECK_EQ(tabs.currentIndex(), 0);
    CHECK_EQ(changes, 3);

    // Keyboard navigation while focused.
    tabs.setFocus();
    CHECK(tabs.hasFocus());
    CHECK(window.focusWidget() == &tabs);
    window.dispatchKeyPress(ui::Key::Right);
    CHECK_EQ(tabs.currentIndex(), 1);
    window.dispatchKeyPress(ui::Key::Right);
    CHECK_EQ(tabs.currentIndex(), 2);
    window.dispatchKeyPress(ui::Key::Right);
    CHECK_EQ(tabs.currentIndex(), 2);  // clamped at the last page
    window.dispatchKeyPress(ui::Key::Left);
    CHECK_EQ(tabs.currentIndex(), 1);
    window.dispatchKeyPress(ui::Key::Home);
    CHECK_EQ(tabs.currentIndex(), 0);
    window.dispatchKeyPress(ui::Key::End);
    CHECK_EQ(tabs.currentIndex(), 2);
    CHECK_EQ(changes, 8);
    // Ctrl+Tab cycles (wrapping); Ctrl+Shift+Tab cycles backwards.
    window.dispatchKeyPress(ui::Key::Tab, ui::Modifier::Control);
    CHECK_EQ(tabs.currentIndex(), 0);
    window.dispatchKeyPress(ui::Key::Tab, ui::Modifier::Control | ui::Modifier::Shift);
    CHECK_EQ(tabs.currentIndex(), 2);
    CHECK_EQ(changes, 10);
}

TEST_CASE("tab_view.remove_and_clear") {
    ui::Window window(makeOptions());
    auto& tabs = window.content().emplaceChild<ui::TabView>();
    tabs.setGeometry({10.0f, 10.0f, 300.0f, 200.0f});
    addTab(tabs, "A");
    addTab(tabs, "B");
    addTab(tabs, "C");

    int changes = 0;
    tabs.currentChanged.connect([&](int index) {
        (void)index;
        ++changes;
    });

    tabs.setCurrentIndex(1);
    CHECK_EQ(changes, 1);
    // Removing a tab before the current one shifts the current index with it.
    CHECK(tabs.removeTab(0));
    CHECK_EQ(tabs.tabCount(), 2);
    CHECK_EQ(tabs.currentIndex(), 0);
    CHECK_EQ(std::string(tabs.tabTitle(0)), std::string("B"));
    CHECK_EQ(changes, 2);

    CHECK(!tabs.removeTab(-1));
    CHECK(!tabs.removeTab(5));
    CHECK_EQ(tabs.tabCount(), 2);

    // Removing a tab after the current one keeps the selection.
    CHECK(tabs.removeTab(1));
    CHECK_EQ(tabs.tabCount(), 1);
    CHECK_EQ(tabs.currentIndex(), 0);
    CHECK_EQ(std::string(tabs.tabTitle(0)), std::string("B"));
    CHECK_EQ(changes, 2);

    tabs.clearTabs();
    CHECK_EQ(tabs.tabCount(), 0);
    CHECK_EQ(tabs.currentIndex(), -1);
    CHECK(tabs.currentPage() == nullptr);
    CHECK_EQ(changes, 3);
}

TEST_CASE("dialog.construction_layout_and_render") {
    ui::Dialog dialog("About Aurora UI", {420.0f, 260.0f});
    CHECK_EQ(dialog.title(), std::string("About Aurora UI"));
    CHECK_NEAR(dialog.size().width, 420.0f, 1.0f);
    CHECK_NEAR(dialog.size().height, 260.0f, 1.0f);
    CHECK(!dialog.isVisible());
    CHECK(!dialog.isModal());
    CHECK(dialog.bodyWidget() == nullptr);

    auto body = std::make_unique<ui::Label>("A small message body.");
    body->setWrap(true);
    ui::Widget* body_ptr = body.get();
    dialog.setBodyWidget(std::move(body));
    CHECK(dialog.bodyWidget() == body_ptr);

    ui::Button& accept = dialog.addButton("OK", ui::DialogResult::Accepted);
    ui::Button& reject = dialog.addButton("Cancel", ui::DialogResult::Rejected);
    CHECK_EQ(accept.text(), std::string("OK"));
    CHECK_EQ(accept.variant(), ui::ButtonVariant::Primary);
    CHECK(accept.isDefault());
    CHECK_EQ(reject.text(), std::string("Cancel"));
    CHECK(!reject.isDefault());

    // Rendering (no exec) must produce a valid, themed image.
    const ui::Image image = dialog.renderToImage(1.0f);
    REQUIRE(!image.isNull());
    CHECK_EQ(aurora::roundToInt(image.size().width), aurora::roundToInt(dialog.size().width));
    CHECK_EQ(aurora::roundToInt(image.size().height), aurora::roundToInt(dialog.size().height));
    // The dialog root paints the themed surface behind all children.
    CHECK_EQ(image.pixelAt(2, 2), dialog.theme().palette.surface);

    // The body is placed inside the padding box.
    const float padding = dialog.theme().metrics.padding;
    const ui::Rect body_geometry = body_ptr->geometry();
    CHECK_NEAR(body_geometry.x, padding, 0.01f);
    CHECK_NEAR(body_geometry.y, padding, 0.01f);
    CHECK(body_geometry.width > 0.0f);
    CHECK(body_geometry.height > 0.0f);

    // Both buttons live in the bottom-right row and stay inside the client area.
    for (const ui::Button* button : {&accept, &reject}) {
        CHECK(button->geometry().width >= 84.0f);
        CHECK(button->geometry().y >= body_geometry.bottom() - 1.0f);
        CHECK(button->geometry().right() <= dialog.size().width + 0.5f);
        CHECK(button->geometry().bottom() <= dialog.size().height + 0.5f);
    }
}

TEST_CASE("controls.widget_signal_connection_lifecycle") {
    ui::Window window(makeOptions());
    auto& button = window.content().emplaceChild<ui::Button>("OK");
    button.setGeometry({20.0f, 20.0f, 120.0f, 36.0f});

    int clicks = 0;
    {
        // Dropping the returned Connection does NOT disconnect the slot.
        button.clicked.connect([&clicks] { ++clicks; });
        button.clicked.emit();
        CHECK_EQ(clicks, 1);
    }
    button.clicked.emit();
    CHECK_EQ(clicks, 2);

    // ScopedConnection is the RAII wrapper that disconnects on destruction.
    {
        ui::ScopedConnection scoped(button.clicked.connect([&clicks] { ++clicks; }));
        CHECK(scoped.connected());
        button.clicked.emit();
        // The discarded-Connection slot from above is still connected and fires
        // as well, so both slots increment.
        CHECK_EQ(clicks, 4);
    }
    button.clicked.emit();
    CHECK_EQ(clicks, 5);
}
