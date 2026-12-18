module aurora.models;

import std;

namespace aurora {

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
    current_key_ = std::exchange(other.current_key_, {});
    selected_keys_ = std::move(other.selected_keys_);
    exists_ = std::move(other.exists_);
    hidden_ = std::move(other.hidden_);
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
        // Cell-only events cannot change identity or order.
        if (model_->activeChange().kind != ItemChangeKind::Cells) reconcile();
    });
}

void ItemSelectionModel::reconcile() {
    const int count = std::max(0, model_->rowCount());
    const int previous = current_row_;
    const auto resolve = [&](const std::string& key) {
        const int mapped = model_->rowForKey(key);
        return mapped >= 0 && mapped < count && model_->rowKey(mapped) == key ? mapped : -1;
    };
    current_row_ = current_key_ ? resolve(*current_key_) : std::min(current_row_, count - 1);
    if (current_row_ < 0) current_key_.reset();

    std::vector<int> rows;
    std::unordered_map<int, std::string> keys;
    std::set<std::string> hidden;
    const auto restore = [&](const std::string& key) {
        if (const int mapped = resolve(key); mapped >= 0) {
            rows.push_back(mapped);
            keys.emplace(mapped, key);
        } else if (exists_ && exists_(key)) {
            hidden.insert(key);
        }
    };
    for (const auto& key : hidden_) restore(key);
    for (int row : selected_) {
        auto entry = selected_keys_.find(row);
        if (entry == selected_keys_.end()) {
            if (row < count) rows.push_back(row);
        } else restore(entry->second);
    }
    std::sort(rows.begin(), rows.end());
    const bool changed = rows != selected_ || keys != selected_keys_ || hidden != hidden_;
    hidden_ = std::move(hidden);
    selected_ = std::move(rows);
    selected_keys_ = std::move(keys);
    if (previous != current_row_) currentChanged.emit(current_row_);
    if (changed) selectionChanged.emit();
}

void ItemSelectionModel::retainHiddenKeys(std::function<bool(std::string_view)> exists) {
    exists_ = std::move(exists);
    if (model_) reconcile();
}

void ItemSelectionModel::discardHidden() {
    if (hidden_.empty()) return;
    hidden_.clear();
    selectionChanged.emit();
}

void ItemSelectionModel::setModel(std::shared_ptr<ItemModel> model) {
    exists_ = {};
    hidden_.clear();
    model_ = std::move(model);
    observe();
    current_row_ = -1;
    selected_.clear();
    current_key_.reset();
    selected_keys_.clear();
    currentChanged.emit(-1);
    selectionChanged.emit();
}

void ItemSelectionModel::setCurrentRow(int row) {
    const int clamped =
        model_ == nullptr ? -1 : std::clamp(row, -1, model_->rowCount() - 1);
    if (clamped == current_row_) {
        return;
    }
    current_key_ = clamped < 0 ? std::nullopt : model_->rowKey(clamped);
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
        current_key_ = model_->rowKey(row);
        if (current_key_) selected_keys_[row] = *current_key_;
        current_row_ = row;
        currentChanged.emit(current_row_);
        selectionChanged.emit();
    } else if (!select && found != selected_.end()) {
        selected_keys_.erase(row);
        selected_.erase(found);
        selectionChanged.emit();
    }
}

void ItemSelectionModel::replaceSelection(std::vector<int> rows, int current) {
    if (!model_) return;
    const int count = model_->rowCount();
    std::erase_if(rows, [count](int row) { return row < 0 || row >= count; });
    std::sort(rows.begin(), rows.end());
    rows.erase(std::unique(rows.begin(), rows.end()), rows.end());
    const bool changed = rows != selected_;
    selected_ = std::move(rows);
    selected_keys_.clear();
    for (int row : selected_)
        if (auto key = model_->rowKey(row)) selected_keys_.emplace(row, *key);
    setCurrentRow(current);
    if (changed) selectionChanged.emit();
}

void ItemSelectionModel::clear() {
    if (hidden_.empty() && selected_.empty() && current_row_ < 0) {
        return;
    }
    hidden_.clear();
    selected_.clear();
    current_key_.reset();
    selected_keys_.clear();
    current_row_ = -1;
    currentChanged.emit(-1);
    selectionChanged.emit();
}

bool ItemSelectionModel::isRowSelected(int row) const {
    return std::binary_search(selected_.begin(), selected_.end(), row);
}

}  // namespace aurora
