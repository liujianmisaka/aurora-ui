// Aurora UI: P7 generic item model, proxy and selection implementations.
module aurora.models;

import std;

namespace aurora {

SortFilterProxyModel::SortFilterProxyModel(std::shared_ptr<ItemModel> source) {
    setSource(std::move(source));
}

void SortFilterProxyModel::setSource(std::shared_ptr<ItemModel> source) {
    source_changed_ = ScopedConnection();
    source_reset_ = ScopedConnection();
    pending_reset_ = false;
    source_ = std::move(source);
    if (source_) {
        source_reset_ = source_->reset.connect([this] { pending_reset_ = true; });
        source_changed_ = source_->changed.connect([this] {
            const bool reset_requested = std::exchange(pending_reset_, false);
            rebuild();
            if (reset_requested) notifyReset();
            else notifyChanged();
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

void SortFilterProxyModel::rebuild() {
    rows_.clear();
    if (source_ == nullptr) {
        return;
    }
    const int count = source_->rowCount();
    rows_.reserve(static_cast<std::size_t>(std::max(0, count)));
    for (int row = 0; row < count; ++row) {
        if (filter_ && !filter_(ItemIndex{row, 0})) {
            continue;
        }
        rows_.push_back(row);
    }
    if (sort_column_ >= 0) {
        std::vector<std::string> keys;
        keys.reserve(rows_.size());
        for (int row : rows_) {
            keys.push_back(source_->data(ItemIndex{row, sort_column_}, ItemRole::Display)
                               .value_or(""));
        }
        std::vector<std::size_t> indices(rows_.size());
        std::iota(indices.begin(), indices.end(), std::size_t{0});
        std::stable_sort(indices.begin(), indices.end(),
                         [&keys, this](std::size_t left, std::size_t right) {
                             return sort_ascending_ ? keys[left] < keys[right]
                                                    : keys[left] > keys[right];
                         });
        std::vector<int> sorted(rows_.size());
        for (std::size_t index = 0; index < indices.size(); ++index) {
            sorted[index] = rows_[indices[index]];
        }
        rows_ = std::move(sorted);
    }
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
    for (std::size_t index = 0; index < rows_.size(); ++index) {
        if (rows_[index] == source_index.row) {
            return ItemIndex{static_cast<int>(index), source_index.column};
        }
    }
    return {};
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

ItemSelectionModel::ItemSelectionModel(std::shared_ptr<ItemModel> model)
    : model_(std::move(model)) { observe(); }

ItemSelectionModel::ItemSelectionModel(ItemSelectionModel&& other) {
    *this = std::move(other);
}

ItemSelectionModel& ItemSelectionModel::operator=(ItemSelectionModel&& other) {
    if (this == &other) return *this;
    model_ = std::move(other.model_);
    other.observe();  // Disconnect subscriptions that captured the old address.
    current_row_ = std::exchange(other.current_row_, -1);
    selected_ = std::move(other.selected_);
    currentChanged = std::move(other.currentChanged);
    selectionChanged = std::move(other.selectionChanged);
    observe();
    return *this;
}

void ItemSelectionModel::observe() {
    model_reset_ = ScopedConnection();
    model_changed_ = ScopedConnection();
    if (!model_) return;
    model_reset_ = model_->reset.connect([this] { clear(); });
    model_changed_ = model_->changed.connect([this] {
        const int count = std::max(0, model_->rowCount());
        const bool drop_current = current_row_ >= count;
        if (drop_current) current_row_ = count - 1;
        const auto removed = std::erase_if(selected_, [count](int row) { return row >= count; });
        if (drop_current) currentChanged.emit(current_row_);
        if (removed) selectionChanged.emit();
    });
}

void ItemSelectionModel::setModel(std::shared_ptr<ItemModel> model) {
    model_ = std::move(model);
    observe();
    current_row_ = -1;
    selected_.clear();
    currentChanged.emit(-1);
    selectionChanged.emit();
}

void ItemSelectionModel::setCurrentRow(int row) {
    const int clamped =
        model_ == nullptr ? -1 : std::clamp(row, -1, model_->rowCount() - 1);
    if (clamped == current_row_) {
        return;
    }
    current_row_ = clamped;
    currentChanged.emit(current_row_);
}

void ItemSelectionModel::selectRow(int row, bool select) {
    if (model_ == nullptr || row < 0 || row >= model_->rowCount()) {
        return;
    }
    const auto found = std::find(selected_.begin(), selected_.end(), row);
    if (select && found == selected_.end()) {
        selected_.push_back(row);
        std::sort(selected_.begin(), selected_.end());
        current_row_ = row;
        currentChanged.emit(current_row_);
        selectionChanged.emit();
    } else if (!select && found != selected_.end()) {
        selected_.erase(found);
        selectionChanged.emit();
    }
}

void ItemSelectionModel::clear() {
    if (selected_.empty() && current_row_ < 0) {
        return;
    }
    selected_.clear();
    current_row_ = -1;
    currentChanged.emit(-1);
    selectionChanged.emit();
}

bool ItemSelectionModel::isRowSelected(int row) const {
    return std::binary_search(selected_.begin(), selected_.end(), row);
}

}  // namespace aurora
