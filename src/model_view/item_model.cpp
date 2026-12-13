// Aurora UI: P7 generic item model, proxy and selection implementations.
module aurora.models;

import std;

namespace aurora {

SortFilterProxyModel::SortFilterProxyModel(std::shared_ptr<ItemModel> source) {
    setSource(std::move(source));
}

void SortFilterProxyModel::setSource(std::shared_ptr<ItemModel> source) {
    // A proxy chain must terminate at a source model.
    for (auto* node = source.get(); node;) {
        if (node == this) return;
        auto* proxy = dynamic_cast<SortFilterProxyModel*>(node);
        node = proxy ? proxy->source_.get() : nullptr;
    }
    source_changed_.disconnect();
    source_ = std::move(source);
    detail::ModelAccess::follow(*this, source_.get());
    if (source_) {
        source_changed_ = source_->changed.connect([this] {
            sourceChanged(source_->activeChange());
        });
    }
    rebuild();
    notifyReset();
}

void SortFilterProxyModel::setFilter(RowFilter filter) {
    filter_ = std::move(filter);
    rebuild();
    notifyChanged();
}

void SortFilterProxyModel::clearFilter() {
    filter_ = {};
    rebuild();
    notifyChanged();
}

void SortFilterProxyModel::setSort(int column, bool ascending) {
    sort_column_ = column;
    sort_ascending_ = ascending;
    rebuild();
    notifyChanged();
}

void SortFilterProxyModel::clearSort() {
    sort_column_ = -1;
    rebuild();
    notifyChanged();
}

void SortFilterProxyModel::refresh() {
    rebuild();
    notifyChanged();
}

void SortFilterProxyModel::readKey(int row) {
    keys_[row] = source_->data({row, sort_column_}, ItemRole::Display).value_or("");
}

bool SortFilterProxyModel::before(int a, int b) const {
    if (sort_column_ < 0 || keys_[a] == keys_[b]) return a < b;
    return sort_ascending_ ? keys_[a] < keys_[b] : keys_[a] > keys_[b];
}

void SortFilterProxyModel::reindex() {
    inverse_.assign(source_ ? std::max(0, source_->rowCount()) : 0, -1);
    for (int i = 0; i < rowCount(); ++i) inverse_[rows_[i]] = i;
}

void SortFilterProxyModel::rebuild() {
    rows_.clear();
    keys_.clear();
    const int count = source_ ? std::max(0, source_->rowCount()) : 0;
    rows_.reserve(count);
    if (sort_column_ >= 0) keys_.resize(count);
    for (int row = 0; row < count; ++row) {
        if (filter_ && !filter_({row, 0})) continue;
        if (sort_column_ >= 0) readKey(row);
        rows_.push_back(row);
    }
    if (sort_column_ >= 0) {
        std::sort(rows_.begin(), rows_.end(), [this](int a, int b) { return before(a, b); });
    }
    reindex();
}

std::optional<std::string> SortFilterProxyModel::rowKey(int row) const {
    const int mapped = sourceRow(row);
    return mapped < 0 ? std::nullopt : source_->rowKey(mapped);
}

int SortFilterProxyModel::rowForKey(std::string_view key) const {
    const int row = source_ ? source_->rowForKey(key) : -1;
    return row >= 0 && row < static_cast<int>(inverse_.size()) ? inverse_[row] : -1;
}

ItemIndex SortFilterProxyModel::mapToSource(const ItemIndex& proxy_index) const {
    if (proxy_index.row < 0 || proxy_index.row >= static_cast<int>(rows_.size()) ||
        source_ == nullptr || proxy_index.column < 0 ||
        proxy_index.column >= source_->columnCount()) {
        return {};
    }
    return ItemIndex{rows_[static_cast<std::size_t>(proxy_index.row)], proxy_index.column};
}

ItemIndex SortFilterProxyModel::mapFromSource(const ItemIndex& source_index) const {
    if (source_ == nullptr || source_index.column < 0 ||
        source_index.column >= source_->columnCount()) {
        return {};
    }
    if (source_index.row < 0 || source_index.row >= static_cast<int>(inverse_.size()) ||
        inverse_[source_index.row] < 0) return {};
    return {inverse_[source_index.row], source_index.column};
}

int SortFilterProxyModel::sourceRow(int proxy_row) const {
    if (proxy_row < 0 || proxy_row >= static_cast<int>(rows_.size())) {
        return -1;
    }
    return rows_[static_cast<std::size_t>(proxy_row)];
}

int SortFilterProxyModel::rowCount() const {
    return static_cast<int>(rows_.size());
}

int SortFilterProxyModel::columnCount() const {
    return source_ != nullptr ? source_->columnCount() : 0;
}

std::optional<std::string> SortFilterProxyModel::data(const ItemIndex& index,
                                                      ItemRole role) const {
    const ItemIndex mapped = mapToSource(index);
    return mapped.isValid() ? source_->data(mapped, role) : std::nullopt;
}

bool SortFilterProxyModel::setData(const ItemIndex& index, ItemRole role, std::string value) {
    const ItemIndex mapped = mapToSource(index);
    return mapped.isValid() && source_->setData(mapped, role, std::move(value));
}

std::optional<std::string> SortFilterProxyModel::headerData(int column) const {
    return source_ != nullptr ? source_->headerData(column) : std::nullopt;
}

void SortFilterProxyModel::sort(int column, bool ascending) {
    setSort(column, ascending);
}

}  // namespace aurora
