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
