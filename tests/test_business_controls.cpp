#include <cstdio>
import std;
import aurora;
#include "aurora_test.inc"

namespace {
namespace ui = aurora;

struct Rows38 : ui::TableModel {
    std::vector<std::string> names{"Delta", "Alpha", "Beta"};
    std::string edited;
    int rowCount() const override { return 3; }
    int columnCount() const override { return 2; }
    std::string cellText(int row, int column) const override { return column ? "55" : names.at(row); }
    std::optional<std::string> rowKey(int row) const override {
        if (row < 0 || row >= rowCount())
            return {};
        return names[row];
    }
    bool setCellText(int row, int column, std::string text) override {
        if (column != 1)
            return false;
        edited = names.at(row) + text;
        return true;
    }
};
} // namespace

TEST_CASE("business.combo_stable_search") {
    ui::Window w({.title = "choices", .size = {360, 220}});
    auto& combo = w.content().emplaceChild<ui::ComboBox>();
    combo.setGeometry({8, 8, 260, 34});
    combo.setSearchable(true);
    REQUIRE(combo.replaceChoices({{"1", "East"}, {"2", "设备"}, {"3", "设备"}}));
    combo.setCurrentIndex(2);
    CHECK_EQ(combo.matchingChoices("设备").size(), 2u);
    CHECK_EQ(combo.matchingChoices("EAST").at(0), 0);
    CHECK(!combo.replaceChoices({{"one", "A"}, {"one", "B"}}));
    CHECK_EQ(combo.currentValue(), std::string("3"));
    REQUIRE(combo.replaceChoices({{"3", "设备"}, {"1", "East"}, {"2", "设备"}}));
    CHECK_EQ(combo.currentIndex(), 0);
    CHECK_EQ(combo.currentValue(), std::string("3"));
    CHECK_EQ(combo.accessibility().text(), std::string("设备"));
    auto* app = ui::Application::instance();
    REQUIRE(app);
    {
        combo.setFocus();
        w.dispatchKeyPress(ui::Key::F4);
        ui::Window* popup = nullptr;
        for (auto* p : app->windows())
            if (p->content().findByName("Search choices"))
                popup = p;
        REQUIRE(popup);
        popup->dispatchTextInput("设备");
        popup->dispatchKeyPress(ui::Key::Down);
        popup->dispatchKeyPress(ui::Key::Escape);
        CHECK(!popup->isVisible());
        CHECK_EQ(combo.currentValue(), std::string("3"));

        auto& other = w.content().emplaceChild<ui::ComboBox>();
        other.setGeometry({8, 60, 260, 34});
        other.setSearchable(true);
        REQUIRE(other.replaceChoices({{"1", "East"}, {"2", "设备"}, {"3", "设备"}}));
        other.setCurrentIndex(0);
        other.setFocus();
        w.dispatchKeyPress(ui::Key::F4);
        ui::Window* second = nullptr;
        for (auto* p : app->windows())
            if (p != popup && p->content().findByName("Search choices"))
                second = p;
        REQUIRE(second);
        second->dispatchTextInput("设备");
        second->dispatchKeyPress(ui::Key::Down);
        second->dispatchKeyPress(ui::Key::Enter);
        CHECK_EQ(other.currentValue(), std::string("3"));
        REQUIRE(other.replaceChoices({{"3", "设备"}, {"1", "East"}, {"2", "设备"}}));
        CHECK_EQ(other.currentIndex(), 0);
    }
}

