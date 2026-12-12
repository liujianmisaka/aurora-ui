#include <cstdio>
import std;
import aurora;
#include "aurora_test.inc"

namespace {
namespace ui = aurora;

struct Devices final : ui::ItemModel {
    struct Record { std::string id, name, state; };
    std::vector<Record> rows{{"d1", "B", "on"}, {"d2", "A", "off"}, {"d3", "C", "on"}};
    mutable int reads = 0;
    int writes = 0;
    int rowCount() const override { return static_cast<int>(rows.size()); }
    int columnCount() const override { return 2; }
    std::optional<std::string> rowKey(int row) const override {
        if (row < 0 || row >= rowCount()) return {};
        return rows[row].id;
    }
    std::optional<std::string> data(const ui::ItemIndex& i, ui::ItemRole role) const override {
        if (!i.isValid() || i.row >= rowCount() || i.column > 1 || role != ui::ItemRole::Display)
            return {};
        if (i.column == 0) ++reads;
        return i.column == 0 ? rows[i.row].name : rows[i.row].state;
    }
    bool setData(const ui::ItemIndex& i, ui::ItemRole, std::string value) override {
        ++writes;
        (i.column == 0 ? rows[i.row].name : rows[i.row].state) = std::move(value);
        notifyCellsChanged(i, i);
        return true;
    }
};

TEST_CASE("records.p20.stable_selection_in_two_tables") {
    auto devices = std::make_shared<Devices>();
    auto sorted = std::make_shared<ui::SortFilterProxyModel>(devices);
    ui::TableView a, b;
    a.setModel(sorted);
    b.setModel(sorted);
    auto selection = a.selectionModel();
    REQUIRE(b.setSelectionModel(selection).has_value());
    selection->selectRow(2);
    selection->selectRow(0);
    sorted->setSort(0, true);
    CHECK(a.currentRow() == 1);
    CHECK(b.currentRow() == 1);
    CHECK(selection->isRowSelected(1));
    CHECK(!selection->isRowSelected(0));
    sorted->setFilter([](auto i) { return i.row != 2; });
    CHECK(selection->selectedRows().size() == 1);
    CHECK(a.currentRow() == 1);
    sorted->setFilter([](auto i) { return i.row == 1; });
    CHECK(a.currentRow() == -1);
    CHECK(b.currentRow() == -1);
    CHECK(selection->selectedRows().empty());
    sorted->clearFilter();
    CHECK(b.currentRow() == -1);
}
}  // namespace

TEST_CASE("records.p20.insert_move_remove_and_reentrant_validation") {
    auto devices = std::make_shared<Devices>();
    auto sorted = std::make_shared<ui::SortFilterProxyModel>(devices);
    ui::TableView table;
    table.setModel(sorted);
    table.setEditable(true);
    table.selectionModel()->selectRow(2);
    devices->rows.insert(devices->rows.begin(), {"d0", "B", "off"});
    devices->notifyRowsInserted(0, 1);
    CHECK(table.currentRow() == 3);
    std::rotate(devices->rows.begin(), devices->rows.end() - 1, devices->rows.end());
    devices->notifyRowsMoved(3, 1, 0);
    CHECK(table.currentRow() == 0);
    auto bridge = ui::asItemModel(ui::asTableModel(sorted));
    CHECK(bridge->rowKey(0) == "d3");
    sorted->setSort(0, false);
    CHECK(sorted->rowForKey("d0") == 1);
    CHECK(sorted->rowForKey("d1") == 2);
    table.setCellEditValidator([&](int, int, std::string_view) {
        devices->rows.erase(devices->rows.begin());
        devices->notifyRowsRemoved(0, 1);
        return true;
    });
    table.beginEdit(0, 0);
    table.commitEdit();
    CHECK(devices->writes == 0);
    CHECK(table.currentRow() == -1);
    CHECK(table.selectionModel()->selectedRows().empty());
}

TEST_CASE("records.p20.single_cell_updates_in_100k") {
    auto devices = std::make_shared<Devices>();
    for (int i = 3; i < 100000; ++i)
        devices->rows.push_back({"k" + std::to_string(i), "M", "on"});
    auto proxy = std::make_shared<ui::SortFilterProxyModel>(devices);
    int tested = 0;
    proxy->setFilter([&](auto i) { ++tested; return devices->rows[i.row].state != "hidden"; });
    proxy->setSort(0, true);
    ui::ItemSelectionModel selection(proxy);
    selection.selectRow(1);
    int updates = 0;
    ui::ItemChange change;
    proxy->changed.connect([&] { ++updates; change = proxy->activeChange(); });
    devices->reads = tested = 0;
    devices->setData({0, 1}, ui::ItemRole::Edit, "off");
    CHECK(updates == 1);
    CHECK(change.kind == ui::ItemChangeKind::Cells);
    CHECK(change.firstRow == 1);
    CHECK(change.firstColumn == 1);
    CHECK(devices->reads == 0);
    CHECK(tested == 1);
    devices->setData({0, 0}, ui::ItemRole::Edit, "Z");
    CHECK(updates == 2);
    CHECK(devices->reads == 1);
    CHECK(tested == 2);
    CHECK(selection.currentRow() == 99999);
    CHECK(proxy->sourceRow(99999) == 0);
    devices->notifyCellsChanged({0, 0}, {0, 0}, ui::ItemRole::ToolTip);
    CHECK(devices->reads == 1);
    devices->setData({0, 1}, ui::ItemRole::Edit, "hidden");
    CHECK(selection.currentRow() == -1);
    CHECK(proxy->rowCount() == 99999);
    devices->setData({0, 1}, ui::ItemRole::Edit, "on");
    CHECK(proxy->rowForKey("d1") == 99999);
    CHECK(selection.currentRow() == -1);
    devices->rows.erase(devices->rows.begin());
    devices->notifyRowsRemoved(0, 1);
    CHECK(devices->reads <= 2);
    CHECK(proxy->rowForKey("d1") == -1);
    CHECK(proxy->sourceRow(0) == 0);
}

