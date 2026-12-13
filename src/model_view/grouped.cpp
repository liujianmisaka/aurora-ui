module aurora.models;

import std;

namespace aurora {

GroupedItemModel::GroupedItemModel(std::shared_ptr<ItemModel> source, int column)
    : source_(std::move(source)), column_(column) {
    detail::ModelAccess::follow(*this, source_.get());
    if (source_) subscription_ = source_->changed.connect([this] { sourceChanged(); });
    rebuild();
}

int GroupedItemModel::columnCount() const { return source_ ? source_->columnCount() : 0; }
int GroupedItemModel::rowCount() const { return static_cast<int>(rows_.size()); }
bool GroupedItemModel::isGroup(int row) const { return headers_.contains(row); }

void GroupedItemModel::setGroupColumn(int column) {
    column_ = column;
    collapsed_.clear();
    rebuild();
    notifyChanged();
}

void GroupedItemModel::sourceChanged() {
    const auto change = source_->activeChange();
    if (change.kind == ItemChangeKind::Cells && change.count == 1 &&
        (column_ < change.firstColumn || column_ > change.lastColumn) &&
        change.firstRow >= 0 && change.firstRow < static_cast<int>(inverse_.size())) {
        const int row = inverse_[change.firstRow];
        if (row >= 0) notifyCellsChanged({row, change.firstColumn}, {row, change.lastColumn}, change.role);
        return;
    }
    if (change.kind == ItemChangeKind::Reset) collapsed_.clear();
    rebuild();
    if (change.kind == ItemChangeKind::Reset) notifyReset();
    else notifyChanged();
}

void GroupedItemModel::rebuild() {
    rows_.clear();
    headers_.clear();
    const int size = source_ ? std::max(0, source_->rowCount()) : 0;
    inverse_.assign(size, -1);
    std::map<std::string, std::vector<int>> groups;
    for (int row = 0; row < size; ++row) {
        if (column_ < 0 || column_ >= columnCount()) {
            inverse_[row] = row;
            rows_.push_back(row);
        } else {
            groups[source_->text({row, column_}).value_or("")].push_back(row);
        }
    }
    for (const auto& [name, group] : groups) {
        headers_[rowCount()] = {name, static_cast<int>(group.size())};
        rows_.push_back(-1);
        if (collapsed_.contains(name)) continue;
        for (int row : group) {
            inverse_[row] = rowCount();
            rows_.push_back(row);
        }
    }
}

bool GroupedItemModel::toggle(int row) {
    const auto found = headers_.find(row);
    if (found == headers_.end()) return false;
    const auto& name = found->second.first;
    if (!collapsed_.erase(name)) collapsed_.insert(name);
    rebuild();
    notifyChanged();
    return true;
}

int GroupedItemModel::sourceRow(int row) const {
    return row >= 0 && row < rowCount() ? rows_[row] : -1;
}
std::optional<std::string> GroupedItemModel::rowKey(int row) const {
    const int mapped = sourceRow(row);
    return mapped >= 0 ? source_->rowKey(mapped) : std::nullopt;
}
int GroupedItemModel::rowForKey(std::string_view key) const {
    const int mapped = source_ ? source_->rowForKey(key) : -1;
    return mapped >= 0 && mapped < static_cast<int>(inverse_.size()) ? inverse_[mapped] : -1;
}
std::optional<std::string> GroupedItemModel::headerData(int column) const {
    return source_ ? source_->headerData(column) : std::nullopt;
}
std::optional<std::string> GroupedItemModel::data(const ItemIndex& index, ItemRole role) const {
    if (!index.isValid() || index.column >= columnCount() || index.row >= rowCount()) return {};
    if (!isGroup(index.row)) return source_->data({sourceRow(index.row), index.column}, role);
    if (role != ItemRole::Display || index.column != 0) return {};
    const auto& [name, size] = headers_.at(index.row);
    return std::format("{} {} ({})", collapsed_.contains(name) ? "+" : "-", name, size);
}
bool GroupedItemModel::setData(const ItemIndex& index, ItemRole role, std::string value) {
    const int row = sourceRow(index.row);
    return row >= 0 && index.column >= 0 && index.column < columnCount() &&
           source_->setData({row, index.column}, role, std::move(value));
}
void GroupedItemModel::sort(int column, bool ascending) {
    if (!source_) return;
    bool notified = false;
    ScopedConnection watch = source_->changed.connect([&] { notified = true; });
    source_->sort(column, ascending);
    if (!notified) sourceChanged();
}

}  // namespace aurora
