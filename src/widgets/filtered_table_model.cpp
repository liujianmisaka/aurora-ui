// Aurora UI: filtering proxy model for TableView.
module aurora.ui;

import std;
import :internal;

namespace aurora {

FilteredTableModel::FilteredTableModel(std::shared_ptr<TableModel> source, RowFilter filter)
    : source_(std::move(source)), filter_(std::move(filter)) {
    if (source_ != nullptr) {
        source_changed_ = source_->changed.connect([this] { refresh(); });
    }
    rebuild();
}

void FilteredTableModel::setSource(std::shared_ptr<TableModel> source) {
    source_changed_ = ScopedConnection();
    source_ = std::move(source);
    if (source_ != nullptr) {
        source_changed_ = source_->changed.connect([this] { refresh(); });
    }
    rebuild();
}

void FilteredTableModel::setFilter(RowFilter filter) {
    filter_ = std::move(filter);
    rebuild();
}

void FilteredTableModel::refresh() {
    rebuild();
    notifyChanged();
}

int FilteredTableModel::sourceRow(int visible_row) const {
    if (visible_row < 0 || visible_row >= static_cast<int>(rows_.size())) {
        return -1;
    }
    return rows_[static_cast<std::size_t>(visible_row)];
}

int FilteredTableModel::rowCount() const {
    return static_cast<int>(rows_.size());
}

int FilteredTableModel::columnCount() const {
    return source_ != nullptr ? source_->columnCount() : 0;
}

std::string FilteredTableModel::cellText(int row, int column) const {
    const int mapped = sourceRow(row);
    return mapped >= 0 ? source_->cellText(mapped, column) : std::string{};
}

std::string FilteredTableModel::headerText(int column) const {
    return source_ != nullptr ? source_->headerText(column) : std::string{};
}

void FilteredTableModel::sort(int column, bool ascending) {
    if (source_ != nullptr) {
        source_->sort(column, ascending);
        rebuild();
    }
}

bool FilteredTableModel::setCellText(int row, int column, std::string text) {
    const int mapped = sourceRow(row);
    return mapped >= 0 && source_ != nullptr &&
           source_->setCellText(mapped, column, std::move(text));
}

void FilteredTableModel::rebuild() {
    rows_.clear();
    if (source_ == nullptr) {
        return;
    }
    const int count = source_->rowCount();
    for (int row = 0; row < count; ++row) {
        if (!filter_ || filter_(row)) {
            rows_.push_back(row);
        }
    }
}

}  // namespace aurora
