// Aurora UI: filtering proxy model for TableView.
module aurora.models;

import std;

namespace aurora {

FilteredTableModel::FilteredTableModel(std::shared_ptr<TableModel> source, RowFilter filter)
    : source_(std::move(source)), proxy_(asItemModel(source_)) {
    setFilter(std::move(filter));
    detail::ModelAccess::follow(*this, &proxy_);
    source_changed_ = proxy_.changed.connect([this] { detail::ModelAccess::forward(*this); });
}

void FilteredTableModel::setSource(std::shared_ptr<TableModel> source) {
    source_ = std::move(source);
    proxy_.setSource(asItemModel(source_));
}

void FilteredTableModel::setFilter(RowFilter filter) {
    if (!filter) {
        proxy_.clearFilter();
        return;
    }
    proxy_.setFilter([predicate = std::move(filter)](const ItemIndex& index) {
        return predicate(index.row);
    });
}

void FilteredTableModel::refresh() { proxy_.refresh(); }
int FilteredTableModel::sourceRow(int visible_row) const { return proxy_.sourceRow(visible_row); }
int FilteredTableModel::rowCount() const { return proxy_.rowCount(); }
int FilteredTableModel::columnCount() const { return proxy_.columnCount(); }

std::optional<std::string> FilteredTableModel::rowKey(int row) const {
    return proxy_.rowKey(row);
}

std::string FilteredTableModel::cellText(int row, int column) const {
    return proxy_.text({row, column}).value_or("");
}

std::string FilteredTableModel::headerText(int column) const {
    return proxy_.headerData(column).value_or("");
}

void FilteredTableModel::sort(int column, bool ascending) {
    if (source_) {
        // Legacy models may sort silently or synchronously notify their observers.
        bool notified = false;
        ScopedConnection watch(source_->changed.connect([&] { notified = true; }));
        source_->sort(column, ascending);
        if (!notified) refresh();
    }
}

bool FilteredTableModel::setCellText(int row, int column, std::string text) {
    return proxy_.setData({row, column}, ItemRole::Edit, std::move(text));
}

}  // namespace aurora