TEST_CASE("business.numeric_paste_blur_and_submit") {
    ui::Window w({.title = "range", .size = {360, 220}});
    auto& box = w.content().emplaceChild<ui::TextBox>("75");
    auto& other = w.content().emplaceChild<ui::Button>("Other");
    box.setGeometry({6, 6, 100, 32});
    other.setGeometry({6, 50, 100, 32});
    REQUIRE(box.setNumericInput(ui::NumericInput{1, 100, true, true, "%"}));
    CHECK(!box.setNumericInput(ui::NumericInput{2, 1}));
    box.setFocus();
    box.selectRange(0, 2);
    for (auto s : {"0", "101", "2.5", "23%", "1x", "42\n", "-3"}) {
        CHECK(!box.pasteText(s));
        CHECK_EQ(box.text(), std::string("75"));
        CHECK(!box.inputError().empty());
    }
    CHECK(box.pasteText("100"));
    CHECK_EQ(box.text(), std::string("100"));
    CHECK(box.inputError().empty());
    box.selectRange(1, 3);
    CHECK(box.pasteText("2"));
    CHECK_EQ(box.text(), std::string("12"));
    box.setMaxLength(2);
    box.selectRange(0, 2);
    CHECK(!box.pasteText("100"));
    CHECK_EQ(box.text(), std::string("12"));
    box.setText("");
    CHECK(box.inputError().empty());
    other.setFocus();
    auto error = box.inputError();
    CHECK(!error.empty());
    box.setFocus();
    int submits = 0;
    box.submitted.connect([&] { ++submits; });
    w.dispatchKeyPress(ui::Key::Enter);
    CHECK_EQ(submits, 0);
    CHECK_EQ(box.inputError(), error);
    box.setText("1");
    w.dispatchKeyPress(ui::Key::Enter);
    CHECK_EQ(submits, 1);
    CHECK_EQ(box.accessibility().text(), std::string("1"));
    (void)w.renderToImage();
}

TEST_CASE("business.tree_check_state") {
    ui::Window w({.title = "tree", .size = {400, 280}});
    auto& tree = w.content().emplaceChild<ui::TreeView>();
    tree.setGeometry({0, 0, 364, 240});
    tree.setCheckable(true);
    tree.root().setExpanded(true);
    REQUIRE(
        tree.replaceNodes({{"g", "Group", {{"a", "A"}, {"b", "B"}, {"c", "C", {}, false, false}}, true}}));
    REQUIRE(tree.selectKey("g"));
    tree.setFocus();
    auto* g = tree.currentNode();
    int changes = 0;
    tree.checksChanged.connect([&] { ++changes; });
    w.dispatchKeyPress(ui::Key::Space);
    CHECK(g->checkState() == ui::TreeCheckState::Checked);
    CHECK_EQ(tree.checkedKeys().size(), 2u);
    w.dispatchKeyPress(ui::Key::Down);
    w.dispatchKeyPress(ui::Key::Space);
    CHECK(g->checkState() == ui::TreeCheckState::Partial);
    CHECK_EQ(tree.checkedKeys().at(0), std::string("b"));
    REQUIRE(tree.selectKey("c"));
    w.dispatchKeyPress(ui::Key::Space);
    CHECK_EQ(changes, 2);
    CHECK(tree.currentNode()->checkState() == ui::TreeCheckState::Disabled);
    CHECK(tree.setNodeEnabled(*g, false));
    CHECK(tree.checkedKeys().empty());
    CHECK(!tree.setChecked(*tree.findNode("a"), true));
    CHECK(tree.setNodeEnabled(*g, true));
    CHECK(tree.setChecked(tree.root(), false));
    CHECK(tree.checkedKeys().empty());
    (void)w.renderToImage();
}

