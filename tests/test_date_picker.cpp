#include <cstdio>

import std;
import aurora;

#include "aurora_test.inc"

namespace {

namespace ui = aurora;

ui::WindowOptions makeOptions() {
    return ui::WindowOptions{
        .title = "Aurora UI date picker test",
        .size = {360.0f, 240.0f},
        .minimumSize = {200.0f, 160.0f},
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

TEST_CASE("date_picker.set_date_and_popup") {
    ui::Window window(makeOptions());
    auto& picker = window.content().emplaceChild<ui::DatePicker>(ui::Date{2026, 12, 6});
    picker.setGeometry({20.0f, 20.0f, 180.0f, 34.0f});
    CHECK(picker.date() == (ui::Date{2026, 12, 6}));

    bool changed = false;
    picker.dateChanged.connect([&](ui::Date date) {
        changed = date == (ui::Date{2027, 1, 2});
    });
    picker.setDate({2027, 1, 2});
    CHECK(changed);
    CHECK(picker.date() == (ui::Date{2027, 1, 2}));
    CHECK_NEAR(picker.sizeHint().height, 34.0f, 0.1f);

    const ui::Image image = window.renderToImage(1.0f);
    REQUIRE(!image.isNull());

    picker.setFocus();
    window.dispatchKeyPress(ui::Key::Up);
    CHECK(picker.date() == (ui::Date{2027, 1, 3}));
    window.dispatchKeyPress(ui::Key::Down);
    CHECK(picker.date() == (ui::Date{2027, 1, 2}));
}

TEST_CASE("date_picker.popup_open_close") {
    ui::Window window(makeOptions());
    auto& picker = window.content().emplaceChild<ui::DatePicker>(ui::Date{2026, 1, 15});
    picker.setGeometry({20.0f, 20.0f, 180.0f, 34.0f});
    picker.openPopup();
    CHECK(picker.isPopupOpen());
    picker.closePopup();
    CHECK(!picker.isPopupOpen());
}
