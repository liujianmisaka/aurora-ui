#include <windows.h>
#include <cstdio>

import std;
import aurora;

#include "aurora_test.inc"

namespace {
namespace ui = aurora;

struct GridModel final : ui::TableModel {
    int rowCount() const override { return 50; }
    std::optional<std::string> rowKey(int row) const override { return std::format("key-{}", row); }
    int columnCount() const override { return 4; }
    std::string headerText(int column) const override { return std::format("Title {}", column); }
    std::string cellText(int row, int column) const override { return std::format("R{}C{}", row, column); }
    void sort(int column, bool) override { sorted = column; }
    bool setCellText(int row, int column, std::string value) override {
        writes.emplace_back(row, column, std::move(value));
        return true;
    }
    int sorted = -1;
    std::vector<std::tuple<int, int, std::string>> writes;
};

struct Sheet {
    ui::Window window{{.size = {360, 240}, .minimumSize = {160, 120}}};
    ui::TableView& table = window.content().emplaceChild<ui::TableView>();
    std::shared_ptr<GridModel> model = std::make_shared<GridModel>();
    Sheet() {
        table.setGeometry({0, 0, 250, 160});
        table.setModel(model);
        for (int c = 0; c < 4; ++c) table.setColumnWidth(c, 100);
        table.setFrozenColumnCount(1);
        table.setEditable(true);
    }
};

int differentPixels(const ui::Image& a, const ui::Image& b, int left, int top, int right, int bottom) {
    int diff = 0;
    for (int y = top; y < bottom; ++y)
        for (int x = left; x < right; ++x)
            if (a.pixelAt(x, y).argb() != b.pixelAt(x, y).argb()) ++diff;
    return diff;
}
}  // namespace

TEST_CASE("table.p26.frozen_header_body_and_input_use_the_same_partition") {
    Sheet sheet;
    auto& [window, table, model] = sheet;
    table.setCellPainter([](ui::Painter& p, const ui::Rect& cell, int, int col, std::string_view) {
        p.fillRect(cell, col == 0 ? ui::Color::fromRgb(190, 20, 20) : ui::Color::fromRgb(20, 120, 190));
    });
    for (float scale : {1.0f, 1.5f, 1.75f}) {
        table.setHorizontalOffset(0);
        const auto before = window.renderToImage(scale);
        table.setHorizontalOffset(50);
        const auto after = window.renderToImage(scale);
        REQUIRE(!before.isNull() && !after.isNull());
        const int seam = static_cast<int>(100 * scale);
        const int header = static_cast<int>(32 * scale);
        CHECK_EQ(differentPixels(before, after, 0, 0, seam - 1, header), 0);
        CHECK_EQ(differentPixels(before, after, 0, header, seam, static_cast<int>(160 * scale)), 0);
        CHECK_EQ(after.pixelAt(static_cast<int>(75 * scale), static_cast<int>(46 * scale)).r, 190);
        CHECK_EQ(after.pixelAt(static_cast<int>(125 * scale), static_cast<int>(46 * scale)).b, 190);
    }
    CHECK_EQ(table.cellBounds(0, 1).x, 50.0f);
    table.setSortingEnabled(true);
    for (float x : {75.f, 100.f, 125.f}) {
        const int expected = x < 100 ? 0 : 1;
        window.dispatchMousePress({x, 12});
        window.dispatchMouseRelease({x, 12});
        CHECK_EQ(model->sorted, expected);
        window.dispatchMouseDoubleClick({x, 45});
        table.commitEdit();
        REQUIRE(!model->writes.empty());
        CHECK_EQ(std::get<1>(model->writes.back()), expected);
    }
    CHECK_EQ(model->writes.size(), 3U);
}

TEST_CASE("table.p26.scroll_resize_and_reorder_keep_the_original_draft") {
    Sheet sheet;
    auto& [window, table, model] = sheet;
    int events = 0;
    table.cellEdited.connect([&](int, int, std::string) { ++events; });
    table.beginEdit(2, 1);
    auto* editor = dynamic_cast<ui::TextBox*>(table.children().back());
    REQUIRE(editor);
    editor->setText("pending");
    CHECK_EQ(editor->geometry().y, 92.f);
    window.dispatchWheel({10, 80}, -1);
    CHECK_EQ(editor->geometry().y, 62.f);
    table.setHorizontalOffset(50);
    CHECK_EQ(editor->geometry().x, 100.f);
    CHECK_EQ(editor->geometry().width, 50.f);
    table.setColumnWidth(1, 120);
    CHECK_EQ(editor->geometry().width, 70.f);
    table.moveColumn(1, 2);
    CHECK_EQ(editor->geometry().x, 150.f);
    CHECK_EQ(editor->geometry().width, 100.f);
    table.setSize({160, 160});
    CHECK_EQ(editor->geometry().width, 10.f);
    table.setRowHeight(32);
    CHECK_EQ(editor->geometry().y, 64.f);
    window.dispatchWheel({10, 80}, -3);
    CHECK(!editor->isVisible());
    window.dispatchWheel({10, 80}, 3);
    CHECK(editor->isVisible());
    CHECK_EQ(editor->text(), "pending");
    CHECK(model->writes.empty());
    table.commitEdit();
    REQUIRE(model->writes.size() == 1);
    CHECK_EQ(std::get<0>(model->writes.front()), 2);
    CHECK_EQ(std::get<1>(model->writes.front()), 1);
    CHECK_EQ(std::get<2>(model->writes.front()), "pending");
    CHECK_EQ(events, 1);
}