TEST_CASE("business.mapped_filter_state_edit_identity") {
    ui::Window w({.title = "table", .size = {420, 260}});
    auto& table = w.content().emplaceChild<ui::TableView>();
    table.setGeometry({0, 0, 400, 240});
    table.setEditable(true);
    table.setColumnReorderEnabled(true);
    table.setSortingEnabled(true);
    auto source = std::make_shared<Rows38>();
    std::vector<std::string> keys{"name", "limit"};
    REQUIRE(table.setColumnSpecs({{"name", "Name", 150, ui::TextHAlign::Left, false, true},
                                  {"limit", "Limit", 100, ui::TextHAlign::Left, true, true}}));
    REQUIRE(table.setMappedModel(source, keys));
    (void)w.renderToImage();
    w.dispatchMousePress({45, 15});
    w.dispatchMouseRelease({45, 15});
    CHECK_EQ(table.sortColumn(), 0);
    w.dispatchMousePress({45, 15});
    w.dispatchMouseMove({175, 15});
    w.dispatchMouseRelease({175, 15});
    CHECK_EQ(table.columnOrder().at(0), 1);
    table.resetColumnOrder();
    auto before = table.saveColumnState();
    CHECK(!table.setColumnFilter("unknown", "bad"));
    REQUIRE(table.setColumnFilter("name", "ta"));
    CHECK_EQ(table.model()->rowCount(), 2);
    REQUIRE(table.setColumnFilter("limit", "9"));
    CHECK_EQ(table.model()->rowCount(), 0);
    REQUIRE(table.setColumnFilter("limit", ""));
    table.setFocus();
    w.dispatchKeyPress(ui::Key::Left, ui::Modifier::Control);
    table.setColumnWidth(1, 123);
    auto state = table.saveColumnState();
    REQUIRE(table.restoreColumnState(before));
    CHECK_EQ(table.columnOrder().at(0), 0);
    CHECK(!table.restoreColumnState("columns1 name 40 name 80"));
    CHECK(!table.restoreColumnState("columns1 limit 50 name -2"));
    CHECK_EQ(table.saveColumnState(), before);
    REQUIRE(table.restoreColumnState(state));
    CHECK_EQ(table.columnOrder().at(0), 1);
    CHECK_EQ(table.columnWidth(1), 123.0f);
    table.setCurrentRow(1);
    table.setFocus();
    w.dispatchKeyPress(ui::Key::F2);
    auto* editor = dynamic_cast<ui::TextBox*>(w.focusWidget());
    REQUIRE(editor);
    editor->setText("87");
    w.dispatchKeyPress(ui::Key::Enter);
    CHECK_EQ(source->edited, std::string("Beta87"));
    table.setFocus();
    w.dispatchKeyPress(ui::Key::F2);
    w.dispatchKeyPress(ui::Key::Escape);
    CHECK(w.focusWidget() == &table);
    REQUIRE(table.setColumnFilter("name", ""));
    CHECK_EQ(table.model()->rowCount(), 3);
}

TEST_CASE("business.resources") {
    auto source = R"(panel
  combobox name=group searchable=true choices="one;East|two;East" value=two
  treeview name=tree checkable=true nodes="A/B|A/C" checkedNodes=A disabledNodes=A/C
  textbox name=percent minimum=1 maximum=100 required=true integer=true unit=%
  tableview name=table reorder=true multi=true editable=true)";
    ui::UiRegistry registry;
    CHECK(registry.diagnostics(source).empty());
    CHECK(!registry.diagnostics("textbox unit=% minimum=1").empty());
    auto node = ui::UiResource::parse(source);
    REQUIRE(node);
    auto built = registry.build(node->root());
    REQUIRE(built);
    CHECK(dynamic_cast<ui::ComboBox&>(*(*built)->findByName("group")).isSearchable());
    auto& tree = dynamic_cast<ui::TreeView&>(*(*built)->findByName("tree"));
    CHECK(tree.isCheckable());
    REQUIRE(tree.checkedKeys().size() == 1);
    CHECK_EQ(tree.checkedKeys().front(), std::string("A/B"));
    CHECK(!registry.diagnostics("treeview checkable=true nodes=A disabledNodes=B").empty());
    CHECK(dynamic_cast<ui::TableView&>(*(*built)->findByName("table")).isColumnReorderEnabled());
    auto& box = dynamic_cast<ui::TextBox&>(*(*built)->findByName("percent"));
    CHECK_EQ(box.numericInput()->unit, std::string("%"));
    CHECK(!box.validateInput());
}
