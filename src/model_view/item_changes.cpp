module aurora.models;

import std;

namespace aurora {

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
    if (change.kind == ItemChangeKind::Reset) reset.emit();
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

}  // namespace aurora
