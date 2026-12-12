module aurora.models;

import std;

namespace aurora {

void SortFilterProxyModel::adjustCells(ItemChange change) {
    const bool sortKey = change.firstColumn <= sort_column_ && sort_column_ <= change.lastColumn &&
                         (!change.role || change.role == ItemRole::Display);
    const int first = change.firstRow;
    const int end = first + change.count;
    const auto order = [this](int a, int b) { return before(a, b); };
    if (change.count == 1) {
        const int old = inverse_[first];
        const bool visible = !filter_ || filter_({first, 0});
        if (visible && sort_column_ >= 0 && (old < 0 || sortKey)) readKey(first);
        if (!visible && old < 0) return;
        int next = old;
        if (!visible || old < 0 || sortKey) {
            if (old >= 0) rows_.erase(rows_.begin() + old);
            next = -1;
            if (visible) {
                const auto pos = std::lower_bound(rows_.begin(), rows_.end(), first, order);
                next = static_cast<int>(pos - rows_.begin());
                rows_.insert(pos, first);
            }
            if (old != next) reindex();
        }
        if (next == old) {
            change.firstRow = next;
            publish(change);
        } else if (old < 0) {
            notifyRowsInserted(next, 1);
        } else if (next < 0) {
            notifyRowsRemoved(old, 1);
        } else {
            // A key edit both moves the record and modifies its payload.
            change.kind = ItemChangeKind::Move;
            change.firstRow = old;
            change.destination = next;
            publish(change);
        }
        return;
    }

    if (!filter_ && sort_column_ < 0) {
        publish(change);
        return;
    }
    // Merge a changed range as a batch. Its image may be discontiguous.
    std::erase_if(rows_, [&](int row) { return row >= first && row < end; });
    const auto prefix = rows_.size();
    for (int row = first; row < end; ++row) {
        if (filter_ && !filter_({row, 0})) continue;
        if (sort_column_ >= 0 && (sortKey || inverse_[row] < 0)) readKey(row);
        rows_.push_back(row);
    }
    std::sort(rows_.begin() + prefix, rows_.end(), order);
    std::inplace_merge(rows_.begin(), rows_.begin() + prefix, rows_.end(), order);
    reindex();
    notifyChanged();
}

void SortFilterProxyModel::sourceChanged(ItemChange change) {
    const int oldSize = static_cast<int>(inverse_.size());
    const int size = std::max(0, source_->rowCount());
    const int first = change.firstRow;
    const int count = change.count;
    const int dest = change.destination;
    const auto kind = change.kind;
    const bool valid = first >= 0 && count > 0;
    if (kind == ItemChangeKind::Cells && valid && size == oldSize && first <= size - count) {
        adjustCells(change);
        return;
    }
    const bool insert = kind == ItemChangeKind::Insert && size - oldSize == count && first <= oldSize;
    const bool remove = kind == ItemChangeKind::Remove && oldSize - size == count && first <= size;
    const bool move = valid && kind == ItemChangeKind::Move && oldSize == size && first <= size - count &&
                      dest >= 0 && dest <= size - count;
    if (!valid || !(insert || remove || move)) {
        rebuild();
        if (kind == ItemChangeKind::Reset) notifyReset();
        else notifyChanged();
        return;
    }

    // Rebase cached keys using the old source coordinates. Filters are allowed
    // to depend on the row number, so reconsider all displaced records.
    std::vector<int> prior(oldSize);
    std::iota(prior.begin(), prior.end(), 0);
    if (insert) prior.insert(prior.begin() + first, count, -1);
    if (remove) prior.erase(prior.begin() + first, prior.begin() + first + count);
    if (move && dest < first)
        std::rotate(prior.begin() + dest, prior.begin() + first, prior.begin() + first + count);
    if (move && dest > first)
        std::rotate(prior.begin() + first, prior.begin() + first + count, prior.begin() + dest + count);

    auto keys = std::move(keys_);
    if (sort_column_ >= 0) keys_.resize(size);
    rows_.clear();
    for (int row = 0; row < size; ++row) {
        const int was = prior[row];
        const bool edited = move && row == dest && change.firstColumn >= 0;
        if (filter_ && !(was == row && !edited ? inverse_[was] >= 0 : filter_({row, 0}))) continue;
        rows_.push_back(row);
        if (sort_column_ < 0) continue;
        if (was < 0 || inverse_[was] < 0 ||
            (edited && change.firstColumn <= sort_column_ && sort_column_ <= change.lastColumn))
            readKey(row);
        else
            keys_[row] = std::move(keys[was]);
    }
    if (sort_column_ >= 0)
        std::sort(rows_.begin(), rows_.end(), [this](int a, int b) { return before(a, b); });
    reindex();
    if (!filter_ && sort_column_ < 0) publish(change);
    else notifyChanged();
}

}  // namespace aurora