TEST_CASE("table.p26.activation_must_not_open_an_editor_on_a_replacement_record") {
    Sheet sheet;
    auto& [window, table, model] = sheet;
    auto replacement = std::make_shared<GridModel>();
    table.rowActivated.connect([&](int) { table.setModel(replacement); });
    window.dispatchMouseDoubleClick({125, 45});
    table.commitEdit();
    CHECK_EQ(model->writes.size(), 0U);
    CHECK_EQ(replacement->writes.size(), 0U);
}

TEST_CASE("table.p26.detached_submit_cannot_commit_a_new_draft") {
    Sheet sheet;
    auto& table = sheet.table;
    table.beginEdit(0, 1);
    auto* retired = dynamic_cast<ui::TextBox*>(table.children().back());
    REQUIRE(retired);
    table.beginEdit(1, 2);
    retired->submitted.emit();
    CHECK_EQ(sheet.model->writes.size(), 0U);
    table.cancelEdit();
}

TEST_CASE("table.p26.validation_cannot_edit_a_reordered_keyless_record") {
    struct Unkeyed final : ui::TableModel {
        bool reversed = false;
        int writes = 0;
        int rowCount() const override { return 2; }
        int columnCount() const override { return 1; }
        std::string cellText(int row, int) const override { return (row == 0) != reversed ? "A" : "B"; }
        bool setCellText(int, int, std::string) override { ++writes; return true; }
    };
    Sheet sheet;
    auto rows = std::make_shared<Unkeyed>();
    sheet.table.setModel(rows);
    sheet.table.setCellEditValidator([&](int, int, std::string_view) {
        rows->reversed = true;
        rows->notifyChanged();
        return true;
    });
    sheet.table.beginEdit(0, 0);
    sheet.table.commitEdit();
    CHECK_EQ(rows->writes, 0);
}

TEST_CASE("table.p26.custom_editor_respects_clipping_cancel_sort_and_model_replacement") {
    Sheet sheet;
    auto& [window, table, model] = sheet;
    std::function<void(std::string)> submit;
    std::function<void()> cancel;
    table.setCellEditorFactory([&](const ui::TableView::CellEditorContext& context) {
        submit = context.commit;
        cancel = context.cancel;
        return std::make_unique<ui::TextBox>(context.value);
    });
    table.beginEdit(1, 1);
    auto* editor = dynamic_cast<ui::TextBox*>(table.children().back());
    REQUIRE(editor);
    editor->setText("draft");
    table.setHorizontalOffset(120);
    CHECK(!editor->isVisible());
    table.setHorizontalOffset(25);
    CHECK(editor->isVisible());
    CHECK_EQ(editor->text(), "draft");
    CHECK_EQ(editor->geometry().x, 100.f);
    CHECK_EQ(editor->geometry().width, 75.f);
    table.moveColumn(1, 0);
    CHECK_EQ(editor->geometry().x, 0.f);
    table.setColumnWidth(1, 90);
    CHECK_EQ(editor->geometry().width, 90.f);
    window.dispatchWheel({12, 145}, -1);
    CHECK_EQ(editor->geometry().y, 32.f);
    auto stale = submit;
    cancel();
    table.beginEdit(1, 1);
    stale("discard");
    CHECK(model->writes.empty());
    submit("chosen");
    REQUIRE(model->writes.size() == 1);
    CHECK_EQ(std::get<1>(model->writes.front()), 1);
    CHECK_EQ(std::get<2>(model->writes.front()), "chosen");

    table.beginEdit(1, 1);
    table.setSortingEnabled(true);
    window.dispatchMousePress({125, 10});
    window.dispatchMouseRelease({125, 10});
    submit("obsolete");
    table.beginEdit(0, 0);
    auto other = std::make_shared<GridModel>();
    table.setModel(other);
    submit("wrong model");
    CHECK_EQ(model->writes.size(), 1U);
    CHECK(other->writes.empty());
}