TEST_CASE("records.p20.incremental_matches_fresh_projection") {
    auto devices = std::make_shared<Devices>();
    auto proxy = std::make_shared<ui::SortFilterProxyModel>(devices);
    auto filter = [&](ui::ItemIndex i) { return i.row % 4 != 2 && devices->rows[i.row].state == "on"; };
    proxy->setFilter(filter);
    proxy->setSort(0, false);
    auto outer = std::make_shared<ui::SortFilterProxyModel>(proxy);
    outer->setSort(0, true);
    auto pages = std::make_shared<ui::PagedTableModel>(ui::asTableModel(outer), 10);
    auto bridged = ui::asItemModel(pages);
    std::mt19937 random(237);
    for (int i = 0; i < 120; ++i) {
        const int size = devices->rowCount();
        const int row = static_cast<int>(random() % size);
        auto& rows = devices->rows;
        switch (i % 6) {
        case 0: case 1:
            rows.insert(rows.begin() + row, Devices::Record{std::to_string(i), "E", "on"});
            devices->notifyRowsInserted(row, 1);
            break;
        case 2:
            rows.erase(rows.begin() + row);
            devices->notifyRowsRemoved(row, 1);
            break;
        case 3: {
            const int to = static_cast<int>(random() % size);
            const auto entry = rows[row];
            rows.erase(rows.begin() + row);
            rows.insert(rows.begin() + to, entry);
            devices->notifyRowsMoved(row, 1, to);
            break;
        }
        case 4:
            devices->setData({row, 0}, ui::ItemRole::Edit, std::to_string(random() % 4));
            break;
        default:
            rows[0].state = "off";
            rows[1].name = "X";
            devices->notifyCellsChanged({0, 0}, {1, 1});
            break;
        }
        auto fresh = std::make_shared<ui::SortFilterProxyModel>(devices);
        fresh->setFilter(filter);
        fresh->setSort(0, false);
        ui::SortFilterProxyModel reference(fresh);
        reference.setSort(0, true);
        bool equal = reference.rowCount() == outer->rowCount();
        for (int r = 0; r < reference.rowCount(); ++r) {
            equal &= outer->rowKey(r) == reference.rowKey(r) && outer->rowForKey(*reference.rowKey(r)) == r;
            if (r < 10) equal &= bridged->rowKey(r) == reference.rowKey(r);
        }
        REQUIRE(equal);
    }
}

TEST_CASE("records.p20.undo_uses_keys_and_refuses_conflicts") {
    auto devices = std::make_shared<Devices>();
    auto sorted = std::make_shared<ui::SortFilterProxyModel>(devices);
    sorted->setSort(0, true);
    ui::UndoStack stack;
    REQUIRE(ui::editItem(stack, sorted, {1, 0}, "Z"));
    CHECK(sorted->rowForKey("d1") == 2);
    CHECK(stack.undo());
    CHECK(devices->rows[0].name == "B");
    CHECK(stack.redo());
    devices->setData({0, 0}, ui::ItemRole::Edit, "remote");
    CHECK(!stack.undo());
    CHECK(stack.canUndo());
    devices->rows.erase(devices->rows.begin());
    devices->notifyRowsRemoved(0, 1);
    CHECK(!stack.undo());
    CHECK(devices->rows[0].name == "A");
}

TEST_CASE("records.p21.grouped_mouse_range_and_relocation") {
    auto devices = std::make_shared<Devices>();
    auto grouped = std::make_shared<ui::GroupedItemModel>(devices, 1);
    REQUIRE(grouped->rowCount() == 5);
    CHECK(grouped->isGroup(0));
    CHECK(grouped->isGroup(2));
    CHECK(!grouped->setData({0, 0}, ui::ItemRole::Edit, "bad"));
    ui::Window window(ui::WindowOptions{});
    auto& table = window.content().emplaceChild<ui::TableView>();
    table.setGeometry({0, 0, 400, 300});
    table.setModel(grouped);
    table.setMultiSelect(true);
    const auto click = [&](int row, ui::Modifier mods = ui::Modifier::None) {
        const auto bounds = table.rowRect(row);
        ui::Point pos{50, bounds.y + 10};
        window.dispatchMousePress(pos, ui::MouseButton::Left, mods);
        window.dispatchMouseRelease(pos);
    };
    click(1);
    click(4, ui::Modifier::Shift);
    CHECK(table.selectionModel()->selectedRows() == std::vector<int>({1, 3, 4}));
    click(3, ui::Modifier::Control);
    CHECK(!table.selectionModel()->isRowSelected(3));
    window.dispatchKeyPress(ui::Key::A, ui::Modifier::Control);
    CHECK(table.selectionModel()->selectedRows().size() == 3);
    click(2);
    CHECK(grouped->rowCount() == 3);
    CHECK(table.selectionModel()->selectedRows() == std::vector<int>({1}));
    click(2);
    click(4);
    devices->setData({2, 1}, ui::ItemRole::Edit, "off");
    CHECK(grouped->rowKey(table.currentRow()) == "d3");
    CHECK(table.currentRow() == 2);
    CHECK(!window.renderToImage().isNull());
}
