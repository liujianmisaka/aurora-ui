// Aurora module implementation unit: model/view table widget.
module;

#include <windows.h>
#include <objidl.h>
#include <gdiplus.h>
#include <dwmapi.h>
#include <windowsx.h>
#include <shellapi.h>
#include <uxtheme.h>
#include <imm.h>
#include <objbase.h>

module aurora.ui;

import std;
import :internal;

namespace aurora {

namespace {

class ItemModelTableAdapter final : public TableModel {
public:
    explicit ItemModelTableAdapter(std::shared_ptr<ItemModel> source)
        : source_(std::move(source)) {
        if (source_ != nullptr) {
            changed_connection_ = source_->changed.connect([this] { notifyChanged(); });
            reset_connection_ = source_->reset.connect([this] { notifyReset(); });
        }
    }

    [[nodiscard]] int rowCount() const override {
        return source_ != nullptr ? source_->rowCount() : 0;
    }
    [[nodiscard]] int columnCount() const override {
        return source_ != nullptr ? source_->columnCount() : 0;
    }
    [[nodiscard]] std::string cellText(int row, int column) const override {
        if (source_ == nullptr) {
            return {};
        }
        return source_->data(ItemIndex{row, column}, ItemRole::Display).value_or("");
    }
    [[nodiscard]] std::string headerText(int column) const override {
        if (source_ == nullptr) {
            return {};
        }
        return source_->headerData(column).value_or("");
    }
    void sort(int column, bool ascending) override {
        if (source_ != nullptr) {
            source_->sort(column, ascending);
        }
    }
    bool setCellText(int row, int column, std::string text) override {
        if (source_ == nullptr) {
            return false;
        }
        const ItemIndex index{row, column};
        return source_->setData(index, ItemRole::Edit, text) ||
               source_->setData(index, ItemRole::Display, std::move(text));
    }

private:
    std::shared_ptr<ItemModel> source_;
    ScopedConnection changed_connection_;
    ScopedConnection reset_connection_;
};

constexpr float kHeaderHeight = 32.0f;
constexpr float kCellPadding = 8.0f;
constexpr float kScrollbarWidth = 8.0f;
}

TableView::TableView() : Widget("TableView") {
    setFocusPolicy(FocusPolicy::StrongFocus);
}

TableView::~TableView() = default;

void TableView::setModel(std::shared_ptr<TableModel> model) {
    finishEditing(false);
    model_changed_connection_ = ScopedConnection();
    item_model_.reset();
    model_ = std::move(model);
    if (model_ != nullptr) {
        model_changed_connection_ = model_->changed.connect([this] { refresh(); });
    }
    current_row_ = -1;
    first_visible_row_ = 0;
    update();
}

void TableView::setModel(std::shared_ptr<ItemModel> model) {
    std::shared_ptr<ItemModel> stored = std::move(model);
    setModel(std::shared_ptr<TableModel>(std::make_shared<ItemModelTableAdapter>(stored)));
    // setModel(TableModel) clears the item model; restore the caller's handle.
    item_model_ = std::move(stored);
    refresh();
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
    const Rect area = rect();
    const int columns = model_ != nullptr ? std::max(1, model_->columnCount()) : 1;
    if (column < 0 || column >= columns) {
        return {};
    }
    const float width = columnWidthFor(column);
    const float y = area.y + kHeaderHeight +
                    static_cast<float>(row - first_visible_row_) * row_height_;
    return {columnXForVisual(visualColumnForModel(column)), y, width, row_height_};
}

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

void TableView::beginEdit(int row, int column) {
    if (!editable_ || model_ == nullptr || row < 0 || row >= model_->rowCount()) {
        return;
    }
    if (column < 0 || column >= model_->columnCount()) {
        return;
    }
    finishEditing(false);
    setCurrentRow(row);
    edit_row_ = row;
    edit_column_ = column;
    if (editor_factory_) {
        editor_session_ = std::make_shared<int>(0);
        const std::weak_ptr<int> session = editor_session_;
        CellEditorContext context{
            row, column, model_->cellText(row, column),
            [this, row, column, session](std::string value) {
                if (!session.expired()) {
                    finishEditingWithValue(row, column, std::move(value));
                }
            },
            [this, session] {
                if (!session.expired()) {
                    finishEditing(false);
                }
            }};
        std::unique_ptr<Widget> custom = editor_factory_(context);
        if (session.expired()) {
            return;
        }
        if (!custom) {
            editor_session_.reset();
            edit_row_ = -1;
            edit_column_ = -1;
            return;
        }
        custom_editor_ = &addChild(std::move(custom));
        custom_editor_->setGeometry(cellRect(row, column));
        custom_editor_->setFocus();
        update();
        return;
    }
    editor_ = &emplaceChild<TextBox>(model_->cellText(row, column));
    editor_->setGeometry(cellRect(row, column));
    editor_->submitted.connect([this] { commitEdit(); });
    editor_->setFocus();
    update();
}

void TableView::finishEditingWithValue(int row, int column, std::string value) {
    editor_session_.reset();
    if (custom_editor_ != nullptr) {
        custom_editor_->hide();
        custom_editor_->deleteLater();
        custom_editor_ = nullptr;
    }
    edit_row_ = -1;
    edit_column_ = -1;
    if (model_ != nullptr && row >= 0 && column >= 0) {
        if (edit_validator_ && !edit_validator_(row, column, value)) {
            editRejected.emit(row, column);
            update();
            return;
        }
        if (model_->setCellText(row, column, value)) {
            refresh();
        }
        cellEdited.emit(row, column, value);
    }
    update();
}

void TableView::setCellEditorFactory(CellEditorFactory factory) {
    editor_factory_ = std::move(factory);
    finishEditing(false);
}

void TableView::clearCellEditorFactory() {
    editor_factory_ = {};
    finishEditing(false);
}

void TableView::setCellPainter(CellPainter painter) {
    cell_painter_ = std::move(painter);
    update();
}

void TableView::clearCellPainter() {
    cell_painter_ = {};
    update();
}

void TableView::finishEditing(bool commit) {
    editor_session_.reset();
    if (custom_editor_ != nullptr) {
        custom_editor_->hide();
        custom_editor_->deleteLater();
        custom_editor_ = nullptr;
        edit_row_ = -1;
        edit_column_ = -1;
        update();
        return;
    }
    if (editor_ == nullptr) {
        return;
    }
    TextBox* editor = editor_;
    editor_ = nullptr;
    const std::string value = editor->text();
    const int row = edit_row_;
    const int column = edit_column_;
    edit_row_ = -1;
    edit_column_ = -1;
    editor->hide();
    editor->deleteLater();
    if (commit && model_ != nullptr && row >= 0 && column >= 0) {
        if (edit_validator_ && !edit_validator_(row, column, value)) {
            editRejected.emit(row, column);
            update();
            return;
        }
        if (model_->setCellText(row, column, value)) {
            refresh();
        }
        cellEdited.emit(row, column, value);
    }
    update();
}

void TableView::setCellEditValidator(CellEditValidator validator) {
    edit_validator_ = std::move(validator);
}

void TableView::clearCellEditValidator() {
    edit_validator_ = {};
}

void TableView::commitEdit() {
    finishEditing(true);
}

void TableView::cancelEdit() {
    finishEditing(false);
}

void TableView::refresh() {
    // Row numbers may now refer to different records.
    finishEditing(false);
    clampCurrentRow();
    update();
}

void TableView::setCurrentRow(int row) {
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
    current_row_ = std::clamp(current_row_, -1, std::max(-1, model_->rowCount() - 1));
    first_visible_row_ = std::clamp(first_visible_row_, 0, std::max(0, model_->rowCount() - 1));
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

    struct VisibleColumn {
        int column = 0;
        float x = 0.0f;
        float width = 0.0f;
    };
    std::vector<VisibleColumn> visible_columns;
    visible_columns.reserve(static_cast<std::size_t>(std::max(0, columns)));
    for (int visual = 0; visual < columns; ++visual) {
        const int column = modelColumnForVisual(visual);
        const float column_x = columnXForVisual(visual);
        const float column_width = columnWidthFor(column);
        if (column_x + column_width <= area.x || column_x >= area.right()) {
            continue;
        }
        visible_columns.push_back(VisibleColumn{column, column_x, column_width});
    }

    // Header
    const Rect header{area.x, area.y, area.width, kHeaderHeight};
    painter.fillRect(header, current_theme.palette.surfaceAlt);
    painter.drawLine({area.x, header.bottom() - 0.5f}, {area.right(), header.bottom() - 0.5f},
                     current_theme.palette.separator);
    if (model_ != nullptr && columns > 0) {
        for (std::size_t visual_index = 0; visual_index < visible_columns.size();
             ++visual_index) {
            const VisibleColumn& visible_column = visible_columns[visual_index];
            const int column = visible_column.column;
            const float column_x = visible_column.x;
            const float column_width = visible_column.width;
            const float visible_x = std::max(column_x, area.x);
            const Rect cell{visible_x, area.y,
                            std::min(column_x + column_width, area.right()) - visible_x,
                            kHeaderHeight};
            std::string title = model_->headerText(column);
            if (sorting_enabled_ && sort_column_ == column) {
                title += sort_ascending_ ? "  ↑" : "  ↓";
            }
            painter.drawText(cell.deflated(Insets::all(kCellPadding)), title,
                             current_theme.fonts.bodyStrong, current_theme.palette.textSecondary,
                             TextAlignment{TextHAlign::Left, TextVAlign::Middle}, false, true);
            if (visual_index + 1 < visible_columns.size()) {
                painter.drawLine({cell.right() - 0.5f, area.y + 6.0f},
                                 {cell.right() - 0.5f, header.bottom() - 6.0f},
                                 current_theme.palette.separator);
            }
        }
    }

    if (model_ != nullptr) {
        const int row_count = model_->rowCount();
        const int last_row = std::min(row_count, first_visible_row_ + visible_rows + 1);
        for (int row = first_visible_row_; row < last_row; ++row) {
            const Rect row_rect{area.x, row_area_top + (row - first_visible_row_) * row_height_, area.width,
                                row_height_};
            if (row == current_row_) {
                painter.fillRect(row_rect, current_theme.palette.selection);
            } else if (row % 2 != 0) {
                painter.fillRect(row_rect, current_theme.palette.surfaceAlt);
            }
            for (const VisibleColumn& visible_column : visible_columns) {
                const int column = visible_column.column;
                const float column_x = visible_column.x;
                const float column_width = visible_column.width;
                const float visible_x = std::max(column_x, area.x);
                const Rect cell{visible_x, row_rect.y,
                                std::min(column_x + column_width, area.right()) - visible_x,
                                row_height_};
                const std::string cell_text = model_->cellText(row, column);
                const Rect cell_content = cell.deflated(Insets::all(kCellPadding));
                if (item_delegate_) {
                    ItemDelegatePaintContext context;
                    context.index = ItemIndex{row, column};
                    context.text = cell_text;
                    context.current = row == current_row_;
                    context.selected = row == current_row_;
                    item_delegate_->paint(painter, cell_content, context, current_theme);
                } else if (cell_painter_) {
                    cell_painter_(painter, cell_content, row, column, cell_text);
                } else {
                    const Color color = table_style.text.value_or(current_theme.palette.text);
                    painter.drawText(cell_content, cell_text,
                                     table_style.font.value_or(current_theme.fonts.body), color,
                                     TextAlignment{TextHAlign::Left, TextVAlign::Middle}, false, true);
                }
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
        setCurrentRow(row);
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
        drag_visual_column_ = -1;
        dragging_column_ = false;
        event.accept();
        return;
    }
    Widget::mouseReleaseEvent(event);
}

void TableView::mouseDoubleClickEvent(MouseEvent& event) {
    const int row = rowAt(event.position());
    if (row >= 0) {
        const int visual = visualColumnAtX(event.position().x);
        if (visual >= 0) {
            const int column = modelColumnForVisual(visual);
            setCurrentRow(row);
            rowActivated.emit(row);
            if (editable_ && model_ != nullptr) {
                beginEdit(row, column);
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
    update();
    event.accept();
}

void TableView::keyPressEvent(KeyEvent& event) {
    if (model_ == nullptr) {
        return;
    }
    const int row_count = model_->rowCount();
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
        case Key::Enter:
            if (current_row_ >= 0) {
                rowActivated.emit(current_row_);
                event.accept();
                return;
            }
            break;
        default:
            break;
    }
    if (next != current_row_ && next >= 0) {
        setCurrentRow(next);
        event.accept();
    }
}

}  // namespace aurora