namespace {
struct CountingRows final : ui::ItemModel {
    mutable std::vector<ui::ItemIndex> reads;
    mutable int headers = 0;
    int generation = 0;
    int rowCount() const override { return 100000; }
    int columnCount() const override { return 4; }
    std::optional<std::string> headerData(int c) const override {
        ++headers;
        return std::format("H{}", c);
    }
    std::optional<std::string> data(const ui::ItemIndex& i, ui::ItemRole role) const override {
        if (role != ui::ItemRole::Display) return {};
        reads.push_back(i);
        return std::format("R{}:{}-{}", i.row, i.column, i.row == 2 ? generation : 0);
    }
};
}  // namespace

TEST_CASE("table.p26.single_changed_row_reads_only_its_visible_cells_and_matches_full_pixels") {
    Sheet sheet;
    auto& table = sheet.table;
    auto rows = std::make_shared<CountingRows>();
    table.setModel(rows);
    table.setRowHeight(24);
    table.setHorizontalOffset(50);
    for (float scale : {1.f, 1.5f, 1.75f}) {
        auto target = sheet.window.renderToImage(scale);
        auto previous = sheet.window.renderToImage(scale);
        REQUIRE(!target.isNull() && !previous.isNull());
        ++rows->generation;
        rows->reads.clear();
        rows->headers = 0;
        rows->notifyCellsChanged({2, 0}, {2, 3});
        const auto dirty = table.rowRect(2);
        REQUIRE(sheet.window.renderInto(target, dirty, scale).has_value());
        const std::vector<ui::ItemIndex> expected{{2, 0}, {2, 1}, {2, 2}};
        CHECK_EQ(rows->headers, 0);
        CHECK_EQ(rows->reads.size(), expected.size());
        CHECK(rows->reads == expected);
        const auto fresh = sheet.window.renderToImage(scale);
        const int right = static_cast<int>(250 * scale);
        const int bottom = static_cast<int>(160 * scale);
        const int top = static_cast<int>(80 * scale);
        const int end = static_cast<int>(104 * scale);
        CHECK(differentPixels(previous, fresh, 0, top, right, end) > 0);
        CHECK_EQ(differentPixels(target, fresh, 0, top, right, end), 0);
        CHECK_EQ(differentPixels(target, previous, 0, 0, right, top), 0);
        CHECK_EQ(differentPixels(target, previous, 0, end, right, bottom), 0);
    }
}

