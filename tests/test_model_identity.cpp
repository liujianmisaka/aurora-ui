#include <cstdio>
import std;
import aurora;
#include "aurora_test.inc"

namespace {
namespace ui = aurora;

struct KeyRows : ui::ItemModel {
    std::vector<std::string> ids{"b", "a", "c"};
    int rowCount() const override { return static_cast<int>(ids.size()); }
    int columnCount() const override { return 1; }
    std::optional<std::string> rowKey(int r) const override {
        if (r < 0 || r >= rowCount()) return {};
        return ids[r];
    }
    std::optional<std::string> data(const ui::ItemIndex& index, ui::ItemRole) const override {
        return rowKey(index.row);
    }
};
} // namespace

TEST_CASE("identity.checked_ranges") {
    auto rows = std::make_shared<KeyRows>();
    ui::ModelCheck monitor(rows);
    rows->ids.insert(rows->ids.begin() + 1, "other");
    rows->notifyRowsInserted(1, 1);
    rows->ids.erase(rows->ids.begin());
    rows->notifyRowsRemoved(0, 1);
    std::rotate(rows->ids.begin(), rows->ids.begin() + 1, rows->ids.end());
    rows->notifyRowsMoved(0, 1, 2);
    rows->notifyCellsChanged({0,0}, {2,0});
    REQUIRE(monitor.ok());
    for (int fault = 0; fault < 5; ++fault) {
        auto bad = std::make_shared<KeyRows>();
        ui::ModelCheck check(bad);
        switch (fault) {
        case 0: bad->ids[1] = "b"; bad->notifyChanged(); break;
        case 1: bad->ids.emplace_back("x"); bad->notifyRowsInserted(0, 1); break;
        case 2: bad->ids.erase(bad->ids.begin()); bad->notifyRowsRemoved(1, 1); break;
        case 3: bad->notifyRowsMoved(0, 1, 3); break;
        case 4: bad->ids[0] = "new"; bad->notifyCellsChanged({0,0},{0,0}); break;
        }
        CHECK(!check.ok());
        CHECK(!check.error().empty());
    }
}

TEST_CASE("identity.hidden_rows_and_tree") {
    auto rows = std::make_shared<KeyRows>();
    auto proxy = std::make_shared<ui::SortFilterProxyModel>(rows);
    auto selection = std::make_shared<ui::ItemSelectionModel>(proxy);
    selection->retainHiddenKeys([rows](auto key) { return rows->rowForKey(key) >= 0; });
    ui::ModelCheck check(proxy, selection);
    const auto connections = selection->currentChanged.size();
    {
        ui::TableView table;
        table.setModel(proxy);
        REQUIRE(table.setSelectionModel(selection));
        ui::TreeView tree;
        REQUIRE(tree.replaceNodes({{"group", "Parent", {{"d:a","A"}, {"d:b","B"}, {"d:c","C"}}}}));
        tree.setSelectionModel(selection, "d:");
        tree.setSelectionModel(selection, "d:");
        int calls = 0;
        ui::ScopedConnection events = selection->currentChanged.connect([&](int) { ++calls; });
        REQUIRE(tree.selectKey("d:b"));
        CHECK_EQ(table.currentRow(), 0);
        CHECK_EQ(calls, 1);
        selection->replaceSelection({0,1}, 0);
        proxy->setSort(0, true);
        REQUIRE(tree.currentNode());
        CHECK_EQ(tree.currentNode()->key(), std::string("d:b"));
        CHECK_EQ(table.currentRow(), 1);
        CHECK_EQ(calls, 2);
        proxy->setFilter([](auto i) { return i.row != 0; });
        CHECK(tree.currentNode() == nullptr);
        CHECK_EQ(table.currentRow(), -1);
        CHECK_EQ(selection->selectedRows().size(), 1u);
        CHECK(selection->hiddenKeys().contains("b"));
        proxy->clearFilter();
        CHECK(selection->hiddenKeys().empty());
        CHECK_EQ(selection->selectedRows().size(), 2u);
        CHECK_EQ(table.currentRow(), -1);
        proxy->setFilter([](auto) { return false; });
        rows->ids.erase(rows->ids.begin());
        rows->notifyRowsRemoved(0,1);
        CHECK(!selection->hiddenKeys().contains("b"));
        CHECK(selection->hiddenKeys().contains("a"));
        proxy->setSource(std::make_shared<KeyRows>());
        CHECK(selection->hiddenKeys().empty());
        proxy->clearFilter();
        table.setCurrentRow(1);
        REQUIRE(tree.currentNode());
        CHECK_EQ(tree.currentNode()->key(), std::string("d:b"));
        proxy->setSource(rows);
        CHECK(!tree.currentNode());
        REQUIRE(check.ok());
    }
    CHECK_EQ(selection->currentChanged.size(), connections);
}

TEST_CASE("identity.targets_reject_stale_writes") {
    auto rows = std::make_shared<KeyRows>();
    auto proxy = std::make_shared<ui::SortFilterProxyModel>(rows);
    std::map<std::string,std::uint64_t> stamps{{"a",1},{"b",2},{"c",3}};
    auto lookup = [&](std::string_view id) -> std::optional<std::uint64_t> {
        auto it = stamps.find(std::string(id));
        if (it == stamps.end()) return {};
        return it->second;
    };
    std::vector<std::string> keys{"b","a"};
    auto preview = ui::ItemTargets::capture(*proxy, keys, lookup);
    REQUIRE(preview);
    proxy->setSort(0,true);
    proxy->setFilter([](auto) { return false; });
    stamps["c"]++;
    CHECK(preview->current(*proxy, lookup));
    CHECK_EQ(preview->keys().front(), std::string("b"));
    stamps["b"]++;
    CHECK(!preview->current(*proxy, lookup));
    preview = ui::ItemTargets::capture(*proxy, keys, lookup);
    REQUIRE(preview);
    CHECK(!preview->current(*rows, lookup));
    proxy->setSource(std::make_shared<KeyRows>());
    CHECK(!preview->current(*proxy, lookup));
    preview = ui::ItemTargets::capture(*proxy, keys, lookup);
    REQUIRE(preview);
    proxy->source()->notifyReset();
    CHECK(!preview->current(*proxy, lookup));
    keys[1] = "b";
    CHECK(!ui::ItemTargets::capture(*proxy, keys, lookup));
    stamps.erase("b");
    CHECK(!ui::ItemTargets::capture(*proxy, keys, lookup));
}
