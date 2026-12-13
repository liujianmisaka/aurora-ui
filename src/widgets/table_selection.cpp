module aurora.ui;

import std;

namespace aurora {

void TableView::setMultiSelect(bool enabled) {
    if (multi_select_ == enabled) return;
    multi_select_ = enabled;
    anchor_ = -1;
    anchor_key_.reset();
    if (auto selection = selection_) {
        std::vector<int> rows;
        if (enabled && current_row_ >= 0 && !isGroupRow(current_row_)) rows.push_back(current_row_);
        selection->replaceSelection(std::move(rows), current_row_);
    }
    update();
}

bool TableView::isGroupRow(int row) const {
    auto* grouped = dynamic_cast<GroupedItemModel*>(item_model_.get());
    return grouped && grouped->isGroup(row);
}

void TableView::selectRow(int row, Modifier modifiers) {
    auto selection = selection_;
    auto items = item_model_;
    if (!selection || !items || row < 0 || row >= items->rowCount()) return;
    if (auto* grouped = dynamic_cast<GroupedItemModel*>(items.get()); grouped && grouped->toggle(row)) return;
    if (!multi_select_) {
        selection->setCurrentRow(row);
        return;
    }
    const bool ctrl = hasModifier(modifiers, Modifier::Control);
    const bool shift = hasModifier(modifiers, Modifier::Shift);
    const detail::DatasetRef dataset(*items);
    if (!dataset.current()) return;
    if (!anchor_dataset_.current()) anchor_ = -1;
    else if (anchor_key_) anchor_ = items->rowForKey(*anchor_key_);
    if (!shift || anchor_ < 0 || anchor_ >= items->rowCount()) {
        anchor_dataset_ = dataset;
        anchor_ = row;
        anchor_key_ = items->rowKey(row);
    }
    std::vector<int> rows;
    if (ctrl) rows = selection->selectedRows();
    if (shift) {
        for (int i = std::min(anchor_, row); i <= std::max(anchor_, row); ++i)
            if (!isGroupRow(i)) rows.push_back(i);
    } else if (!ctrl || !std::erase(rows, row)) {
        rows.push_back(row);
    }
    selection->replaceSelection(std::move(rows), row);
}

}  // namespace aurora