TEST_CASE("table.p26.native_notifications_compose_row_damage_without_repainting_offscreen_data") {
    struct Watch final : ui::TableView {
        std::vector<ui::Rect> paints;
        void paintEvent(ui::PaintEvent& event) override {
            paints.push_back(event.dirtyRect());
            ui::TableView::paintEvent(event);
        }
    };
    ui::Window window{{.size = {360, 240}, .minimumSize = {160, 120}, .toolWindow = true}};
    auto& table = window.content().emplaceChild<Watch>();
    auto rows = std::make_shared<CountingRows>();
    table.setModel(rows);
    table.setGeometry({0, 0, 320, 176});
    table.setRowHeight(24);
    auto hwnd = static_cast<HWND>(window.nativeHandle());
    REQUIRE(hwnd);
    // Let Windows dispatch ordinary WM_PAINT without activating the window.
    ::SetWindowPos(hwnd, HWND_BOTTOM, 0, 0, 0, 0,
                   SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
    ::RedrawWindow(hwnd, nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW);
    REQUIRE(!table.paints.empty());
    table.paints.clear();
    rows->reads.clear();
    rows->headers = 0;
    rows->notifyCellsChanged({90000, 1}, {90000, 1});
    ::UpdateWindow(hwnd);
    CHECK(table.paints.empty());
    CHECK(rows->reads.empty());

    ++rows->generation;
    rows->notifyCellsChanged({2, 0}, {2, 3});
    ::UpdateWindow(hwnd);
    REQUIRE(table.paints.size() == 1);
    const auto dirty = table.paints.front();
    CHECK(dirty.contains(table.rowRect(2)));
    CHECK_EQ(rows->headers, 0);
    REQUIRE(!rows->reads.empty());
    for (const auto& i : rows->reads) CHECK(!dirty.intersected(table.rowRect(i.row)).isEmpty());
    if (dirty == table.rowRect(2)) CHECK_EQ(rows->reads.size(), 4U);
    table.paints.clear();
    rows->reads.clear();
    rows->notifyCellsChanged({1, 1}, {1, 1});
    rows->notifyCellsChanged({3, 1}, {3, 1});
    ::UpdateWindow(hwnd);
    REQUIRE(table.paints.size() == 1);
    const auto merged = table.paints.front();
    CHECK(merged.contains(table.rowRect(1)));
    CHECK(merged.contains(table.rowRect(3)));
    CHECK_EQ(rows->headers, 0);
    for (int r : {1, 2, 3})
        CHECK(std::ranges::count(rows->reads, r, &ui::ItemIndex::row) == 4);
    for (const auto& i : rows->reads) CHECK(!merged.intersected(table.rowRect(i.row)).isEmpty());
    window.hide();
}

TEST_CASE("table.p26.partial_paint_keeps_delegate_overdraw_and_logical_text_origin") {
    struct CrossRow final : ui::ItemDelegate {
        mutable int calls = 0;
        void paint(ui::Painter& p, const ui::Rect& cell, const ui::ItemDelegatePaintContext& ctx,
                   const ui::Theme&) const override {
            ++calls;
            if (ctx.index == ui::ItemIndex{1, 1})
                p.fillRect({cell.x - 50, cell.y - 20, 130, 10}, ui::Color::fromRgb(16, 158, 86));
        }
    };
    Sheet sheet;
    auto& [window, table, model] = sheet;
    table.setHorizontalOffset(50);
    auto delegate = std::make_shared<CrossRow>();
    table.setItemDelegate(delegate);
    const auto expected = window.renderToImage(1);
    CHECK_EQ(expected.pixelAt(120, 55).g, 158);
    CHECK(expected.pixelAt(75, 55).g != 158);
    delegate->calls = 0;
    auto partial = ui::Image::create(360, 240);
    REQUIRE(window.renderInto(partial, table.rowRect(0), 1).has_value());
    CHECK(delegate->calls > 0);
    CHECK_EQ(differentPixels(expected, partial, 0, 32, 250, 62), 0);

    table.clearItemDelegate();
    table.moveColumn(1, 0);
    for (float scale : {1.f, 1.5f, 1.75f}) {
        table.setHorizontalOffset(0);
        const auto before = window.renderToImage(scale);
        table.setHorizontalOffset(50);
        const auto full = window.renderToImage(scale);
        auto slice = window.renderToImage(scale);
        REQUIRE(!before.isNull() && !full.isNull() && !slice.isNull());
        CHECK_EQ(differentPixels(before, full, 0, 0, static_cast<int>(100 * scale) - 1,
                                 static_cast<int>(160 * scale)), 0);
        table.setCurrentRow(0);
        const auto selected = window.renderToImage(scale);
        REQUIRE(window.renderInto(slice, ui::Rect{112, 36, 68, 24}, scale).has_value());
        CHECK_EQ(differentPixels(slice, selected, static_cast<int>(112 * scale), static_cast<int>(36 * scale),
                                 static_cast<int>(180 * scale), static_cast<int>(60 * scale)), 0);
        table.setCurrentRow(-1);
    }
}

TEST_CASE("table.p26.wide_pinned_and_grouped_layout_keeps_model_coordinates") {
    Sheet sheet;
    auto& [window, table, model] = sheet;
    table.setFrozenColumnCount(4);
    table.setHorizontalOffset(100);
    table.setColumnWidth(0, 300);
    table.setSortingEnabled(true);
    window.dispatchMousePress({220, 10});
    window.dispatchMouseRelease({220, 10});
    CHECK_EQ(model->sorted, 0);
    table.beginEdit(1, 1);
    REQUIRE(!table.children().empty());
    CHECK(!table.children().back()->isVisible());
    table.resetColumnWidths();
    CHECK(table.children().back()->isVisible());
    CHECK_EQ(table.horizontalOffset(), 0.f);
    table.cancelEdit();
    table.setModel(std::shared_ptr<ui::ItemModel>{});
    REQUIRE(!window.renderToImage(1).isNull());
    CHECK(table.cellBounds(0, 0).isEmpty());

    auto grouped = std::make_shared<ui::GroupedItemModel>(ui::asItemModel(model), 0);
    table.setModel(grouped);
    table.setMultiSelect(true);
    table.setFrozenColumnCount(1);
    REQUIRE(table.isGroupRow(0));
    table.beginEdit(0, 0);
    table.commitEdit();
    CHECK(model->writes.empty());
    table.setCurrentRow(1);
    table.setFocus();
    window.dispatchKeyPress(ui::Key::Down);
    CHECK_EQ(table.currentRow(), 2);
    REQUIRE(!window.renderToImage(1.5f).isNull());
}
