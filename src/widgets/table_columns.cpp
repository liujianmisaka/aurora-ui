// Column order, frozen columns and horizontal scrolling.
module aurora.ui;

import std;

namespace aurora {

float TableView::columnWidthFor(int column) const {
    const Rect area = rect();
    const int columns = model_ != nullptr ? std::max(1, model_->columnCount()) : 1;
    if (column < 0 || column >= columns) {
        return 0.0f;
    }
    if (static_cast<int>(column_widths_.size()) == columns &&
        column_widths_[static_cast<std::size_t>(column)] > 0.0f) {
        return column_widths_[static_cast<std::size_t>(column)];
    }
    return area.width / static_cast<float>(columns);
}

float TableView::columnOffsetForVisual(int visual_column) const {
    float offset = 0.0f;
    for (int index = 0; index < visual_column; ++index) {
        offset += columnWidthFor(modelColumnForVisual(index));
    }
    return offset;
}

float TableView::frozenWidth() const {
    const int columns = model_ != nullptr ? model_->columnCount() : 0;
    const int frozen = std::clamp(frozen_columns_, 0, columns);
    float width = 0.0f;
    for (int index = 0; index < frozen; ++index) {
        width += columnWidthFor(modelColumnForVisual(index));
    }
    return width;
}

float TableView::maxHorizontalOffset() const {
    const int columns = model_ != nullptr ? model_->columnCount() : 0;
    float total = 0.0f;
    for (int index = 0; index < columns; ++index) {
        total += columnWidthFor(modelColumnForVisual(index));
    }
    return std::max(0.0f, total - rect().width);
}

float TableView::columnXForVisual(int visual_column) const {
    const int columns = model_ != nullptr ? model_->columnCount() : 0;
    const int frozen = std::clamp(frozen_columns_, 0, columns);
    const float area_x = rect().x;
    if (visual_column < frozen) {
        return area_x + columnOffsetForVisual(visual_column);
    }
    return area_x + frozenWidth() +
           (columnOffsetForVisual(visual_column) - frozenWidth()) - horizontal_offset_;
}

int TableView::visualColumnAtX(float x) const {
    const int columns = model_ != nullptr ? model_->columnCount() : 0;
    if (columns == 0) {
        return -1;
    }
    const int frozen = std::clamp(frozen_columns_, 0, columns);
    const float area_x = rect().x;
    if (x < area_x) {
        return -1;
    }
    if (x < area_x + frozenWidth()) {
        for (int visual = 0; visual < frozen; ++visual) {
            const float column_x = columnXForVisual(visual);
            if (x < column_x + columnWidthFor(modelColumnForVisual(visual))) {
                return visual;
            }
        }
        return frozen - 1;
    }
    const float scrolled_x = x - area_x - frozenWidth() + horizontal_offset_;
    float offset = 0.0f;
    for (int visual = frozen; visual < columns; ++visual) {
        const float width = columnWidthFor(modelColumnForVisual(visual));
        if (scrolled_x < offset + width) {
            return visual;
        }
        offset += width;
    }
    return columns - 1;
}

void TableView::setFrozenColumnCount(int count) {
    const int columns = model_ != nullptr ? model_->columnCount() : 0;
    frozen_columns_ = std::clamp(count, 0, columns);
    horizontal_offset_ = std::clamp(horizontal_offset_, 0.0f, maxHorizontalOffset());
    update();
}

void TableView::setHorizontalOffset(float offset) {
    horizontal_offset_ = std::clamp(offset, 0.0f, maxHorizontalOffset());
    update();
}

void TableView::ensureColumnOrder() const {
    const int columns = model_ != nullptr ? model_->columnCount() : 0;
    if (static_cast<int>(column_order_.size()) != columns) {
        column_order_.resize(static_cast<std::size_t>(columns));
        for (int index = 0; index < columns; ++index) {
            column_order_[static_cast<std::size_t>(index)] = index;
        }
    }
}

int TableView::modelColumnForVisual(int visual_column) const {
    ensureColumnOrder();
    if (visual_column < 0 || visual_column >= static_cast<int>(column_order_.size())) {
        return -1;
    }
    return column_order_[static_cast<std::size_t>(visual_column)];
}

int TableView::visualColumnForModel(int model_column) const {
    ensureColumnOrder();
    for (int index = 0; index < static_cast<int>(column_order_.size()); ++index) {
        if (column_order_[static_cast<std::size_t>(index)] == model_column) {
            return index;
        }
    }
    return 0;
}

void TableView::moveColumn(int from_visual, int to_visual) {
    const int columns = model_ != nullptr ? model_->columnCount() : 0;
    if (from_visual < 0 || to_visual < 0 || from_visual >= columns || to_visual >= columns ||
        from_visual == to_visual) {
        return;
    }
    ensureColumnOrder();
    const int moved = column_order_[static_cast<std::size_t>(from_visual)];
    column_order_.erase(column_order_.begin() + from_visual);
    column_order_.insert(column_order_.begin() + to_visual, moved);
    update();
}

void TableView::resetColumnOrder() {
    column_order_.clear();
    ensureColumnOrder();
    update();
}

std::vector<int> TableView::columnOrder() const {
    ensureColumnOrder();
    return column_order_;
}

void TableView::setColumnWidth(int column, float width) {
    const int columns = model_ != nullptr ? std::max(1, model_->columnCount()) : 0;
    if (column < 0 || column >= columns || width <= 0.0f) {
        return;
    }
    column_widths_.resize(static_cast<std::size_t>(columns), 0.0f);
    column_widths_[static_cast<std::size_t>(column)] = width;
    update();
}

float TableView::columnWidth(int column) const {
    return columnWidthFor(column);
}

void TableView::resetColumnWidths() {
    column_widths_.clear();
    update();
}

}  // namespace aurora
