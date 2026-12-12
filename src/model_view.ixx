// Aurora UI public module partition: Table/Model and Tree view.
export module aurora.ui:model_view;

import std;
import :events;
import aurora.core;
import :events;
import aurora.core;
import :paint;
import :theme;
import :widget;
import :controls;

export {
// ===== widgets/model_view.hpp =====

namespace aurora {



// Generic item model roles used by the P7 model framework.
enum class ItemRole : std::uint16_t {
    Display = 0,
    Edit = 1,
    ToolTip = 2,
    CheckState = 3,
    User = 1000,
};

struct ItemIndex {
    int row = -1;
    int column = -1;

    [[nodiscard]] bool isValid() const noexcept { return row >= 0 && column >= 0; }
    bool operator==(const ItemIndex&) const = default;
};

class ItemModel {
public:
    ItemModel() = default;
    virtual ~ItemModel() = default;
    ItemModel(const ItemModel&) = delete;
    ItemModel& operator=(const ItemModel&) = delete;

    [[nodiscard]] virtual int rowCount() const = 0;
    [[nodiscard]] virtual int columnCount() const = 0;
    [[nodiscard]] virtual std::optional<std::string> data(const ItemIndex& index,
                                                          ItemRole role) const = 0;
    virtual bool setData(const ItemIndex& index, ItemRole role, std::string value) {
        (void)index;
        (void)role;
        (void)value;
        return false;
    }
    [[nodiscard]] virtual std::optional<std::string> headerData(int column) const {
        (void)column;
        return std::nullopt;
    }
    virtual void sort(int column, bool ascending) {
        (void)column;
        (void)ascending;
    }
    [[nodiscard]] virtual std::optional<std::string> text(const ItemIndex& index) const {
        return data(index, ItemRole::Display);
    }

    void notifyChanged() { changed.emit(); }
    void notifyReset() {
        reset.emit();
        changed.emit();
    }

    Signal<void()> changed;
    Signal<void()> reset;
};

// Sorting/filtering proxy over an ItemModel. Visible rows are stored in a
// source-row map, so views can virtualize without copying the data.
class SortFilterProxyModel final : public ItemModel {
public:
    using RowFilter = std::function<bool(const ItemIndex& source_index)>;

    explicit SortFilterProxyModel(std::shared_ptr<ItemModel> source = nullptr);

    void setSource(std::shared_ptr<ItemModel> source);
    [[nodiscard]] std::shared_ptr<ItemModel> source() const noexcept { return source_; }

    void setFilter(RowFilter filter);
    void clearFilter();
    void setSort(int column, bool ascending);
    void clearSort();
    void refresh();

    [[nodiscard]] ItemIndex mapToSource(const ItemIndex& proxy_index) const;
    [[nodiscard]] ItemIndex mapFromSource(const ItemIndex& source_index) const;
    [[nodiscard]] int sourceRow(int proxy_row) const;

    [[nodiscard]] int rowCount() const override;
    [[nodiscard]] int columnCount() const override;
    [[nodiscard]] std::optional<std::string> data(const ItemIndex& index,
                                                  ItemRole role) const override;
    bool setData(const ItemIndex& index, ItemRole role, std::string value) override;
    [[nodiscard]] std::optional<std::string> headerData(int column) const override;
    void sort(int column, bool ascending) override;

private:
    void rebuild();

    std::shared_ptr<ItemModel> source_;
    RowFilter filter_;
    int sort_column_ = -1;
    bool sort_ascending_ = true;
    std::vector<int> rows_;
    ScopedConnection source_changed_;
    ScopedConnection source_reset_;
};

// Row selection model shared by multiple views.
class ItemSelectionModel final {
public:
    explicit ItemSelectionModel(std::shared_ptr<ItemModel> model = nullptr);

    void setModel(std::shared_ptr<ItemModel> model);
    [[nodiscard]] std::shared_ptr<ItemModel> model() const noexcept { return model_; }

    void setCurrentRow(int row);
    [[nodiscard]] int currentRow() const noexcept { return current_row_; }

    void selectRow(int row, bool select = true);
    void clear();
    [[nodiscard]] bool isRowSelected(int row) const;
    [[nodiscard]] const std::vector<int>& selectedRows() const noexcept { return selected_; }

    Signal<void(int)> currentChanged;
    Signal<void()> selectionChanged;

private:
    std::shared_ptr<ItemModel> model_;
    int current_row_ = -1;
    std::vector<int> selected_;
};

struct ItemDelegatePaintContext {
    ItemIndex index;
    std::string text;
    bool selected = false;
    bool current = false;
};

// Cell renderer hook. The default implementation draws text like TableView.
class ItemDelegate {
public:
    ItemDelegate() = default;
    virtual ~ItemDelegate() = default;
    ItemDelegate(const ItemDelegate&) = delete;
    ItemDelegate& operator=(const ItemDelegate&) = delete;

    virtual void paint(Painter& painter, const Rect& cell, const ItemDelegatePaintContext& context,
                       const Theme& theme) const;
};

// Abstract table model. Implementations notify the view by calling

// TableView::refresh() after data changes.

class TableModel {

public:

    TableModel() = default;

    virtual ~TableModel() = default;

    TableModel(const TableModel&) = delete;

    TableModel& operator=(const TableModel&) = delete;



    [[nodiscard]] virtual int rowCount() const = 0;

    [[nodiscard]] virtual int columnCount() const = 0;

    [[nodiscard]] virtual std::string cellText(int row, int column) const = 0;

    [[nodiscard]] virtual std::string headerText(int column) const { (void)column; return {}; }

    // Optional sorting hook; the default implementation is a no-op.

    virtual void sort(int column, bool ascending) { (void)column; (void)ascending; }

    // Optional editing hook. Return true when the model accepted the new value;
    // TableView then refreshes and emits cellEdited. Default is read-only.
    virtual bool setCellText(int row, int column, std::string text) {
        (void)row;
        (void)column;
        (void)text;
        return false;
    }

    // Emitted when row/cell data changes; TableView refreshes automatically.

    void notifyChanged() { changed.emit(); }
    void notifyReset() { changed.emit(); }

    Signal<void()> changed;

};



// Filtering proxy over a source TableModel. TableView paints only visible rows,
// so this also provides a simple virtualization/filter contract.
class FilteredTableModel final : public TableModel {
public:
    using RowFilter = std::function<bool(int source_row)>;

    explicit FilteredTableModel(std::shared_ptr<TableModel> source,
                                RowFilter filter = {});

    void setSource(std::shared_ptr<TableModel> source);

    void setFilter(RowFilter filter);

    void refresh();

    [[nodiscard]] int sourceRow(int visible_row) const;

    [[nodiscard]] int rowCount() const override;
    [[nodiscard]] int columnCount() const override;
    [[nodiscard]] std::string cellText(int row, int column) const override;
    [[nodiscard]] std::string headerText(int column) const override;
    void sort(int column, bool ascending) override;
    bool setCellText(int row, int column, std::string text) override;

private:
    void rebuild();

    std::shared_ptr<TableModel> source_;
    RowFilter filter_;
    std::vector<int> rows_;
    ScopedConnection source_changed_;
};

// Page window over a source model; useful for large result sets.
class PagedTableModel final : public TableModel {
public:
    explicit PagedTableModel(std::shared_ptr<TableModel> source, int page_size = 100);

    void setSource(std::shared_ptr<TableModel> source);
    void setPageSize(int page_size);
    [[nodiscard]] int pageSize() const noexcept { return page_size_; }

    void setPage(int page);
    [[nodiscard]] int page() const noexcept { return page_; }
    [[nodiscard]] int pageCount() const;
    void refresh();

    [[nodiscard]] int sourceRow(int page_row) const;

    [[nodiscard]] int rowCount() const override;
    [[nodiscard]] int columnCount() const override;
    [[nodiscard]] std::string cellText(int row, int column) const override;
    [[nodiscard]] std::string headerText(int column) const override;
    void sort(int column, bool ascending) override;
    bool setCellText(int row, int column, std::string text) override;

private:
    std::shared_ptr<TableModel> source_;
    int page_size_ = 100;
    int page_ = 0;
    ScopedConnection source_changed_;
};

class TableView : public Widget {

public:

    TableView();

    ~TableView() override;



    void setModel(std::shared_ptr<TableModel> model);

    // P7 generic item model adapter.
    void setModel(std::shared_ptr<ItemModel> model);
    [[nodiscard]] std::shared_ptr<ItemModel> itemModel() const noexcept { return item_model_; }

    [[nodiscard]] std::shared_ptr<TableModel> model() const noexcept { return model_; }

    void refresh();



    [[nodiscard]] int currentRow() const noexcept { return current_row_; }

    void setCurrentRow(int row);

    void setRowHeight(float row_height);

    [[nodiscard]] float rowHeight() const noexcept { return row_height_; }

    // Row bounds in local coordinates (used by UI Automation); empty when the
    // row is not part of the model.
    [[nodiscard]] Rect rowRect(int row) const;

    // Cell bounds in local coordinates (used by UI Automation).
    [[nodiscard]] Rect cellBounds(int row, int column) const;

    // Visible row range for model-level virtualization: [first, first+count).
    [[nodiscard]] std::pair<int, int> visibleRowRange() const;

    // Inline cell editing on double click / beginEdit(). The editor is a child
    // TextBox overlay; commit calls TableModel::setCellText().
    void setEditable(bool editable);

    [[nodiscard]] bool isEditable() const noexcept { return editable_; }

    void beginEdit(int row, int column);

    // Optional validation hook for inline edits; returning false rejects the
    // commit and keeps the original cell value.
    using CellEditValidator = std::function<bool(int row, int column, std::string_view value)>;

    void setCellEditValidator(CellEditValidator validator);

    void clearCellEditValidator();

    // Optional custom editor factory. The factory owns the returned widget and
    // must invoke commit/cancel to finish editing.
    struct CellEditorContext {
        int row = 0;
        int column = 0;
        std::string value;
        std::function<void(std::string)> commit;
        std::function<void()> cancel;
    };
    using CellEditorFactory = std::function<std::unique_ptr<Widget>(const CellEditorContext&)>;

    void setCellEditorFactory(CellEditorFactory factory);

    void clearCellEditorFactory();

    // Optional cell render delegate; receives the cell rect and displayed text.
    using CellPainter = std::function<void(Painter& painter, const Rect& cell, int row,
                                          int column, std::string_view text)>;

    void setCellPainter(CellPainter painter);

    void clearCellPainter();

    // P7 delegate hook; takes precedence over the legacy cell painter.
    void setItemDelegate(std::shared_ptr<ItemDelegate> delegate);
    void clearItemDelegate();
    [[nodiscard]] std::shared_ptr<ItemDelegate> itemDelegate() const noexcept {
        return item_delegate_;
    }

    void commitEdit();

    void cancelEdit();

    // Header click sorting (calls TableModel::sort and emits sortChanged).
    void setSortingEnabled(bool enabled);

    // Header drag-and-drop column reordering. Disabled by default; when
    // enabled, dragging a header cell calls moveColumn() on release.
    void setColumnReorderEnabled(bool enabled);
    [[nodiscard]] bool isColumnReorderEnabled() const noexcept {
        return column_reorder_enabled_;
    }

    // Per-column widths. Unset columns share the remaining width equally.
    void setColumnWidth(int column, float width);

    [[nodiscard]] float columnWidth(int column) const;

    void resetColumnWidths();

    // Visual column reordering. Cell/editor APIs still use model columns.
    void moveColumn(int from_visual, int to_visual);

    void resetColumnOrder();

    [[nodiscard]] std::vector<int> columnOrder() const;

    // Freeze the first N visual columns and scroll the remaining columns
    // horizontally (no scrollbar; wheel + Shift adjusts the offset).
    void setFrozenColumnCount(int count);
    [[nodiscard]] int frozenColumnCount() const noexcept { return frozen_columns_; }

    void setHorizontalOffset(float offset);
    [[nodiscard]] float horizontalOffset() const noexcept { return horizontal_offset_; }

    [[nodiscard]] bool isSortingEnabled() const noexcept { return sorting_enabled_; }

    [[nodiscard]] int sortColumn() const noexcept { return sort_column_; }

    [[nodiscard]] bool sortAscending() const noexcept { return sort_ascending_; }



    [[nodiscard]] Size sizeHint() const override;

    void paintEvent(PaintEvent& event) override;



    Signal<void(int)> currentChanged;

    Signal<void(int)> rowActivated;

    Signal<void(int, int, std::string)> cellEdited;

    Signal<void(int, int)> editRejected;

    Signal<void(int, bool)> sortChanged;



protected:

    void mousePressEvent(MouseEvent& event) override;

    void mouseMoveEvent(MouseEvent& event) override;

    void mouseReleaseEvent(MouseEvent& event) override;

    void mouseDoubleClickEvent(MouseEvent& event) override;

    void wheelEvent(WheelEvent& event) override;

    void keyPressEvent(KeyEvent& event) override;



private:

    [[nodiscard]] int rowAt(Point position) const;

    void clampCurrentRow();

    void scrollToCurrent();

    void finishEditing(bool commit);

    void finishEditingWithValue(int row, int column, std::string value);

    [[nodiscard]] Rect cellRect(int row, int column) const;

    [[nodiscard]] float columnWidthFor(int column) const;

    [[nodiscard]] float columnOffsetForVisual(int visual_column) const;

    [[nodiscard]] float columnXForVisual(int visual_column) const;

    [[nodiscard]] float frozenWidth() const;

    [[nodiscard]] int visualColumnAtX(float x) const;

    [[nodiscard]] float maxHorizontalOffset() const;

    [[nodiscard]] int modelColumnForVisual(int visual_column) const;

    [[nodiscard]] int visualColumnForModel(int model_column) const;

    void ensureColumnOrder() const;



    std::shared_ptr<TableModel> model_;

    CellEditValidator edit_validator_;

    CellEditorFactory editor_factory_;

    Widget* custom_editor_ = nullptr;
    std::shared_ptr<int> editor_session_;

    CellPainter cell_painter_;

    std::shared_ptr<ItemModel> item_model_;

    std::shared_ptr<ItemDelegate> item_delegate_;

    std::vector<float> column_widths_;

    mutable std::vector<int> column_order_;

    int frozen_columns_ = 0;

    float horizontal_offset_ = 0.0f;

    ScopedConnection model_changed_connection_;

    int current_row_ = -1;

    int first_visible_row_ = 0;

    bool editable_ = false;

    TextBox* editor_ = nullptr;

    int edit_row_ = -1;

    int edit_column_ = -1;

    bool sorting_enabled_ = false;

    bool column_reorder_enabled_ = false;

    int drag_visual_column_ = -1;

    float drag_start_x_ = 0.0f;

    bool dragging_column_ = false;

    int sort_column_ = -1;

    bool sort_ascending_ = true;

    float row_height_ = 30.0f;

};



class TreeNode {

public:

    explicit TreeNode(std::string text = {}, bool expanded = false);

    ~TreeNode();

    TreeNode(const TreeNode&) = delete;

    TreeNode& operator=(const TreeNode&) = delete;



    [[nodiscard]] const std::string& text() const noexcept { return text_; }

    void setText(std::string text);

    [[nodiscard]] bool isExpanded() const noexcept { return expanded_; }

    void setExpanded(bool expanded);

    [[nodiscard]] TreeNode* parent() const noexcept { return parent_; }

    [[nodiscard]] std::span<TreeNode* const> children() const noexcept;

    [[nodiscard]] TreeNode& addChild(std::string text, bool expanded = false);



private:

    friend class TreeView;

    std::string text_;

    bool expanded_ = false;

    TreeNode* parent_ = nullptr;

    std::vector<std::unique_ptr<TreeNode>> owned_children_;

    mutable std::vector<TreeNode*> child_view_;

};



class TreeView : public Widget {

public:

    TreeView();

    ~TreeView() override;



    [[nodiscard]] TreeNode& root();

    [[nodiscard]] const TreeNode& root() const;

    void refresh();



    [[nodiscard]] TreeNode* currentNode() const noexcept { return current_node_; }

    void setCurrentNode(TreeNode* node);

    void setRowHeight(float row_height);

    [[nodiscard]] float rowHeight() const noexcept { return row_height_; }

    // Node bounds in local coordinates (used by UI Automation); empty when the
    // node is not visible.
    [[nodiscard]] Rect nodeRect(TreeNode* node) const;

    // Inline rename on double click / beginEdit(). Editor is a TextBox overlay.
    void setEditable(bool editable);

    [[nodiscard]] bool isEditable() const noexcept { return editable_; }

    void beginEdit(TreeNode* node);

    void commitEdit();

    void cancelEdit();

    // Drag a node onto another node to reparent it. Root cannot be moved.
    void setDragEnabled(bool enabled);

    [[nodiscard]] bool isDragEnabled() const noexcept { return drag_enabled_; }



    [[nodiscard]] Size sizeHint() const override;

    void paintEvent(PaintEvent& event) override;



    Signal<void(TreeNode*)> currentChanged;

    Signal<void(TreeNode*, std::string)> nodeRenamed;

    Signal<void(TreeNode*, TreeNode*)> nodeMoved;



protected:

    void mousePressEvent(MouseEvent& event) override;

    void mouseDoubleClickEvent(MouseEvent& event) override;

    void mouseMoveEvent(MouseEvent& event) override;

    void mouseReleaseEvent(MouseEvent& event) override;

    void wheelEvent(WheelEvent& event) override;

    void keyPressEvent(KeyEvent& event) override;



private:

    struct VisibleRow {

        TreeNode* node = nullptr;

        int depth = 0;

    };



    [[nodiscard]] std::vector<VisibleRow> visibleRows() const;

    [[nodiscard]] int rowAt(Point position) const;

    void toggleNode(TreeNode& node);

    void finishEditing(bool commit);

    bool moveNode(TreeNode& node, TreeNode& new_parent);

    void clearDrag();

    void scrollToCurrent();



    std::unique_ptr<TreeNode> root_;

    TreeNode* current_node_ = nullptr;

    int first_visible_row_ = 0;

    float row_height_ = 28.0f;

    bool editable_ = false;

    TextBox* editor_ = nullptr;

    TreeNode* edit_node_ = nullptr;

    bool drag_enabled_ = false;

    TreeNode* drag_node_ = nullptr;

    TreeNode* drop_target_ = nullptr;

    Point drag_start_;

    bool dragging_ = false;

    mutable std::vector<VisibleRow> rows_cache_;

};



}  // namespace aurora



}  // export






