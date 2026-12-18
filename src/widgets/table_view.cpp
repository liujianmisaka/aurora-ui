// Aurora module implementation unit: model/view table widget.
module aurora.ui;

import std;

namespace aurora {

namespace {

constexpr float kHeaderHeight = 32.0f;
constexpr float kCellPadding = 8.0f;
constexpr float kScrollbarWidth = 8.0f;
}

TableView::TableView() : Widget("TableView") {
    setFocusPolicy(FocusPolicy::StrongFocus);
}

TableView::~TableView() = default;

void TableView::setModel(std::shared_ptr<TableModel> model) {
    if (!specs_.empty()) {
        std::vector<std::string> keys;
        for (const auto& spec : specs_) keys.push_back(spec.key);
        if (model && model->columnCount() == static_cast<int>(keys.size())) {
            (void)setMappedModel(std::move(model), keys);
            return;
        }
        mapped_.clear();
        column_widths_.clear();
        column_order_.clear();
    }
    bindModels(model, asItemModel(model));
}

void TableView::setModel(std::shared_ptr<ItemModel> model) {
    if (!specs_.empty()) {
        mapped_.clear();
        column_widths_.clear();
        column_order_.clear();
    }
    bindModels(asTableModel(model), model);
}

void TableView::bindModels(std::shared_ptr<TableModel> table, std::shared_ptr<ItemModel> items) {
    finishEditing(false);
    filter_proxy_.reset();
    column_filters_.clear();
    ++model_revision_;
    model_changed_connection_ = ScopedConnection();
    model_ = std::move(table);
    item_model_ = std::move(items);
    current_row_ = -1;
    first_visible_row_ = 0;
    setSelectionModel(nullptr).value();
    if (model_) {
        model_changed_connection_ = model_->changed.connect([this] {
            // The adapter can be notified before the shared selection. Do not
            // write old coordinates back into that selection during dispatch.
            const auto change = item_model_->activeChange();
            if (change.kind == ItemChangeKind::Cells) {
                const int end = change.firstRow + change.count;
                if (edit_row_ >= change.firstRow && edit_row_ < end &&
                    edit_column_ >= change.firstColumn && edit_column_ <= change.lastColumn)
                    finishEditing(false);
                const auto [first, count] = visibleRowRange();
                for (int row = std::max(first, change.firstRow); row < std::min(first + count, end); ++row)
                    update(rowRect(row));
                return;
            }
            ++model_revision_;
            finishEditing(false);
            first_visible_row_ = std::clamp(first_visible_row_, 0, std::max(0, model_->rowCount() - 1));
            update();
        });
    }
    update();
}

Status TableView::setSelectionModel(std::shared_ptr<ItemSelectionModel> selection) {
    if (selection && selection->model() != item_model_) {
        return std::unexpected(Error::make(ErrorCode::InvalidArgument, "different selection source"));
    }
    anchor_ = -1;
    anchor_key_.reset();
    current_connection_ = ScopedConnection();
    selection_connection_ = ScopedConnection();
    selection_ = selection ? std::move(selection) : std::make_shared<ItemSelectionModel>(item_model_);
    current_connection_ = selection_->currentChanged.connect([this](int row) {
        if (selection_->model() != item_model_) {
            setSelectionModel(nullptr).value();
            return;
        }
        applyCurrentRow(row);
    });
    selection_connection_ = selection_->selectionChanged.connect([this] { update(); });
    applyCurrentRow(selection_->currentRow());
    update();
    return {};
}

void TableView::setItemDelegate(std::shared_ptr<ItemDelegate> delegate) {
    item_delegate_ = std::move(delegate);
    update();
}

void TableView::clearItemDelegate() {
    item_delegate_.reset();
    update();
}

void TableView::setSortingEnabled(bool enabled) {
    sorting_enabled_ = enabled;
    if (!enabled) {
        sort_column_ = -1;
        update();
    }
}

void TableView::setColumnReorderEnabled(bool enabled) {
    column_reorder_enabled_ = enabled;
    if (!enabled) {
        drag_visual_column_ = -1;
        dragging_column_ = false;
    }
}

void TableView::setEditable(bool editable) {
    editable_ = editable;
    if (!editable_) {
        finishEditing(false);
    }
}

Rect TableView::cellRect(int row, int column) const {
    const Rect bounds = rowRect(row);
    if (bounds.isEmpty() || column < 0 || column >= model_->columnCount()) return {};
    return {columnXForVisual(visualColumnForModel(column)), bounds.y, columnWidthFor(column), bounds.height};
}

void TableView::resizeEvent(ResizeEvent& event) {
    Widget::resizeEvent(event);
    columnsChanged();
}

Rect TableView::visibleRowRect(int row) const {
    const Rect area = rect();
    const Rect body{area.x, area.y + kHeaderHeight, area.width, area.height - kHeaderHeight};
    return rowRect(row).intersected(body);
}

Rect TableView::visibleCellRect(int row, int column) const {
    const Rect bounds = visibleRowRect(row);
    if (bounds.isEmpty()) return {};
    for (const auto& slot : visibleColumns()) {
        if (slot.column == column) return slot.logical.intersected(slot.band).intersected(bounds);
    }
    return {};
}

void TableView::positionEditor() {
    Widget* editor = custom_editor_ ? custom_editor_ : editor_;
    if (!editor) return;
    // Hiding a scrolled-out editor retains the same child and its draft.
    const Rect bounds = visibleCellRect(edit_row_, edit_column_);
    if (bounds.isEmpty()) {
        editor->hide();
        return;
    }
    editor->setGeometry(bounds);
    if (editor == custom_editor_ || editor == editor_) editor->show();
}

void TableView::refresh() {
    // Row numbers may now refer to different records.
    ++model_revision_;
    finishEditing(false);
    clampCurrentRow();
    update();
}

void TableView::setCurrentRow(int row) {
    // A listener may replace the model during the change.
    if (auto selection = selection_) selection->setCurrentRow(row);
}

void TableView::applyCurrentRow(int row) {
    if (model_ == nullptr) {
        return;
    }
    const int clamped = std::clamp(row, -1, std::max(-1, model_->rowCount() - 1));
    if (clamped == current_row_) {
        return;
    }
    const int previous_row = current_row_;
    const int previous_first = first_visible_row_;
    current_row_ = clamped;
    scrollToCurrent();
    if (first_visible_row_ != previous_first) {
        positionEditor();
        update();
    } else {
        if (previous_row >= 0) {
            update(rowRect(previous_row));
        }
        if (current_row_ >= 0) {
            update(rowRect(current_row_));
        }
    }
    currentChanged.emit(current_row_);
}

void TableView::setRowHeight(float row_height) {
    row_height_ = std::max(16.0f, row_height);
    positionEditor();
    update();
}

Rect TableView::rowRect(int row) const {
    if (model_ == nullptr || row < 0 || row >= model_->rowCount()) {
        return {};
    }
    const Rect area = rect();
    const float y = area.y + kHeaderHeight +
                    static_cast<float>(row - first_visible_row_) * row_height_;
    return {area.x, y, area.width, row_height_};
}

Rect TableView::cellBounds(int row, int column) const {
    return cellRect(row, column);
}

std::pair<int, int> TableView::visibleRowRange() const {
    if (model_ == nullptr) {
        return {0, 0};
    }
    const int row_count = model_->rowCount();
    const float row_area = std::max(0.0f, rect().height - kHeaderHeight);
    const int visible = row_height_ > 0.0f
                            ? static_cast<int>(std::ceil(row_area / row_height_))
                            : 0;
    const int first = std::clamp(first_visible_row_, 0, std::max(0, row_count - 1));
    const int count = std::max(0, std::min(visible + 1, row_count - first));
    return {first, count};
}

Size TableView::sizeHint() const {
    return {480.0f, 320.0f};
}

int TableView::rowAt(Point position) const {
    if (model_ == nullptr || position.y < kHeaderHeight) {
        return -1;
    }
    const int visible_row = static_cast<int>((position.y - kHeaderHeight) / row_height_);
    if (visible_row < 0) {
        return -1;
    }
    const int row = first_visible_row_ + visible_row;
    return row < model_->rowCount() ? row : -1;
}

void TableView::clampCurrentRow() {
    if (model_ == nullptr) {
        current_row_ = -1;
        first_visible_row_ = 0;
        return;
    }
    first_visible_row_ = std::clamp(first_visible_row_, 0, std::max(0, model_->rowCount() - 1));
    // Manual refresh follows the same selection path as a model notification.
    setCurrentRow(current_row_);
}

void TableView::scrollToCurrent() {
    if (current_row_ < 0) {
        return;
    }
    const int visible_rows = std::max(1, static_cast<int>((rect().height - kHeaderHeight) / row_height_));
    if (current_row_ < first_visible_row_) {
        first_visible_row_ = current_row_;
    } else if (current_row_ >= first_visible_row_ + visible_rows) {
        first_visible_row_ = current_row_ - visible_rows + 1;
    }
}

void TableView::paintEvent(PaintEvent& event) {
    Painter& painter = event.painter();
    const Theme& current_theme = theme();
    const Rect area = rect();
    if (area.isEmpty()) {
        return;
    }
    const StyleProperties table_style = resolvedStyle();
    painter.fillRect(area, table_style.background.value_or(current_theme.palette.surface));

    const int columns = model_ != nullptr ? std::max(1, model_->columnCount()) : 0;
    const float row_area_top = area.y + kHeaderHeight;
    const float row_area_height = std::max(0.0f, area.height - kHeaderHeight);
    const int visible_rows = row_height_ > 0.0f
                                 ? static_cast<int>(std::ceil(row_area_height / row_height_))
                                 : 0;
    clampCurrentRow();

    const auto visible_columns = visibleColumns();
    const Rect dirty = event.dirtyRect();
    // Custom painters have always been allowed to draw across cell and row
    // edges. Only the built-in renderer is known to stay within its cell.
    const bool bounded = !item_delegate_ && !cell_painter_;

    // Header
    const Rect header{area.x, area.y, area.width, kHeaderHeight};
    painter.fillRect(header, current_theme.palette.surfaceAlt);
    painter.drawLine({area.x, header.bottom() - 0.5f}, {area.right(), header.bottom() - 0.5f},
                     current_theme.palette.separator);
    if (model_ && columns > 0 && !dirty.intersected(header).isEmpty()) {
        for (std::size_t visual_index = 0; visual_index < visible_columns.size();
             ++visual_index) {
            const auto& slot = visible_columns[visual_index];
            const int column = slot.column;
            const Rect cell{slot.logical.x, area.y, slot.logical.width, kHeaderHeight};
            if (cell.intersected(slot.band).intersected(dirty).isEmpty()) continue;
            if (frozen_columns_ > 0) {
                painter.save();
                painter.clipRect(slot.band);
            }
            std::string title = std::cmp_less(column, mapped_.size()) ? mapped_[column].title : model_->headerText(column);
            if (sorting_enabled_ && sort_column_ == column) {
                title += sort_ascending_ ? "  ↑" : "  ↓";
            }
            painter.drawText(cell.deflated(Insets::all(kCellPadding)), title,
                             current_theme.fonts.bodyStrong, current_theme.palette.textSecondary,
                             TextAlignment{std::cmp_less(column, mapped_.size()) ? mapped_[column].alignment
                                                                                    : TextHAlign::Left,
                                                   TextVAlign::Middle}, false, true);
            if (visual_index + 1 < visible_columns.size()) {
                painter.drawLine({cell.right() - 0.5f, area.y + 6.0f},
                                 {cell.right() - 0.5f, header.bottom() - 6.0f},
                                 current_theme.palette.separator);
            }
            if (frozen_columns_ > 0) painter.restore();
        }
    }

    if (model_ != nullptr) {
        const int row_count = model_->rowCount();
        const int last_row = std::min(row_count, first_visible_row_ + visible_rows + 1);
        for (int row = first_visible_row_; row < last_row; ++row) {
            const Rect row_rect{area.x, row_area_top + (row - first_visible_row_) * row_height_, area.width,
                                row_height_};
            if (bounded && row_rect.intersected(dirty).isEmpty()) continue;
            if (isGroupRow(row)) {
                painter.fillRect(row_rect, current_theme.palette.surfaceAlt);
                painter.drawText(row_rect.deflated(Insets::all(5)), model_->cellText(row, 0),
                                 current_theme.fonts.bodyStrong, current_theme.palette.text,
                                 {TextHAlign::Left, TextVAlign::Middle});
                continue;
            }
            const bool selected = (!multi_select_ && row == current_row_) ||
                                  (selection_ && selection_->isRowSelected(row));
            if (selected) {
                painter.fillRect(row_rect, current_theme.palette.selection);
            } else if (row % 2 != 0) {
                painter.fillRect(row_rect, current_theme.palette.surfaceAlt);
            }
            for (const auto& slot : visible_columns) {
                const int column = slot.column;
                const Rect cell{slot.logical.x, row_rect.y, slot.logical.width, row_height_};
                if (bounded && cell.intersected(slot.band).intersected(dirty).isEmpty()) continue;
                if (frozen_columns_ > 0) {
                    painter.save();
                    painter.clipRect(slot.band);
                }
                const std::string cell_text = model_->cellText(row, column);
                const Rect cell_content = cell.deflated(Insets::all(kCellPadding));
                if (item_delegate_) {
                    ItemDelegatePaintContext context;
                    context.index = ItemIndex{row, column};
                    context.text = cell_text;
                    context.current = row == current_row_;
                    context.selected = selected;
                    item_delegate_->paint(painter, cell_content, context, current_theme);
                } else if (cell_painter_) {
                    cell_painter_(painter, cell_content, row, column, cell_text);
                } else {
                    const Color color = table_style.text.value_or(current_theme.palette.text);
                    painter.drawText(cell_content, cell_text,
                                     table_style.font.value_or(current_theme.fonts.body), color,
                                     TextAlignment{std::cmp_less(column, mapped_.size()) ? mapped_[column].alignment
                                                                                    : TextHAlign::Left,
                                                   TextVAlign::Middle}, false, true);
                }
                if (frozen_columns_ > 0) painter.restore();
            }
        }
    }

    painter.drawRect(area, table_style.border.value_or(current_theme.palette.border), 1.0f);
}

void TableView::mousePressEvent(MouseEvent& event) {
    if (column_reorder_enabled_ && model_ != nullptr &&
        event.position().y < kHeaderHeight) {
        const int visual = visualColumnAtX(event.position().x);
        if (visual >= 0) {
            drag_visual_column_ = visual;
            drag_start_x_ = event.position().x;
            dragging_column_ = false;
            event.accept();
            return;
        }
    }
    if (sorting_enabled_ && model_ != nullptr && event.position().y < kHeaderHeight) {
        const int visual = visualColumnAtX(event.position().x);
        if (visual < 0) {
            Widget::mousePressEvent(event);
            return;
        }
        const int column = modelColumnForVisual(visual);
        if (std::cmp_less(column, mapped_.size()) && !mapped_[column].sortable) return;
        if (column == sort_column_) {
            sort_ascending_ = !sort_ascending_;
        } else {
            sort_column_ = column;
            sort_ascending_ = true;
        }
        model_->sort(sort_column_, sort_ascending_);
        sortChanged.emit(sort_column_, sort_ascending_);
        refresh();
        event.accept();
        return;
    }
    const int row = rowAt(event.position());
    if (row >= 0) {
        setFocus();
        selectRow(row, event.modifiers());
        event.accept();
    }
    Widget::mousePressEvent(event);
}

void TableView::mouseMoveEvent(MouseEvent& event) {
    if (drag_visual_column_ >= 0) {
        if (std::abs(event.position().x - drag_start_x_) > 6.0f) {
            dragging_column_ = true;
        }
        event.accept();
        return;
    }
    Widget::mouseMoveEvent(event);
}

void TableView::mouseReleaseEvent(MouseEvent& event) {
    if (drag_visual_column_ >= 0) {
        if (dragging_column_) {
            const int target = visualColumnAtX(event.position().x);
            if (target >= 0 && target != drag_visual_column_) {
                moveColumn(drag_visual_column_, target);
            }
        }
        const int clicked = drag_visual_column_;
        const bool sort = sorting_enabled_ && !dragging_column_ &&
                          event.position().y < kHeaderHeight && visualColumnAtX(event.position().x) == clicked;
        drag_visual_column_ = -1;
        dragging_column_ = false;
        if (sort) {
            const int column = modelColumnForVisual(clicked);
            if (column >= 0 && (!std::cmp_less(column, mapped_.size()) || mapped_[column].sortable)) {
                sort_ascending_ = column != sort_column_ || !sort_ascending_;
                sort_column_ = column;
                model_->sort(column, sort_ascending_);
                sortChanged.emit(column, sort_ascending_);
                refresh();
            }
        }
        event.accept();
        return;
    }
    Widget::mouseReleaseEvent(event);
}

void TableView::mouseDoubleClickEvent(MouseEvent& event) {
    const int row = rowAt(event.position());
    if (row >= 0 && !isGroupRow(row)) {
        const int visual = visualColumnAtX(event.position().x);
        if (visual >= 0) {
            const int column = modelColumnForVisual(visual);
            // Selection and activation can both replace the model synchronously.
            const auto target = model_;
            const auto revision = model_revision_;
            const auto key = target->rowKey(row);
            const auto stillCurrent = [&] {
                return revision == model_revision_ && model_ == target && current_row_ == row &&
                       row < target->rowCount() && column < target->columnCount() && target->rowKey(row) == key;
            };
            setCurrentRow(row);
            if (stillCurrent()) {
                if (editable_ && std::cmp_less(column, mapped_.size()) && mapped_[column].editable)
                    beginEdit(row, column);
                else {
                    rowActivated.emit(row);
                    if (editable_ && stillCurrent()) beginEdit(row, column);
                }
            }
        }
        event.accept();
    }
    Widget::mouseDoubleClickEvent(event);
}

void TableView::wheelEvent(WheelEvent& event) {
    if (model_ == nullptr) {
        return;
    }
    if (hasModifier(event.modifiers(), Modifier::Shift)) {
        setHorizontalOffset(horizontal_offset_ + event.deltaY() * 32.0f);
        event.accept();
        return;
    }
    const int visible_rows = std::max(1, static_cast<int>((rect().height - kHeaderHeight) / row_height_));
    const int max_first = std::max(0, model_->rowCount() - visible_rows);
    first_visible_row_ = std::clamp(first_visible_row_ - static_cast<int>(event.deltaY()), 0, max_first);
    positionEditor();
    update();
    event.accept();
}

void TableView::keyPressEvent(KeyEvent& event) {
    if (model_ == nullptr) {
        return;
    }
    const int row_count = model_->rowCount();
    if (column_reorder_enabled_ && hasModifier(event.modifiers(), Modifier::Control) &&
        (event.key() == Key::Left || event.key() == Key::Right)) {
        for (int column : columnOrder()) {
            if (mapped_.empty() || !mapped_[column].editable) continue;
            int from = visualColumnForModel(column);
            moveColumn(from, from + (event.key() == Key::Left ? -1 : 1));
            event.accept();
            return;
        }
    }
    if (event.key() == Key::F2 && editable_ && current_row_ >= 0) {
        for (int column : columnOrder()) {
            if (!mapped_.empty() && !mapped_[column].editable) continue;
            event.accept();
            beginEdit(current_row_, column);
            return;
        }
    }
    if (event.key() == Key::Escape && edit_row_ >= 0) {
        cancelEdit();
        setFocus();
        event.accept();
        return;
    }
    if (event.key() == Key::A && multi_select_ && hasModifier(event.modifiers(), Modifier::Control)) {
        std::vector<int> rows;
        for (int i = 0; i < row_count; ++i)
            if (!isGroupRow(i)) rows.push_back(i);
        const int current = rows.empty() ? -1 : rows.front();
        auto selection = selection_;
        selection->replaceSelection(std::move(rows), current);
        event.accept();
        return;
    }
    int next = current_row_;
    switch (event.key()) {
        case Key::Up:
            next = std::max(0, current_row_ < 0 ? 0 : current_row_ - 1);
            break;
        case Key::Down:
            next = std::min(row_count - 1, current_row_ + 1);
            break;
        case Key::Home:
            next = 0;
            break;
        case Key::End:
            next = row_count - 1;
            break;
        case Key::Space:
            if (multi_select_ && current_row_ >= 0 && !isGroupRow(current_row_)) {
                selectRow(current_row_, Modifier::Control);
                event.accept();
                return;
            }
            [[fallthrough]];
        case Key::Enter:
            if (isGroupRow(current_row_)) {
                selectRow(current_row_);
                event.accept();
                return;
            }
            if (current_row_ >= 0 && event.key() == Key::Enter) {
                rowActivated.emit(current_row_);
                event.accept();
                return;
            }
            break;
        default:
            break;
    }
    if (next != current_row_ && next >= 0) {
        if (isGroupRow(next)) setCurrentRow(next);
        else selectRow(next, event.modifiers());
        event.accept();
    }
}

}  // namespace aurora



