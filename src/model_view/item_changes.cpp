module aurora.models;

import std;

namespace aurora {

detail::DatasetRef::DatasetRef(const ItemModel& model)
    : owner_(model.dataset_), version_(model.dataset_->version) {}

bool detail::DatasetRef::current() const {
    const auto state = owner_.lock();
    return state && state->version == version_ && state->current();
}

std::optional<std::string> ItemModel::rowKey(int) const { return {}; }

int ItemModel::rowForKey(std::string_view key) const {
    const int count = rowCount();
    for (int row = 0; row < count; ++row)
        if (rowKey(row) == key) return row;
    return -1;
}

void ItemModel::publish(ItemChange change) {
    // A nested notification must restore the enclosing event. Keep the state
    // alive independently of listeners releasing their last model reference.
    struct Restore {
        std::shared_ptr<ItemChange> state;
        ItemChange prior;
        ~Restore() { *state = prior; }
    } restore{change_, std::exchange(*change_, change)};
    ++dataset_->changes;
    if (change.kind == ItemChangeKind::Reset) {
        dataset_->reset();
        reset.emit();
    }
    changed.emit();
}

void ItemModel::notifyCellsChanged(ItemIndex first, ItemIndex last, std::optional<ItemRole> role) {
    if (!first.isValid() || last.row < first.row || last.column < first.column ||
        last.row >= rowCount() || last.column >= columnCount()) {
        notifyChanged();
        return;
    }
    publish({ItemChangeKind::Cells, first.row, last.row - first.row + 1,
             first.column, last.column, role});
}

void ItemModel::notifyRowsInserted(int first, int count) {
    publish({ItemChangeKind::Insert, first, count});
}
void ItemModel::notifyRowsRemoved(int first, int count) {
    publish({ItemChangeKind::Remove, first, count});
}
void ItemModel::notifyRowsMoved(int first, int count, int destination) {
    publish({.kind = ItemChangeKind::Move, .firstRow = first, .count = count,
             .destination = destination});
}

bool editItem(UndoStack& stack, const std::shared_ptr<ItemModel>& model,
              ItemIndex index, std::string value, std::string label) {
    if (!model || !index.isValid() || index.row >= model->rowCount() ||
        index.column >= model->columnCount()) return false;
    const detail::DatasetRef dataset(*model);
    if (!dataset.current()) return false;
    const auto key = model->rowKey(index.row);
    if (!key || model->rowForKey(*key) != index.row) return false;
    const auto read = [](const ItemModel& source, ItemIndex i) {
        auto result = source.data(i, ItemRole::Edit);
        return result ? result : source.text(i);
    };
    const auto old = read(*model, index);
    if (!old || *old == value) return false;
    const auto write = [weak = std::weak_ptr(model), dataset, key = *key, column = index.column, read](
                           const std::string& expected, const std::string& next) {
        auto source = weak.lock();
        if (!source || !dataset.current() || column >= source->columnCount()) return false;
        const ItemIndex target{source->rowForKey(key), column};
        return target.isValid() && target.row < source->rowCount() &&
               source->rowKey(target.row) == key && read(*source, target) == expected && dataset.current() &&
               source->setData(target, ItemRole::Edit, next);
    };
    return stack.execute({std::move(label), [=] { return write(*old, value); },
                           [=] { return write(value, *old); }});
}

}  // namespace aurora
