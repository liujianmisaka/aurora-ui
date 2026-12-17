#include <cstdio>

import std;
import aurora;

#include "aurora_test.inc"

// Model/view and tree widget integration tests.

namespace {

namespace ui = aurora;

ui::WindowOptions makeOptions() {
    return ui::WindowOptions{
        .title = "Aurora UI model/view test window",
        .size = {520.0f, 420.0f},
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

class TestTableModel final : public ui::TableModel {
public:
    [[nodiscard]] int rowCount() const override { return rows; }
    [[nodiscard]] int columnCount() const override { return 2; }
    [[nodiscard]] std::string cellText(int row, int column) const override {
        return std::to_string(row) + ":" + std::to_string(column);
    }
    [[nodiscard]] std::string headerText(int column) const override {
        return column == 0 ? "Name" : "Value";
    }
    int rows = 3;
};

}  // namespace

TEST_CASE("table_view.model_changed_refreshes_view") {
    ui::Window window(makeOptions());
    auto& table = window.content().emplaceChild<ui::TableView>();
    table.setGeometry({10.0f, 10.0f, 400.0f, 300.0f});
    auto model = std::make_shared<TestTableModel>();
    table.setModel(model);
    table.setCurrentRow(2);
    CHECK_EQ(table.currentRow(), 2);

    model->rows = 1;
    model->notifyChanged();
    CHECK_EQ(table.currentRow(), 0);
    const ui::Image image = window.renderToImage(1.0f);
    CHECK(!image.isNull());
}

TEST_CASE("table_view.model_and_selection") {
    ui::Window window(makeOptions());
    auto& table = window.content().emplaceChild<ui::TableView>();
    table.setGeometry({10.0f, 10.0f, 400.0f, 300.0f});

    auto model = std::make_shared<TestTableModel>();
    table.setModel(model);
    CHECK(table.model() == model);
    CHECK_EQ(table.currentRow(), -1);

    int changes = 0;
    int last_row = -1;
    ui::Connection connection = table.currentChanged.connect([&](int row) {
        ++changes;
        last_row = row;
    });
    CHECK(connection.connected());

    table.setCurrentRow(1);
    CHECK_EQ(table.currentRow(), 1);
    CHECK_EQ(changes, 1);
    CHECK_EQ(last_row, 1);

    table.setCurrentRow(99);
    CHECK_EQ(table.currentRow(), 2);
    CHECK_EQ(changes, 2);

    table.refresh();
    CHECK_EQ(table.currentRow(), 2);
    CHECK(table.sizeHint().width > 0.0f);
}

TEST_CASE("table_view.mouse_and_keyboard") {
    ui::Window window(makeOptions());
    auto& table = window.content().emplaceChild<ui::TableView>();
    table.setGeometry({0.0f, 0.0f, 400.0f, 300.0f});
    table.setModel(std::make_shared<TestTableModel>());

    // Header is 32 DIP; first row spans y in [32, 62).
    window.dispatchMousePress({40.0f, 32.0f + 15.0f});
    window.dispatchMouseRelease({40.0f, 32.0f + 15.0f});
    CHECK_EQ(table.currentRow(), 0);

    window.dispatchKeyPress(ui::Key::Down);
    CHECK_EQ(table.currentRow(), 1);
    window.dispatchKeyPress(ui::Key::End);
    CHECK_EQ(table.currentRow(), 2);
    window.dispatchKeyPress(ui::Key::Home);
    CHECK_EQ(table.currentRow(), 0);
}

TEST_CASE("tree_view.structure_and_expansion") {
    ui::Window window(makeOptions());
    auto& tree = window.content().emplaceChild<ui::TreeView>();
    tree.setGeometry({0.0f, 0.0f, 400.0f, 300.0f});

    ui::TreeNode& a = tree.root().addChild("A", true);
    ui::TreeNode& b = tree.root().addChild("B", false);
    (void)a.addChild("A1");
    (void)a.addChild("A2");
    CHECK_EQ(tree.root().children().size(), 2);
    CHECK_EQ(a.children().size(), 2);
    CHECK_EQ(b.children().size(), 0);

    int changes = 0;
    ui::TreeNode* last = nullptr;
    tree.currentChanged.connect([&](ui::TreeNode* node) {
        ++changes;
        last = node;
    });
    tree.setCurrentNode(&b);
    CHECK_EQ(tree.currentNode(), &b);
    CHECK_EQ(changes, 1);
    CHECK(last == &b);

    b.setExpanded(true);
    tree.refresh();
    CHECK(b.isExpanded());
    CHECK_EQ(b.children().size(), 0);

    a.setText("A renamed");
    (void)b.addChild("B1");
    b.setExpanded(false);
    const ui::Image image = window.renderToImage(1.0f);
    CHECK(!image.isNull());
}

TEST_CASE("theme.high_contrast_uses_system_colors") {
    const ui::Theme theme = ui::Theme::highContrast();
    CHECK_EQ(theme.name, std::string("high-contrast"));
    CHECK(theme.palette.text.a == 255);
    CHECK(theme.palette.window.a == 255);
}

TEST_CASE("direct2d_text_opt_in_renders") {
    ui::WindowOptions options = makeOptions();
    options.direct2d_text = true;
    ui::Window window(options);
    auto& panel = window.content().emplaceChild<ui::Panel>();
    panel.setGeometry({8.0f, 8.0f, 360.0f, 180.0f});
    auto& label = panel.emplaceChild<ui::Label>("Direct2D text");
    label.setGeometry({16.0f, 16.0f, 240.0f, 40.0f});
    auto& button = panel.emplaceChild<ui::Button>("D2D button");
    button.setGeometry({16.0f, 64.0f, 120.0f, 34.0f});
    const ui::Image image = window.renderToImage(1.0f);
    CHECK(!image.isNull());
    CHECK(image.size().width > 0);
    CHECK(image.size().height > 0);
    CHECK(image.pixelAt(4, 4).a > 0);
}



TEST_CASE("table_view.inline_cell_editing") {
    ui::Window window(makeOptions());
    auto& table = window.content().emplaceChild<ui::TableView>();
    table.setGeometry({10.0f, 10.0f, 400.0f, 300.0f});

    class EditableModel final : public ui::TableModel {
    public:
        [[nodiscard]] int rowCount() const override { return 1; }
        [[nodiscard]] int columnCount() const override { return 2; }
        [[nodiscard]] std::string cellText(int row, int column) const override {
            return cells[static_cast<std::size_t>(row)][static_cast<std::size_t>(column)];
        }
        [[nodiscard]] std::string headerText(int column) const override {
            return column == 0 ? "Name" : "Value";
        }
        bool setCellText(int row, int column, std::string text) override {
            cells[static_cast<std::size_t>(row)][static_cast<std::size_t>(column)] = std::move(text);
            return true;
        }
        std::array<std::array<std::string, 2>, 1> cells{{{{"old", "value"}}}};
    };

    auto model = std::make_shared<EditableModel>();
    table.setModel(model);
    table.setEditable(true);
    CHECK(table.isEditable());

    int edited_row = -1;
    int edited_column = -1;
    table.cellEdited.connect([&](int row, int column, std::string) {
        edited_row = row;
        edited_column = column;
    });

    const ui::Point cell = table.mapToWindow({100.0f, 48.0f});
    window.dispatchMouseDoubleClick(cell);
    window.dispatchTextInput("X");
    window.dispatchKeyPress(ui::Key::Enter);
    CHECK_EQ(model->cells[0][0], std::string("oldX"));
    CHECK_EQ(edited_row, 0);
    CHECK_EQ(edited_column, 0);
}

TEST_CASE("tree_view.inline_rename") {
    ui::Window window(makeOptions());
    auto& tree = window.content().emplaceChild<ui::TreeView>();
    tree.setGeometry({10.0f, 10.0f, 320.0f, 240.0f});
    tree.root().setExpanded(true);
    ui::TreeNode& child = tree.root().addChild("child");
    tree.setEditable(true);
    CHECK(tree.isEditable());

    bool renamed = false;
    tree.nodeRenamed.connect([&](ui::TreeNode* node, std::string text) {
        if (node == &child && text == "childX") {
            renamed = true;
        }
    });

    const ui::Point target = tree.mapToWindow({60.0f, 42.0f});
    window.dispatchMouseDoubleClick(target);
    window.dispatchTextInput("X");
    window.dispatchKeyPress(ui::Key::Enter);
    CHECK_EQ(child.text(), std::string("childX"));
    CHECK(renamed);
}

TEST_CASE("tree_view.drag_node_onto_node") {
    ui::Window window(makeOptions());
    auto& tree = window.content().emplaceChild<ui::TreeView>();
    tree.setGeometry({10.0f, 10.0f, 320.0f, 240.0f});
    tree.root().setExpanded(true);
    ui::TreeNode& first = tree.root().addChild("first");
    ui::TreeNode& second = tree.root().addChild("second");
    tree.setDragEnabled(true);
    CHECK(tree.isDragEnabled());

    bool moved = false;
    tree.nodeMoved.connect([&](ui::TreeNode* node, ui::TreeNode* parent) {
        if (node == &first && parent == &second) {
            moved = true;
        }
    });

    const ui::Point from = tree.mapToWindow({100.0f, 42.0f});
    const ui::Point to = tree.mapToWindow({100.0f, 70.0f});
    window.dispatchMousePress(from);
    window.dispatchMouseMove(to);
    window.dispatchMouseRelease(to);
    CHECK(moved);
    CHECK_EQ(second.children().size(), 1u);
    CHECK_EQ(first.parent(), &second);
    CHECK_EQ(tree.root().children().size(), 1u);
}

TEST_CASE("table_view.header_sorting") {
    ui::Window window(makeOptions());
    auto& table = window.content().emplaceChild<ui::TableView>();
    table.setGeometry({10.0f, 10.0f, 400.0f, 300.0f});

    class SortModel final : public ui::TableModel {
    public:
        [[nodiscard]] int rowCount() const override { return 3; }
        [[nodiscard]] int columnCount() const override { return 2; }
        [[nodiscard]] std::string cellText(int row, int column) const override {
            return std::to_string(row) + ":" + std::to_string(column);
        }
        [[nodiscard]] std::string headerText(int column) const override {
            return column == 0 ? "Name" : "Value";
        }
        void sort(int column, bool ascending) override {
            sorted_column = column;
            sorted_ascending = ascending;
        }
        int sorted_column = -1;
        bool sorted_ascending = true;
    };

    auto model = std::make_shared<SortModel>();
    table.setModel(model);
    table.setSortingEnabled(true);
    bool notified = false;
    table.sortChanged.connect([&](int column, bool ascending) {
        notified = column == 0 && ascending;
    });

    const ui::Point header = table.mapToWindow({50.0f, 10.0f});
    window.dispatchMousePress(header);
    CHECK_EQ(model->sorted_column, 0);
    CHECK(model->sorted_ascending);
    CHECK(notified);
    window.dispatchMousePress(header);
    CHECK(!model->sorted_ascending);
    CHECK(!table.sortAscending());
}

TEST_CASE("table_view.filtered_model") {
    class SourceModel final : public ui::TableModel {
    public:
        [[nodiscard]] int rowCount() const override { return 4; }
        [[nodiscard]] int columnCount() const override { return 1; }
        [[nodiscard]] std::string cellText(int row, int) const override {
            return "row" + std::to_string(row);
        }
        [[nodiscard]] std::string headerText(int) const override { return "Name"; }
        bool setCellText(int row, int, std::string text) override {
            values[static_cast<std::size_t>(row)] = std::move(text);
            notifyChanged();
            return true;
        }
        std::array<std::string, 4> values{"row0", "row1", "row2", "row3"};
    };

    auto source = std::make_shared<SourceModel>();
    auto filtered = std::make_shared<ui::FilteredTableModel>(
        source, [](int row) { return row % 2 == 0; });
    CHECK_EQ(filtered->rowCount(), 2);
    CHECK_EQ(filtered->cellText(0, 0), std::string("row0"));
    CHECK_EQ(filtered->sourceRow(1), 2);
    CHECK_EQ(filtered->cellText(1, 0), std::string("row2"));

    filtered->setFilter({});
    CHECK_EQ(filtered->rowCount(), 4);
    CHECK(filtered->setCellText(1, 0, "changed"));
    CHECK_EQ(source->values[1], std::string("changed"));

    ui::Window window(makeOptions());
    auto& table = window.content().emplaceChild<ui::TableView>();
    table.setModel(filtered);
    CHECK_EQ(table.model()->rowCount(), 4);
}

TEST_CASE("table_view.edit_validator") {
    class EditableModel final : public ui::TableModel {
    public:
        [[nodiscard]] int rowCount() const override { return 1; }
        [[nodiscard]] int columnCount() const override { return 1; }
        [[nodiscard]] std::string cellText(int, int) const override { return value; }
        [[nodiscard]] std::string headerText(int) const override { return "Name"; }
        bool setCellText(int, int, std::string text) override {
            value = std::move(text);
            notifyChanged();
            return true;
        }
        std::string value = "original";
    };

    ui::Window window(makeOptions());
    auto& table = window.content().emplaceChild<ui::TableView>();
    auto model = std::make_shared<EditableModel>();
    table.setModel(model);
    table.setEditable(true);
    int rejected = 0;
    table.editRejected.connect([&](int, int) { ++rejected; });
    table.setCellEditValidator([](int, int, std::string_view value) { return value != "bad"; });

    table.beginEdit(0, 0);
    REQUIRE(table.childCount() == 1);
    auto* editor = dynamic_cast<ui::TextBox*>(table.children().front());
    REQUIRE(editor != nullptr);
    editor->setText("bad");
    table.commitEdit();
    CHECK_EQ(rejected, 1);
    CHECK_EQ(model->value, std::string("original"));

    table.clearCellEditValidator();
    table.beginEdit(0, 0);
    auto* editor2 = dynamic_cast<ui::TextBox*>(table.children().back());
    REQUIRE(editor2 != nullptr);
    editor2->setText("accepted");
    table.commitEdit();
    CHECK_EQ(model->value, std::string("accepted"));
}


TEST_CASE("table_view.column_widths") {
    class ColumnsModel final : public ui::TableModel {
    public:
        [[nodiscard]] int rowCount() const override { return 2; }
        [[nodiscard]] int columnCount() const override { return 2; }
        [[nodiscard]] std::string cellText(int row, int column) const override {
            return std::to_string(row) + ":" + std::to_string(column);
        }
        [[nodiscard]] std::string headerText(int column) const override {
            return column == 0 ? "A" : "B";
        }
        void sort(int column, bool) override { sorted_column = column; }
        int sorted_column = -1;
    };

    ui::Window window(makeOptions());
    auto& table = window.content().emplaceChild<ui::TableView>();
    table.setGeometry({0.0f, 0.0f, 300.0f, 160.0f});
    auto model = std::make_shared<ColumnsModel>();
    table.setModel(model);
    CHECK_NEAR(table.columnWidth(0), 150.0f, 1.0e-6f);
    table.setColumnWidth(0, 80.0f);
    table.setColumnWidth(1, 120.0f);
    CHECK_NEAR(table.columnWidth(0), 80.0f, 1.0e-6f);
    CHECK_NEAR(table.columnWidth(1), 120.0f, 1.0e-6f);
    const ui::Rect first = table.cellBounds(0, 0);
    const ui::Rect second = table.cellBounds(0, 1);
    CHECK_NEAR(first.x, 0.0f, 1.0e-6f);
    CHECK_NEAR(first.width, 80.0f, 1.0e-6f);
    CHECK_NEAR(second.x, 80.0f, 1.0e-6f);
    CHECK_NEAR(second.width, 120.0f, 1.0e-6f);
    table.resetColumnWidths();
    CHECK_NEAR(table.columnWidth(1), 150.0f, 1.0e-6f);
}

TEST_CASE("table_view.custom_editor_factory") {
    class FactoryModel final : public ui::TableModel {
    public:
        [[nodiscard]] int rowCount() const override { return 1; }
        [[nodiscard]] int columnCount() const override { return 1; }
        [[nodiscard]] std::string cellText(int, int) const override { return value; }
        [[nodiscard]] std::string headerText(int) const override { return "Name"; }
        bool setCellText(int, int, std::string text) override {
            value = std::move(text);
            notifyChanged();
            return true;
        }
        std::string value = "original";
    };

    ui::Window window(makeOptions());
    auto& table = window.content().emplaceChild<ui::TableView>();
    auto model = std::make_shared<FactoryModel>();
    table.setModel(model);
    table.setEditable(true);
    table.setCellEditorFactory([](const ui::TableView::CellEditorContext& context) {
        auto button = std::make_unique<ui::Button>("Commit");
        button->clicked.connect([context] { context.commit("factory"); });
        return button;
    });
    table.beginEdit(0, 0);
    auto* editor = dynamic_cast<ui::Button*>(table.children().back());
    REQUIRE(editor != nullptr);
    editor->clicked.emit();
    CHECK_EQ(model->value, std::string("factory"));
    table.clearCellEditorFactory();
}

TEST_CASE("table_view.visible_row_range") {
    class BigModel final : public ui::TableModel {
    public:
        [[nodiscard]] int rowCount() const override { return 10000; }
        [[nodiscard]] int columnCount() const override { return 1; }
        [[nodiscard]] std::string cellText(int row, int) const override {
            return std::to_string(row);
        }
        [[nodiscard]] std::string headerText(int) const override { return "Row"; }
    };
    ui::Window window(makeOptions());
    auto& table = window.content().emplaceChild<ui::TableView>();
    table.setGeometry({0.0f, 0.0f, 300.0f, 200.0f});
    table.setRowHeight(24.0f);
    table.setModel(std::make_shared<BigModel>());
    const auto [first, count] = table.visibleRowRange();
    CHECK_EQ(first, 0);
    CHECK(count > 0);
    CHECK(count < 50);
}

TEST_CASE("table_view.cell_painter_delegate") {
    class DelegateModel final : public ui::TableModel {
    public:
        [[nodiscard]] int rowCount() const override { return 1; }
        [[nodiscard]] int columnCount() const override { return 1; }
        [[nodiscard]] std::string cellText(int, int) const override { return "cell"; }
        [[nodiscard]] std::string headerText(int) const override { return "Header"; }
    };
    ui::Window window(makeOptions());
    auto& table = window.content().emplaceChild<ui::TableView>();
    table.setGeometry({0.0f, 0.0f, 300.0f, 120.0f});
    table.setModel(std::make_shared<DelegateModel>());
    int painted = 0;
    table.setCellPainter([&](ui::Painter& painter, const ui::Rect& cell, int, int, std::string_view) {
        ++painted;
        painter.fillRect(cell, ui::Color::fromRgb(0, 200, 0));
    });
    const ui::Image image = window.renderToImage(1.0f);
    REQUIRE(!image.isNull());
    CHECK(painted > 0);
    CHECK_EQ(image.pixelAt(20, 45), ui::Color::fromRgb(0, 200, 0));
    table.clearCellPainter();
}


TEST_CASE("table_view.paged_model") {
    class PagedSource final : public ui::TableModel {
    public:
        [[nodiscard]] int rowCount() const override { return 250; }
        [[nodiscard]] int columnCount() const override { return 1; }
        [[nodiscard]] std::string cellText(int row, int) const override {
            return std::to_string(row);
        }
        [[nodiscard]] std::string headerText(int) const override { return "ID"; }
    };
    auto source = std::make_shared<PagedSource>();
    ui::PagedTableModel paged(source, 100);
    CHECK_EQ(paged.pageCount(), 3);
    CHECK_EQ(paged.rowCount(), 100);
    CHECK_EQ(paged.cellText(0, 0), std::string("0"));
    paged.setPage(1);
    CHECK_EQ(paged.rowCount(), 100);
    CHECK_EQ(paged.cellText(0, 0), std::string("100"));
    CHECK_EQ(paged.sourceRow(5), 105);
    paged.setPage(2);
    CHECK_EQ(paged.rowCount(), 50);
    CHECK_EQ(paged.cellText(49, 0), std::string("249"));
    paged.setPageSize(50);
    CHECK_EQ(paged.pageCount(), 5);
    CHECK_EQ(paged.page(), 0);
}

TEST_CASE("table_view.paged_model_large_boundary") {
    class LargeSource final : public ui::TableModel {
    public:
        [[nodiscard]] int rowCount() const override { return 1000000; }
        [[nodiscard]] int columnCount() const override { return 1; }
        [[nodiscard]] std::string cellText(int row, int) const override {
            return std::to_string(row);
        }
        [[nodiscard]] std::string headerText(int) const override { return "ID"; }
    };
    auto source = std::make_shared<LargeSource>();
    ui::PagedTableModel paged(source, 1000);
    CHECK_EQ(paged.pageCount(), 1000);
    paged.setPage(999);
    CHECK_EQ(paged.page(), 999);
    CHECK_EQ(paged.rowCount(), 1000);
    CHECK_EQ(paged.cellText(0, 0), std::string("999000"));
    CHECK_EQ(paged.cellText(999, 0), std::string("999999"));
    paged.setPageSize(2000);
    CHECK_EQ(paged.page(), 0);
    CHECK_EQ(paged.pageCount(), 500);
    paged.setPage(-10);
    CHECK_EQ(paged.page(), 0);
    paged.setPage(10000);
    CHECK_EQ(paged.page(), 499);
}

TEST_CASE("table_view.column_reorder") {
    class ReorderModel final : public ui::TableModel {
    public:
        [[nodiscard]] int rowCount() const override { return 1; }
        [[nodiscard]] int columnCount() const override { return 2; }
        [[nodiscard]] std::string cellText(int, int column) const override {
            return column == 0 ? "A" : "B";
        }
        [[nodiscard]] std::string headerText(int column) const override {
            return column == 0 ? "First" : "Second";
        }
    };
    ui::Window window(makeOptions());
    auto& table = window.content().emplaceChild<ui::TableView>();
    table.setGeometry({0.0f, 0.0f, 300.0f, 120.0f});
    table.setModel(std::make_shared<ReorderModel>());
    CHECK(table.columnOrder() == std::vector<int>({0, 1}));
    table.moveColumn(0, 1);
    CHECK(table.columnOrder() == std::vector<int>({1, 0}));
    const ui::Rect first = table.cellBounds(0, 1);
    const ui::Rect second = table.cellBounds(0, 0);
    CHECK_EQ(first.x, 0.0f);
    CHECK_EQ(second.x, 150.0f);
    table.resetColumnOrder();
    CHECK(table.columnOrder() == std::vector<int>({0, 1}));
}

TEST_CASE("table_view.large_model_scale") {
    class LargeModel final : public ui::TableModel {
    public:
        [[nodiscard]] int rowCount() const override { return 100000; }
        [[nodiscard]] int columnCount() const override { return 4; }
        [[nodiscard]] std::string cellText(int row, int column) const override {
            return std::to_string(row) + ":" + std::to_string(column);
        }
        [[nodiscard]] std::string headerText(int column) const override {
            return "Column " + std::to_string(column);
        }
    };
    ui::Window window(makeOptions());
    auto& table = window.content().emplaceChild<ui::TableView>();
    table.setGeometry({0.0f, 0.0f, 640.0f, 400.0f});
    table.setModel(std::make_shared<LargeModel>());
    table.setCurrentRow(99990);
    const ui::Image image = window.renderToImage(1.0f);
    REQUIRE(!image.isNull());
    const auto range = table.visibleRowRange();
    CHECK(range.first >= 0);
    CHECK(range.second > 0);
    CHECK(range.first + range.second <= 100000);
}




TEST_CASE("theme.contrast_matrix") {
    const auto check = [](const ui::Theme& theme) {
        const double text = ui::contrastRatio(theme.palette.text, theme.palette.window);
        const double secondary = ui::contrastRatio(theme.palette.textSecondary, theme.palette.surface);
        const double accent = ui::contrastRatio(theme.palette.onAccent, theme.palette.accent);
        CHECK(text >= 4.5);
        CHECK(secondary >= 3.0);
        CHECK(accent >= 3.0);
    };
    check(ui::Theme::light());
    check(ui::Theme::dark());
    check(ui::Theme::highContrast());
}

TEST_CASE("table_view.frozen_columns_horizontal") {
    class FourColumnModel final : public ui::TableModel {
    public:
        [[nodiscard]] int rowCount() const override { return 2; }
        [[nodiscard]] int columnCount() const override { return 4; }
        [[nodiscard]] std::string cellText(int row, int column) const override {
            return std::to_string(row) + ":" + std::to_string(column);
        }
        [[nodiscard]] std::string headerText(int column) const override {
            return "C" + std::to_string(column);
        }
    };
    ui::Window window(makeOptions());
    auto& table = window.content().emplaceChild<ui::TableView>();
    table.setGeometry({0.0f, 0.0f, 250.0f, 160.0f});
    table.setModel(std::make_shared<FourColumnModel>());
    for (int column = 0; column < 4; ++column) {
        table.setColumnWidth(column, 100.0f);
    }
    table.setFrozenColumnCount(1);
    CHECK_EQ(table.frozenColumnCount(), 1);
    CHECK_EQ(table.cellBounds(0, 0).x, 0.0f);
    CHECK_EQ(table.cellBounds(0, 1).x, 100.0f);
    table.setHorizontalOffset(50.0f);
    CHECK_EQ(table.horizontalOffset(), 50.0f);
    CHECK_EQ(table.cellBounds(0, 0).x, 0.0f);
    CHECK_EQ(table.cellBounds(0, 1).x, 50.0f);
    CHECK_EQ(table.cellBounds(0, 2).x, 150.0f);
    table.setHorizontalOffset(999.0f);
    CHECK_EQ(table.horizontalOffset(), 150.0f);
    REQUIRE(!window.renderToImage(1.0f).isNull());
}

TEST_CASE("table_view.drag_column_reorder") {
    ui::Window window(makeOptions());
    auto& table = window.content().emplaceChild<ui::TableView>();
    table.setGeometry({20.0f, 20.0f, 420.0f, 200.0f});
    class DragModel final : public ui::TableModel {
    public:
        [[nodiscard]] int rowCount() const override { return 3; }
        [[nodiscard]] int columnCount() const override { return 3; }
        [[nodiscard]] std::string cellText(int row, int column) const override {
            return std::to_string(row) + ":" + std::to_string(column);
        }
        [[nodiscard]] std::string headerText(int column) const override {
            return "H" + std::to_string(column);
        }
    };
    table.setModel(std::make_shared<DragModel>());
    table.setColumnWidth(0, 100.0f);
    table.setColumnWidth(1, 100.0f);
    table.setColumnWidth(2, 100.0f);
    table.setColumnReorderEnabled(true);
    REQUIRE(table.columnOrder() == std::vector<int>({0, 1, 2}));
    const ui::Point start = table.mapToWindow({10.0f, 10.0f});
    const ui::Point end = table.mapToWindow({250.0f, 10.0f});
    window.dispatchMousePress(start);
    window.dispatchMouseMove(end);
    window.dispatchMouseRelease(end);
    const std::vector<int> order = table.columnOrder();
    CHECK(order != std::vector<int>({0, 1, 2}));
    CHECK_EQ(order.size(), 3u);
}

namespace {
class P7RowModel final : public ui::ItemModel {
public:
    P7RowModel() {
        rows_ = {{"alpha", "3"}, {"beta", "1"}, {"gamma", "2"}, {"delta", "4"}};
    }
    [[nodiscard]] int rowCount() const override { return static_cast<int>(rows_.size()); }
    [[nodiscard]] int columnCount() const override { return 2; }
    [[nodiscard]] std::optional<std::string> data(const ui::ItemIndex& index,
                                                  ui::ItemRole role) const override {
        if (index.row < 0 || index.row >= rowCount() || index.column < 0 || index.column >= 2 ||
            role != ui::ItemRole::Display) {
            return std::nullopt;
        }
        return rows_[static_cast<std::size_t>(index.row)]
                    [static_cast<std::size_t>(index.column)];
    }
    bool setData(const ui::ItemIndex& index, ui::ItemRole role, std::string value) override {
        if (role != ui::ItemRole::Edit || index.row < 0 || index.row >= rowCount()) {
            return false;
        }
        rows_[static_cast<std::size_t>(index.row)][static_cast<std::size_t>(index.column)] =
            std::move(value);
        return true;
    }
    [[nodiscard]] std::optional<std::string> headerData(int column) const override {
        return column == 0 ? std::string("Name") : std::string("Rank");
    }

private:
    std::vector<std::vector<std::string>> rows_;
};

class CountingDelegate final : public ui::ItemDelegate {
public:
    void paint(ui::Painter& painter, const ui::Rect& cell,
               const ui::ItemDelegatePaintContext& context,
               const ui::Theme& theme) const override {
        ++paints;
        ui::ItemDelegate::paint(painter, cell, context, theme);
    }
    mutable int paints = 0;
};
}  // namespace

TEST_CASE("model_view.item_model_and_proxy") {
    auto source = std::make_shared<P7RowModel>();
    CHECK_EQ(source->rowCount(), 4);
    CHECK_EQ(source->text({1, 0}).value_or(""), std::string("beta"));
    CHECK_EQ(source->headerData(1).value_or(""), std::string("Rank"));
    CHECK(source->setData({1, 0}, ui::ItemRole::Edit, "beta2"));
    CHECK_EQ(source->text({1, 0}).value_or(""), std::string("beta2"));

    ui::SortFilterProxyModel proxy(source);
    CHECK_EQ(proxy.rowCount(), 4);
    CHECK_EQ(proxy.data({0, 0}, ui::ItemRole::Display).value_or(""), std::string("alpha"));
    proxy.setFilter([](const ui::ItemIndex& index) { return index.row % 2 == 0; });
    CHECK_EQ(proxy.rowCount(), 2);
    CHECK_EQ(proxy.sourceRow(0), 0);
    CHECK_EQ(proxy.sourceRow(1), 2);
    proxy.clearFilter();
    proxy.setSort(1, true);
    CHECK_EQ(proxy.data({0, 0}, ui::ItemRole::Display).value_or(""), std::string("beta2"));
    CHECK_EQ(proxy.mapToSource({0, 0}).row, 1);
    CHECK_EQ(proxy.mapFromSource({3, 1}).row, 3);
    CHECK(proxy.setData({1, 0}, ui::ItemRole::Edit, "gamma2"));
    CHECK_EQ(source->text({2, 0}).value_or(""), std::string("gamma2"));
}

TEST_CASE("model_view.selection_model") {
    auto source = std::make_shared<P7RowModel>();
    ui::ItemSelectionModel selection(source);
    int current = -2;
    int changes = 0;
    const ui::Connection connection = selection.currentChanged.connect([&](int row) {
        current = row;
    });
    const ui::Connection selection_connection =
        selection.selectionChanged.connect([&] { ++changes; });
    selection.selectRow(2);
    CHECK_EQ(selection.currentRow(), 2);
    CHECK_EQ(current, 2);
    CHECK(selection.isRowSelected(2));
    selection.selectRow(2, false);
    CHECK(!selection.isRowSelected(2));
    selection.selectRow(0);
    selection.selectRow(3);
    CHECK_EQ(selection.selectedRows().size(), 2u);
    selection.clear();
    CHECK(selection.selectedRows().empty());
    (void)connection;
    (void)selection_connection;
}

TEST_CASE("model_view.item_delegate") {
    ui::Window window(makeOptions());
    auto& table = window.content().emplaceChild<ui::TableView>();
    table.setGeometry({20.0f, 20.0f, 420.0f, 200.0f});
    auto source = std::make_shared<P7RowModel>();
    auto delegate = std::make_shared<CountingDelegate>();
    table.setModel(source);
    CHECK(table.itemModel() == source);
    table.setItemDelegate(delegate);
    REQUIRE(!window.renderToImage(1.0f).isNull());
    CHECK(delegate->paints > 0);
    table.clearItemDelegate();
    CHECK(table.itemDelegate() == nullptr);
}

namespace {
class LargeItemModel final : public ui::ItemModel {
public:
    explicit LargeItemModel(int rows) : rows_(rows) {}
    [[nodiscard]] int rowCount() const override { return rows_; }
    [[nodiscard]] int columnCount() const override { return 3; }
    [[nodiscard]] std::optional<std::string> data(const ui::ItemIndex& index,
                                                  ui::ItemRole role) const override {
        if (role != ui::ItemRole::Display || index.row < 0 || index.row >= rows_) {
            return std::nullopt;
        }
        return std::to_string((index.row * 7 + index.column) % 100000);
    }
    [[nodiscard]] std::optional<std::string> headerData(int column) const override {
        return "C" + std::to_string(column);
    }

private:
    int rows_ = 0;
};
}  // namespace

TEST_CASE("model_view.proxy_large_scale") {
    auto source = std::make_shared<LargeItemModel>(100000);
    ui::SortFilterProxyModel proxy(source);
    CHECK_EQ(proxy.rowCount(), 100000);
    const auto start = std::chrono::steady_clock::now();
    proxy.setFilter([](const ui::ItemIndex& index) { return index.row % 3 != 0; });
    proxy.setSort(1, true);
    const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now() - start);
    CHECK(proxy.rowCount() > 60000);
    CHECK(elapsed.count() < 1500);
    CHECK_EQ(proxy.mapToSource({0, 1}).column, 1);
    CHECK(proxy.mapFromSource(proxy.mapToSource({100, 0})).row == 100);
}

TEST_CASE("table_view.p18.filter_invalidates_selection_and_edits") {
    struct Rows final : ui::TableModel {
        int written = -1;
        int rowCount() const override { return 25; }
        int columnCount() const override { return 1; }
        std::string cellText(int i, int) const override { return std::to_string(i); }
        bool setCellText(int row, int, std::string) override { written = row; return true; }
    };
    auto source = std::make_shared<Rows>();
    auto filtered = std::make_shared<ui::FilteredTableModel>(source);
    ui::Window window(makeOptions());
    auto& table = window.content().emplaceChild<ui::TableView>();
    table.setModel(filtered);
    table.setCurrentRow(24);
    int changes = 0;
    filtered->changed.connect([&] { ++changes; });
    filtered->setFilter([](int i) { return i < 3; });
    CHECK_EQ(changes, 1);
    CHECK_EQ(filtered->rowCount(), 3);
    CHECK(table.currentRow() >= -1 && table.currentRow() < 3);
    table.setEditable(true);
    table.beginEdit(0, 0);
    filtered->setFilter([](int i) { return i > 3; });
    table.commitEdit();
    CHECK_EQ(source->written, -1);
    std::function<void(std::string)> submit;
    table.setCellEditorFactory([&](const ui::TableView::CellEditorContext& context) {
        submit = context.commit;
        return std::make_unique<ui::TextBox>(context.value);
    });
    table.beginEdit(0, 0);
    auto stale = submit;
    filtered->setFilter({});
    table.beginEdit(0, 0);
    stale("wrong record");
    CHECK_EQ(source->written, -1);
    submit("current");
    CHECK_EQ(source->written, 0);
    filtered->setSource(nullptr);
    CHECK_EQ(table.currentRow(), -1);
    CHECK_EQ(changes, 4);
}

TEST_CASE("table_view.p18.paging_after_source_change") {
    auto source = std::make_shared<TestTableModel>();
    source->rows = 25;
    auto filtered = std::make_shared<ui::FilteredTableModel>(source);
    ui::PagedTableModel pages(filtered, 10);
    pages.setPage(2);
    CHECK_EQ(pages.rowCount(), 5);
    source->rows = 3;
    source->notifyChanged();
    CHECK_EQ(pages.page(), 0);
    CHECK_EQ(pages.rowCount(), 3);
    source->rows = 30;
    source->notifyReset();
    pages.setPage(2);
    filtered->setFilter([](int row) { return row >= 10; });
    CHECK_EQ(pages.page(), 1);
    CHECK_EQ(pages.rowCount(), 10);
    CHECK_EQ(pages.cellText(0, 0), std::string("20:0"));
    filtered->setFilter([](int) { return false; });
    CHECK_EQ(pages.page(), 0);
    CHECK_EQ(pages.rowCount(), 0);
    filtered->setFilter({});
    CHECK_EQ(pages.pageCount(), 3);
    CHECK_EQ(pages.rowCount(), 10);
}

TEST_CASE("model_view.p19.one_invalidation_per_reset") {
    auto model = std::make_shared<P7RowModel>();
    auto proxy = std::make_shared<ui::SortFilterProxyModel>(model);
    int visited = 0;
    proxy->setFilter([&](ui::ItemIndex) { ++visited; return true; });
    ui::ItemSelectionModel rows(proxy);
    rows.selectRow(3);
    proxy->setFilter([&](ui::ItemIndex index) { ++visited; return index.row < 2; });
    CHECK_EQ(rows.currentRow(), 1);
    CHECK(rows.selectedRows().empty());
    rows.selectRow(0);
    ui::TableView view;
    view.setModel(proxy);
    int changes = 0;
    int resets = 0;
    view.model()->changed.connect([&] { ++changes; });
    proxy->reset.connect([&] { ++resets; });
    visited = 0;
    model->notifyReset();
    CHECK(visited == 4);
    CHECK(changes == 1);
    CHECK(resets == 1);
    CHECK(rows.currentRow() == -1);
    CHECK(rows.selectedRows().empty());
    rows.setModel(model);
    rows.selectRow(1);
    proxy->notifyReset();
    CHECK(rows.isRowSelected(1));
}

TEST_CASE("model_view.p19.shared_selection_and_legacy_bridge") {
    auto model = std::make_shared<P7RowModel>();
    auto selection = std::make_shared<ui::ItemSelectionModel>(model);
    ui::TableView first, second;
    first.setModel(model);
    second.setModel(model);
    REQUIRE(first.setSelectionModel(selection).has_value());
    REQUIRE(second.setSelectionModel(selection).has_value());
    first.setCurrentRow(2);
    CHECK(second.currentRow() == 2);
    selection->selectRow(3);
    CHECK(first.currentRow() == 3);
    model->notifyReset();
    CHECK(first.currentRow() == -1);
    CHECK(second.currentRow() == -1);
    auto legacy = std::make_shared<ui::PagedTableModel>(ui::asTableModel(model), 2);
    legacy->setPage(1);
    auto sorted = std::make_shared<ui::SortFilterProxyModel>(ui::asItemModel(legacy));
    sorted->setSort(0, true);
    second.setModel(sorted);
    CHECK(!second.setSelectionModel(selection).has_value());
    first.setCurrentRow(0);
    CHECK(second.currentRow() == -1);
    CHECK(second.model()->cellText(0, 0) == "delta");
    CHECK(second.model()->setCellText(0, 0, "updated"));
    CHECK(model->text({3, 0}).value_or("") == "updated");
}

TEST_CASE("model_view.p19.selection_move_rebinds_observers") {
    auto source = std::make_shared<P7RowModel>();
    ui::ItemSelectionModel rows(source);
    rows.selectRow(1);
    auto moved = std::move(rows);
    CHECK(moved.isRowSelected(1));
    source->notifyReset();
    CHECK(moved.selectedRows().empty());
    CHECK_EQ(moved.currentRow(), -1);
}

TEST_CASE("model_view.p19.edit_requires_model_acceptance") {
    ui::Window window(makeOptions());
    auto& view = window.content().emplaceChild<ui::TableView>();
    view.setGeometry({10, 10, 320, 180});
    view.setModel(std::make_shared<TestTableModel>());
    view.setEditable(true);
    int committed = 0;
    int rejected = 0;
    view.cellEdited.connect([&](int, int, std::string) { ++committed; });
    view.editRejected.connect([&](int, int) { ++rejected; });
    view.beginEdit(0, 0);
    view.commitEdit();
    CHECK_EQ(committed, 0);
    CHECK_EQ(rejected, 1);
    view.currentChanged.connect([&](int) { view.setModel(std::shared_ptr<ui::TableModel>{}); });
    view.beginEdit(1, 0);
    CHECK(!view.model());
}

TEST_CASE("model_view.p19.manual_refresh_preserves_shared_row") {
    ui::TableView first, second;
    auto table = std::make_shared<TestTableModel>();
    auto model = ui::asItemModel(table);
    first.setModel(model);
    second.setModel(model);
    REQUIRE(second.setSelectionModel(first.selectionModel()).has_value());
    first.setCurrentRow(2);
    table->rows = 1;
    first.refresh();
    CHECK_EQ(first.currentRow(), 0);
    CHECK_EQ(second.currentRow(), 0);
    CHECK_EQ(first.selectionModel()->currentRow(), 0);
}

TEST_CASE("tree_view.p35_keyed_refresh_and_removal") {
    aurora::TreeView tree;
    tree.root().setExpanded(true);
    REQUIRE(tree.replaceNodes({{"a","Area",{{"d","Same"}}},{"b","Area",{{"e","Same"}}}}));
    CHECK(tree.selectKey("d"));
    CHECK(tree.findNode("a")->isExpanded());
    CHECK(!tree.replaceNodes({{"a","X"},{"a","Y"}}));
    CHECK(tree.currentNode()==tree.findNode("d"));
    REQUIRE(tree.replaceNodes({{"a","Area",{{"d","Renamed"}}},{"b","Area"}}));
    CHECK(tree.currentNode()->text()=="Renamed");
    CHECK(tree.findNode("a")->isExpanded());
    CHECK(!tree.moveNode(*tree.findNode("a"),*tree.currentNode()));
    CHECK(tree.moveNode(*tree.currentNode(),*tree.findNode("b")));
    CHECK(!tree.insertNode(tree.root(),"d","duplicate"));
    CHECK(tree.insertNode(tree.root(),"z","extra"));
    int lost=0;
    tree.currentChanged.connect([&](auto* item){if(!item) ++lost;});
    tree.setEditable(true);
    tree.beginEdit(tree.findNode("d"));
    CHECK(tree.removeNode(*tree.findNode("b")));
    tree.commitEdit();
    CHECK(!tree.currentNode());
    CHECK(!tree.findNode("d"));
    CHECK(lost==1);
    tree.clearNodes();
    CHECK(tree.root().children().empty());
    CHECK(!tree.selectKey("z"));
}

TEST_CASE("tree_view.p35_dock_and_paths") {
    aurora::UiRegistry r;
    CHECK(!r.validateAttribute("panel","dockSize","0"));
    CHECK(!r.validateAttribute("panel","dockSize","1201"));
    CHECK(r.validateAttribute("panel","dockSize","160"));
    CHECK(r.isContainer("dockcontainer"));
    CHECK(r.isContainer("tabview"));
    CHECK(aurora::parseUiRows("nodes","Line/PLC|Line/HMI")->size()==2);
    CHECK(!aurora::parseUiRows("nodes","Line//PLC"));
    auto form=aurora::UiResource::parse("dockcontainer width=800 height=450\n  treeview name=nav dock=left dockSize=210 nodes=A/B\n  panel name=body dock=fill");
    REQUIRE(form);
    auto view=r.build(form->root());
    REQUIRE(view);
    auto& dock=dynamic_cast<aurora::DockContainer&>(**view);
    REQUIRE(dock.dockWidget("nav"));
    CHECK(dock.dockWidget("nav")->geometry().width==210);
    auto saved=dock.saveLayout();
    CHECK(dock.placeDock("nav",aurora::DockSide::Left,400));
    CHECK(dock.restoreLayout(saved));
    CHECK(dock.dockWidget("nav")->geometry().width==210);
}
