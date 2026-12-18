module aurora.models;

import std;

namespace aurora {

bool detail::DatasetRef::matches(const ItemModel& model) const {
    return owner_.lock() == model.dataset_ && current();
}

std::optional<ItemTargets> ItemTargets::capture(const ItemModel& model,
        std::span<const std::string> keys, const Revision& revision) {
    if (keys.empty() || !revision) return {};
    ItemTargets result(model);
    std::unordered_set<std::string> seen;
    for (const auto& key : keys) {
        if (key.empty() || !seen.insert(key).second) return {};
        auto version = revision(key);
        if (!version) return {};
        result.keys_.push_back(key);
        result.revisions_.push_back(*version);
    }
    if (!result.dataset_.current()) return {};
    return result;
}

bool ItemTargets::current(const ItemModel& model, const Revision& revision) const {
    if (!revision || !dataset_.matches(model) || keys_.empty()) return false;
    for (std::size_t i = 0; i < keys_.size(); ++i)
        if (revision(keys_[i]) != revisions_[i]) return false;
    return dataset_.matches(model);
}

ModelCheck::ModelCheck(std::shared_ptr<ItemModel> model, std::shared_ptr<ItemSelectionModel> selection)
    : model_(std::move(model)), selection_(std::move(selection)) {
    if (!model_) {
        error_ = "Missing model";
        return;
    }
    inspect({});
    subscription_ = model_->changed.connect([this] {
        if (ok()) inspect(model_->activeChange());
    });
}

void ModelCheck::inspect(ItemChange c) {
    const int rows = model_->rowCount(), columns = model_->columnCount();
    if (rows < 0 || columns < 0) {
        error_ = "Negative dimensions";
        return;
    }
    std::vector<std::string> next;
    std::unordered_set<std::string> seen;
    auto* proxy = dynamic_cast<SortFilterProxyModel*>(model_.get());
    for (int row = 0; row < rows; ++row) {
        auto key = model_->rowKey(row);
        if (!key || key->empty() || !seen.insert(*key).second) {
            error_ = std::format("Missing or duplicate key at row {}", row);
            return;
        }
        if (model_->rowForKey(*key) != row) {
            error_ = std::format("Bad inverse for key {}", *key);
            return;
        }
        if (proxy) {
            const auto mapped = proxy->mapToSource({row, 0});
            if (!proxy->source() || mapped.row < 0 || mapped.row >= proxy->source()->rowCount() ||
                proxy->source()->rowKey(mapped.row) != key || proxy->mapFromSource(mapped) != ItemIndex{row, 0}) {
                error_ = std::format("Invalid projection at row {}", row);
                return;
            }
        }
        next.push_back(*key);
    }

    const int old = static_cast<int>(keys_.size());
    const auto fits = [&](int size) {
        return c.firstRow >= 0 && c.count > 0 && c.firstRow <= size && c.count <= size - c.firstRow;
    };
    bool valid = true;
    switch (c.kind) {
    case ItemChangeKind::Cells:
        valid = fits(rows) && c.firstColumn >= 0 && c.lastColumn >= c.firstColumn &&
                c.lastColumn < columns && keys_ == next;
        break;
    case ItemChangeKind::Insert:
        valid = fits(rows) && rows - old == c.count;
        if (valid) {
            keys_.insert(keys_.begin() + c.firstRow, next.begin() + c.firstRow, next.begin() + c.firstRow + c.count);
            valid = keys_ == next;
        }
        break;
    case ItemChangeKind::Remove:
        valid = fits(old) && old - rows == c.count;
        if (valid) {
            keys_.erase(keys_.begin() + c.firstRow, keys_.begin() + c.firstRow + c.count);
            valid = keys_ == next;
        }
        break;
    case ItemChangeKind::Move:
        valid = fits(old) && old == rows && c.destination >= 0 && c.destination <= old - c.count;
        if (valid) {
            const auto first = keys_.begin() + c.firstRow;
            std::vector<std::string> block(first, first + c.count);
            keys_.erase(first, first + c.count);
            keys_.insert(keys_.begin() + c.destination, block.begin(), block.end());
            valid = keys_ == next;
        }
        break;
    default: break;
    }
    if (!valid) {
        error_ = std::format("Invalid change at row {} count {} ({} -> {})", c.firstRow, c.count, old, rows);
        return;
    }
    if (selection_) {
        const auto& selected = selection_->selectedRows();
        const int current = selection_->currentRow();
        if (selection_->model() != model_ || current < -1 || current >= rows ||
            !std::ranges::is_sorted(selected) ||
            std::adjacent_find(selected.begin(), selected.end()) != selected.end() ||
            std::ranges::any_of(selected, [=](int r) { return r < 0 || r >= rows; }) ||
            std::ranges::any_of(selection_->hiddenKeys(), [&](const auto& k) { return seen.contains(k); }) ||
            (c.kind == ItemChangeKind::Reset &&
             (current != -1 || !selected.empty() || !selection_->hiddenKeys().empty())))
            error_ = "Selection invalid after model change";
    }
    keys_ = std::move(next);
}
} // namespace aurora
