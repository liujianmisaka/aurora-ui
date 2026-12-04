// Control-level integration tests for aurora::ListBox.
//
// Selection is verified through the public API and through synthetic clicks /
// key presses. Clicks need real geometry: the widget is positioned with a fixed
// rectangle and renderToImage() runs a layout pass first, mirroring what a shown
// window does before the user can click anything.
#include "aurora_test.hpp"

#include <string>
#include <vector>

#include "aurora/app/window.hpp"
#include "aurora/core/signal.hpp"
#include "aurora/paint/image.hpp"
#include "aurora/theme/theme.hpp"
#include "aurora/widgets/list_box.hpp"

namespace {

namespace ui = aurora;

constexpr float kWindowWidth = 320.0f;
constexpr float kWindowHeight = 240.0f;

ui::WindowOptions makeOptions() {
    return ui::WindowOptions{
        .title = "Aurora UI ListBox test window",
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

// Window position of the vertical center of list row `index` (row height comes
// from the active theme metrics).
ui::Point rowCenterInWindow(const ui::ListBox& list, const ui::Theme& theme, int index) {
    const float row_height = theme.metrics.listItemHeight;
    const float local_y = row_height * static_cast<float>(index) + row_height * 0.5f;
    return list.mapToWindow({10.0f, local_y});
}

}  // namespace

TEST_CASE("list_box.items_and_selection_api") {
    ui::Window window(makeOptions());
    auto& list = window.content().emplaceChild<ui::ListBox>();
    list.setGeometry({20.0f, 20.0f, 200.0f, 200.0f});

    CHECK_EQ(list.count(), 0);
    CHECK(list.items().empty());
    CHECK_EQ(list.currentIndex(), -1);
    CHECK(list.currentText().empty());

    list.addItem("Alpha");
    list.addItem("Beta");
    list.addItem("Gamma");
    CHECK_EQ(list.count(), 3);
    REQUIRE(list.items().size() == 3);
    CHECK_EQ(list.items()[0], std::string("Alpha"));
    CHECK_EQ(list.items()[2], std::string("Gamma"));

    int changes = 0;
    int last_index = -9;
    ui::Connection connection = list.currentChanged.connect([&](int index) {
        ++changes;
        last_index = index;
    });
    CHECK(connection.connected());

    list.setCurrentIndex(1);
    CHECK_EQ(list.currentIndex(), 1);
    CHECK_EQ(list.currentText(), std::string("Beta"));
    CHECK_EQ(changes, 1);
    CHECK_EQ(last_index, 1);

    // Setting the same index again does not re-emit.
    list.setCurrentIndex(1);
    CHECK_EQ(changes, 1);

    // Out-of-range values clear the selection (documented API contract).
    list.setCurrentIndex(5);
    CHECK_EQ(list.currentIndex(), -1);
    CHECK_EQ(changes, 2);
    CHECK_EQ(last_index, -1);
    list.setCurrentIndex(-2);
    CHECK_EQ(changes, 2);

    list.setCurrentIndex(0);
    CHECK_EQ(changes, 3);
    CHECK_EQ(list.currentText(), std::string("Alpha"));

    // Inserting before the selection shifts the current index with the item.
    list.insertItem(0, "Zero");
    CHECK_EQ(list.count(), 4);
    CHECK_EQ(list.currentIndex(), 1);
    CHECK_EQ(list.currentText(), std::string("Alpha"));

    // Removing the selected item clears the selection and emits -1.
    CHECK(list.removeItem(1));
    CHECK_EQ(list.count(), 3);
    CHECK_EQ(list.currentIndex(), -1);
    CHECK_EQ(changes, 4);
    CHECK_EQ(list.items()[0], std::string("Zero"));
    CHECK_EQ(list.items()[1], std::string("Beta"));

    // Out-of-range removals are rejected.
    CHECK(!list.removeItem(-1));
    CHECK(!list.removeItem(99));
    CHECK_EQ(list.count(), 3);

    list.setCurrentIndex(2);
    CHECK_EQ(list.currentText(), std::string("Gamma"));
    CHECK_EQ(changes, 5);

    // clearItems() drops the selection and notifies the change.
    list.clearItems();
    CHECK_EQ(list.count(), 0);
    CHECK_EQ(list.currentIndex(), -1);
    CHECK_EQ(changes, 6);
}

TEST_CASE("list_box.click_selects_row") {
    ui::Window window(makeOptions());
    auto& list = window.content().emplaceChild<ui::ListBox>();
    list.setGeometry({20.0f, 20.0f, 200.0f, 200.0f});
    for (const char* item : {"one", "two", "three", "four", "five"}) {
        list.addItem(item);
    }

    // Force the layout pass a shown window would run before the first click.
    const ui::Image image = window.renderToImage(1.0f);
    REQUIRE(!image.isNull());
    CHECK(!list.hasFocus());

    int changes = 0;
    int last_index = -9;
    list.currentChanged.connect([&](int index) {
        ++changes;
        last_index = index;
    });

    clickAt(window, rowCenterInWindow(list, window.theme(), 1));
    CHECK_EQ(list.currentIndex(), 1);
    CHECK_EQ(changes, 1);
    CHECK_EQ(last_index, 1);
    CHECK(list.hasFocus());

    clickAt(window, rowCenterInWindow(list, window.theme(), 3));
    CHECK_EQ(list.currentIndex(), 3);
    CHECK_EQ(changes, 2);

    // Clicking below the last row (five rows of 32 DIP fill only 160 DIP of the
    // 200 DIP viewport) leaves the selection untouched.
    clickAt(window, list.mapToWindow({10.0f, 185.0f}));
    CHECK_EQ(list.currentIndex(), 3);
    CHECK_EQ(changes, 2);

    // Double click selects the row and activates it.
    int activations = 0;
    int last_activated = -9;
    list.itemActivated.connect([&](int index) {
        ++activations;
        last_activated = index;
    });
    window.dispatchMouseDoubleClick(rowCenterInWindow(list, window.theme(), 0));
    CHECK_EQ(list.currentIndex(), 0);
    CHECK_EQ(changes, 3);
    CHECK_EQ(activations, 1);
    CHECK_EQ(last_activated, 0);
    window.dispatchMouseRelease(rowCenterInWindow(list, window.theme(), 0));
}

TEST_CASE("list_box.keyboard_navigation") {
    ui::Window window(makeOptions());
    auto& list = window.content().emplaceChild<ui::ListBox>();
    list.setGeometry({20.0f, 20.0f, 200.0f, 200.0f});
    list.addItem("A");
    list.addItem("B");
    list.addItem("C");

    int changes = 0;
    int last_index = -9;
    list.currentChanged.connect([&](int index) {
        ++changes;
        last_index = index;
    });
    int activations = 0;
    int last_activated = -9;
    list.itemActivated.connect([&](int index) {
        ++activations;
        last_activated = index;
    });

    list.setFocus();
    CHECK(list.hasFocus());
    CHECK(window.focusWidget() == &list);

    // Down from "no selection" starts at the first row.
    window.dispatchKeyPress(ui::Key::Down);
    CHECK_EQ(list.currentIndex(), 0);
    CHECK_EQ(changes, 1);
    CHECK_EQ(last_index, 0);

    window.dispatchKeyPress(ui::Key::Down);
    CHECK_EQ(list.currentIndex(), 1);
    window.dispatchKeyPress(ui::Key::Down);
    CHECK_EQ(list.currentIndex(), 2);
    CHECK_EQ(changes, 3);

    // Already at the last row: no change, no signal.
    window.dispatchKeyPress(ui::Key::Down);
    CHECK_EQ(list.currentIndex(), 2);
    CHECK_EQ(changes, 3);

    window.dispatchKeyPress(ui::Key::Up);
    CHECK_EQ(list.currentIndex(), 1);
    window.dispatchKeyPress(ui::Key::Home);
    CHECK_EQ(list.currentIndex(), 0);
    window.dispatchKeyPress(ui::Key::End);
    CHECK_EQ(list.currentIndex(), 2);
    CHECK_EQ(changes, 6);

    // Enter activates the current row without changing the selection.
    window.dispatchKeyPress(ui::Key::Enter);
    CHECK_EQ(activations, 1);
    CHECK_EQ(last_activated, 2);
    CHECK_EQ(changes, 6);

    window.dispatchKeyPress(ui::Key::Up);
    window.dispatchKeyPress(ui::Key::Enter);
    CHECK_EQ(activations, 2);
    CHECK_EQ(last_activated, 1);

    // With the selection cleared, Down selects the first row again.
    list.setCurrentIndex(-1);
    CHECK_EQ(changes, 8);
    window.dispatchKeyPress(ui::Key::Down);
    CHECK_EQ(list.currentIndex(), 0);
    CHECK_EQ(changes, 9);
}
