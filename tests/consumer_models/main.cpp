// No UI module, widget, application or message pump.
import std;
import aurora.models;

namespace ui = aurora;

class Records final : public ui::TableModel {
public:
    int rowCount() const override { return 3; }
    int columnCount() const override { return 1; }
    std::string cellText(int row, int) const override { return std::to_string(10 + row); }
};

int main() {
    auto source = std::make_shared<Records>();
    auto proxy = std::make_shared<ui::SortFilterProxyModel>(ui::asItemModel(source));
    ui::ItemSelectionModel selection(proxy);
    selection.selectRow(2);
    proxy->setFilter([](ui::ItemIndex index) { return index.row != 1; });
    if (selection.currentRow() != 1 || !selection.selectedRows().empty()) return 1;
    auto table = ui::asTableModel(proxy);
    if (table->rowCount() != 2 || table->cellText(1, 0) != "12") return 2;
    proxy->notifyReset();
    return selection.currentRow() == -1 ? 0 : 3;
}
