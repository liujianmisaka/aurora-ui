#include <cstdio>
import std;
import aurora;
#include "aurora_test.inc"

namespace {
namespace ui = aurora;

struct Sites final : ui::ItemModel {
    struct Site { std::string id, name; };
    std::vector<Site> sites{{"ac-1", "West"}, {"ac-2", "South"}, {"ac-3", "East"}, {"ac-4", "Zulu"}};
    int writes = 0;
    bool keyed = true;
    int rowCount() const override { return static_cast<int>(sites.size()); }
    int columnCount() const override { return 1; }
    std::optional<std::string> rowKey(int row) const override {
        if (!keyed || row < 0 || row >= rowCount()) return {};
        return sites[row].id;
    }
    std::optional<std::string> data(const ui::ItemIndex& i, ui::ItemRole role) const override {
        if (!i.isValid() || i.row >= rowCount() || i.column != 0 ||
            (role != ui::ItemRole::Display && role != ui::ItemRole::Edit)) return {};
        return sites[i.row].name;
    }
    bool setData(const ui::ItemIndex& i, ui::ItemRole role, std::string value) override {
        if (role != ui::ItemRole::Edit || !data(i, role)) return false;
        ++writes;
        sites[i.row].name = std::move(value);
        notifyCellsChanged(i, i);
        return true;
    }
};

TEST_CASE("identity.p27.history_cannot_follow_a_reused_proxy_to_another_dataset") {
    for (bool redo : {false, true}) {
        auto a = std::make_shared<Sites>();
        auto b = std::make_shared<Sites>();
        auto proxy = std::make_shared<ui::SortFilterProxyModel>(a);
        ui::UndoStack stack;
        REQUIRE(ui::editItem(stack, proxy, {0, 0}, "North"));
        if (redo) REQUIRE(stack.undo());
        b->sites[0].name = redo ? "West" : "North";
        proxy->setSource(b);
        CHECK(!(redo ? stack.redo() : stack.undo()));
        CHECK_EQ(b->writes, 0);
        CHECK_EQ(b->sites[0].name, redo ? "West" : "North");
        CHECK_EQ(stack.canRedo(), redo);
        CHECK_EQ(stack.canUndo(), !redo);
        proxy->setSource(a);
        CHECK(!(redo ? stack.redo() : stack.undo()));
        CHECK_EQ(a->writes, redo ? 2 : 1);
    }
}

TEST_CASE("identity.p27.nested_history_expires_before_source_reset_callbacks") {
    auto source = std::make_shared<Sites>();
    ui::UndoStack stack;
    int callbacks = 0;
    source->reset.connect([&] {
        ++callbacks;
        CHECK(!stack.undo());
        CHECK_EQ(source->writes, 1);
    });
    auto inner = std::make_shared<ui::SortFilterProxyModel>(source);
    auto outer = std::make_shared<ui::SortFilterProxyModel>(inner);
    auto groups = std::make_shared<ui::GroupedItemModel>(outer, 0);
    REQUIRE(ui::editItem(stack, groups, {groups->rowForKey("ac-1"), 0}, "North"));
    source->notifyReset();
    CHECK_EQ(callbacks, 1);
    CHECK_EQ(source->sites[0].name, "North");
    CHECK(!stack.undo());
    CHECK(stack.canUndo());
}

TEST_CASE("identity.p27.history_survives_projection_changes_and_not_destruction") {
    ui::UndoStack stack;
    auto source = std::make_shared<Sites>();
    auto view = std::make_shared<ui::SortFilterProxyModel>(source);
    REQUIRE(ui::editItem(stack, view, {0, 0}, "North"));
    view->setSort(0, true);
    CHECK_EQ(view->rowForKey("ac-1"), 1);
    source->notifyChanged();
    CHECK(stack.undo());
    CHECK_EQ(source->sites[0].name, "West");
    CHECK_EQ(source->writes, 2);
    CHECK(stack.redo());
    CHECK_EQ(source->writes, 3);
    view->setFilter([](auto i) { return i.row != 0; });
    CHECK(!stack.undo());
    CHECK(stack.canUndo());
    view->clearFilter();
    CHECK(stack.undo());
    CHECK_EQ(source->writes, 4);
    std::weak_ptr<ui::ItemModel> lifetime = view;
    view.reset();
    CHECK(lifetime.expired());
    CHECK(!stack.redo());
    CHECK(stack.canRedo());
}

TEST_CASE("identity.p27.legacy_reset_survives_filter_page_and_adapter_round_trips") {
    struct Legacy final : ui::TableModel {
        std::string value = "West";
        int writes = 0;
        int rowCount() const override { return 1; }
        int columnCount() const override { return 1; }
        std::optional<std::string> rowKey(int) const override { return "ac-1"; }
        std::string cellText(int, int) const override { return value; }
        bool setCellText(int, int, std::string s) override {
            ++writes;
            value = std::move(s);
            notifyChanged();
            return true;
        }
    };
    for (int route = 0; route < 4; ++route) {
        auto legacy = std::make_shared<Legacy>();
        auto page = std::make_shared<ui::PagedTableModel>(legacy, 2);
        auto filter = std::make_shared<ui::FilteredTableModel>(page);
        std::shared_ptr<ui::TableModel> table = route == 0 ?
            std::static_pointer_cast<ui::TableModel>(legacy) : filter;
        auto items = ui::asItemModel(table);
        auto roundTrip = ui::asItemModel(ui::asTableModel(items));
        ui::UndoStack stack;
        REQUIRE(ui::editItem(stack, roundTrip, {0, 0}, "North"));
        int notifications = 0;
        table->changed.connect([&] { ++notifications; });
        ui::ItemSelectionModel selection(roundTrip);
        selection.selectRow(0);
        auto replacement = std::make_shared<Legacy>();
        replacement->value = "North";
        if (route == 2) page->setSource(replacement);
        else if (route == 3) filter->setSource(replacement);
        else legacy->notifyReset();
        CHECK_EQ(notifications, 1);
        CHECK_EQ(selection.currentRow(), -1);
        CHECK(selection.selectedRows().empty());
        CHECK(!stack.undo());
        CHECK_EQ(legacy->writes, 1);
        CHECK_EQ(replacement->writes, 0);
    }
}

TEST_CASE("identity.p27.edit_role_rejection_must_not_retry_display_on_a_replacement") {
    struct DisplayOnly final : ui::ItemModel {
        std::array<std::string, 2> ids{"ac-1", "ac-2"};
        int editAttempts = 0;
        std::vector<std::string> written;
        std::function<void()> rejecting;
        int rowCount() const override { return 2; }
        int columnCount() const override { return 1; }
        std::optional<std::string> rowKey(int row) const override { return ids.at(row); }
        std::optional<std::string> data(const ui::ItemIndex& i, ui::ItemRole) const override {
            return rowKey(i.row);
        }
        bool setData(const ui::ItemIndex& i, ui::ItemRole role, std::string) override {
            if (role == ui::ItemRole::Display) {
                written.push_back(ids.at(i.row));
                return true;
            }
            ++editAttempts;
            if (rejecting) rejecting();
            return false;
        }
    };
    for (int mode = 0; mode < 3; ++mode) {
        auto first = std::make_shared<DisplayOnly>();
        auto other = std::make_shared<DisplayOnly>();
        auto proxy = std::make_shared<ui::SortFilterProxyModel>(first);
        auto table = ui::asTableModel(proxy);
        if (mode == 1) first->rejecting = [&] {
            std::swap(first->ids[0], first->ids[1]);
            first->notifyRowsMoved(1, 1, 0);
        };
        if (mode == 2) first->rejecting = [&] { proxy->setSource(other); };
        CHECK_EQ(table->setCellText(0, 0, "requested"), mode == 0);
        CHECK_EQ(first->editAttempts, 1);
        if (mode == 0) CHECK(first->written == std::vector<std::string>{"ac-1"});
        else CHECK(first->written.empty());
        CHECK(other->written.empty());
    }
}

TEST_CASE("identity.p27.edit_signal_keeps_submission_coordinates_after_sort_or_filter") {
    for (bool hide : {false, true}) {
        auto source = std::make_shared<Sites>();
        auto proxy = std::make_shared<ui::SortFilterProxyModel>(source);
        proxy->setSort(0, true);
        if (hide) proxy->setFilter([&](auto i) { return source->sites[i.row].name != "North"; });
        ui::Window window(ui::WindowOptions{});
        auto& view = window.content().emplaceChild<ui::TableView>();
        view.setGeometry({0, 0, 300, 160});
        view.setModel(proxy);
        view.setEditable(true);
        const int submitted = proxy->rowForKey("ac-1");
        REQUIRE(submitted == 2);
        int commits = 0;
        view.cellEdited.connect([&](int row, int col, std::string value) {
            ++commits;
            CHECK_EQ(row, submitted);
            CHECK_EQ(col, 0);
            CHECK_EQ(value, "North");
        });
        view.beginEdit(submitted, 0);
        REQUIRE(!view.children().empty());
        auto* editor = dynamic_cast<ui::TextBox*>(view.children().back());
        REQUIRE(editor);
        editor->setText("North");
        view.commitEdit();
        CHECK_EQ(commits, 1);
        CHECK_EQ(source->writes, 1);
        CHECK_EQ(source->sites[0].name, "North");
        CHECK_EQ(source->sites[1].name, "South");
        CHECK_EQ(view.currentRow(), hide ? -1 : 1);
        CHECK_EQ(proxy->rowForKey("ac-1"), hide ? -1 : 1);
        CHECK(proxy->rowKey(submitted) != "ac-1");
    }
}


TEST_CASE("identity.p27.reset_forgets_range_anchor_in_each_shared_view") {
    auto source = std::make_shared<Sites>();
    auto proxy = std::make_shared<ui::SortFilterProxyModel>(source);
    ui::TableView first, second;
    first.setModel(proxy);
    second.setModel(proxy);
    first.setMultiSelect(true);
    second.setMultiSelect(true);
    auto selection = first.selectionModel();
    REQUIRE(second.setSelectionModel(selection));
    first.selectRow(0);
    second.selectRow(1);
    proxy->setSort(0, true);
    first.selectRow(3, ui::Modifier::Shift);
    CHECK(selection->selectedRows() == std::vector<int>({2, 3}));
    for (auto* view : {&first, &second}) {
        view->selectRow(0);
        source->notifyReset();
        CHECK_EQ(first.currentRow(), -1);
        CHECK_EQ(second.currentRow(), -1);
        CHECK(selection->selectedRows().empty());
        view->selectRow(3, ui::Modifier::Shift);
        CHECK(selection->selectedRows() == std::vector<int>{3});
        CHECK_EQ(first.currentRow(), 3);
        CHECK_EQ(second.currentRow(), 3);
    }
}

TEST_CASE("identity.p27.active_editor_cannot_submit_during_source_reset") {
    auto source = std::make_shared<Sites>();
    ui::Window window(ui::WindowOptions{});
    auto& view = window.content().emplaceChild<ui::TableView>();
    for (bool legacy : {false, true}) {
        ui::ScopedConnection reset = source->reset.connect([&] { view.commitEdit(); });
        auto proxy = std::make_shared<ui::SortFilterProxyModel>(source);
        if (legacy) view.setModel(ui::asTableModel(proxy));
        else view.setModel(proxy);
        view.setGeometry({0, 0, 320, 200});
        view.setEditable(true);
        view.beginEdit(0, 0);
        REQUIRE(!view.children().empty());
        auto* box = dynamic_cast<ui::TextBox*>(view.children().back());
        REQUIRE(box);
        box->setText("discarded");
        source->notifyReset();
        CHECK_EQ(source->writes, 0);
        CHECK_EQ(source->sites[0].name, "West");
    }
}

TEST_CASE("identity.p27.legacy_reset_invalidates_inflight_editor_and_anchor") {
    struct Legacy final : ui::TableModel {
        int writes = 0;
        int rowCount() const override { return 4; }
        int columnCount() const override { return 1; }
        std::optional<std::string> rowKey(int row) const override { return std::to_string(row); }
        std::string cellText(int, int) const override { return "West"; }
        bool setCellText(int, int, std::string) override {
            ++writes;
            return true;
        }
    };
    auto source = std::make_shared<Legacy>();
    ui::Window window(ui::WindowOptions{});
    auto& view = window.content().emplaceChild<ui::TableView>();
    ui::ScopedConnection reset = source->changed.connect([&] { view.commitEdit(); });
    view.setModel(source);
    view.setGeometry({0, 0, 320, 200});
    view.setMultiSelect(true);
    view.setEditable(true);
    view.selectRow(0);
    view.beginEdit(0, 0);
    REQUIRE(!view.children().empty());
    auto* box = dynamic_cast<ui::TextBox*>(view.children().back());
    REQUIRE(box);
    box->setText("discarded");
    source->notifyReset();
    CHECK_EQ(source->writes, 0);
    CHECK_EQ(view.currentRow(), -1);
    view.selectRow(3, ui::Modifier::Shift);
    CHECK(view.selectionModel()->selectedRows() == std::vector<int>{3});
}
}  // namespace
