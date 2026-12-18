// Aurora UI public module partition: Table/Model and Tree view.
export module aurora.ui:model_view;

import std;
import :events;
import :accessibility;
import aurora.core;
import aurora.models;
import :paint;
import :theme;
import :widget;
import :text_controls;

export {
// ===== widgets/model_view.hpp =====

namespace aurora {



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

struct TableColumnSpec {
    std::string key, title;
    float width = 100;
    TextHAlign alignment = TextHAlign::Left;
    bool editable = false, sortable = false;
};

class TableView : public Widget {

public:
    [[nodiscard]] AccessibleInfo accessibility() override {
        AccessibleInfo info;
        info.role = AccessibleRole::Table;
        return info;
    }

    TableView();

    ~TableView() override;



    void setModel(std::shared_ptr<TableModel> model);
    // Keys follow model order, specifications follow visual order.
    Status setMappedModel(std::shared_ptr<TableModel> model, std::span<const std::string> keys);
    // Filters and persisted state use field keys, independent of visual order.
    // Install the projection before sharing its selection with other views.
    Status prepareColumnFilters();
    Status setColumnFilter(std::string_view field, std::string query);
    [[nodiscard]] std::string columnFilter(std::string_view field) const;
    [[nodiscard]] std::string saveColumnState() const;
    Status restoreColumnState(std::string_view state);
    Status setColumnSpecs(std::vector<TableColumnSpec> columns);
    [[nodiscard]] const std::vector<TableColumnSpec>& columnSpecs() const noexcept { return specs_; }

    // P7 generic item model adapter.
    void setModel(std::shared_ptr<ItemModel> model);
    // Share a selection only between views of the same model. Null resets to local selection.
    Status setSelectionModel(std::shared_ptr<ItemSelectionModel> selection);
    [[nodiscard]] std::shared_ptr<ItemSelectionModel> selectionModel() const { return selection_; }
    [[nodiscard]] std::shared_ptr<ItemModel> itemModel() const noexcept { return item_model_; }

    [[nodiscard]] std::shared_ptr<TableModel> model() const noexcept { return model_; }

    void refresh();



    [[nodiscard]] int currentRow() const noexcept { return current_row_; }

    void setCurrentRow(int row);
    void setMultiSelect(bool enabled);
    [[nodiscard]] bool multiSelect() const noexcept { return multi_select_; }
    [[nodiscard]] bool isGroupRow(int row) const;
    void selectRow(int row, Modifier modifiers = Modifier::None);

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
    void resizeEvent(ResizeEvent& event) override;

private:
    friend struct detail::WindowPrivate;
    [[nodiscard]] Rect visibleRowRect(int row) const;
    [[nodiscard]] Rect visibleCellRect(int row, int column) const;
    void positionEditor();
    void columnsChanged();

    [[nodiscard]] int rowAt(Point position) const;

    void clampCurrentRow();

    void scrollToCurrent();

    void finishEditing(bool commit);

    void finishEditingWithValue(int row, int column, std::string value, detail::DatasetRef dataset);

    [[nodiscard]] Rect cellRect(int row, int column) const;

    [[nodiscard]] float columnWidthFor(int column) const;

    [[nodiscard]] float columnOffsetForVisual(int visual_column) const;

    [[nodiscard]] float columnXForVisual(int visual_column) const;

    struct ColumnLayout {
        int visual;
        int column;
        Rect logical;
        Rect band;  // Frozen or scrolling partition, in table-local coordinates.
    };
    [[nodiscard]] std::vector<ColumnLayout> visibleColumns() const;

    [[nodiscard]] int visualColumnAtX(float x) const;

    [[nodiscard]] float maxHorizontalOffset() const;

    [[nodiscard]] int modelColumnForVisual(int visual_column) const;

    [[nodiscard]] int visualColumnForModel(int model_column) const;

    void ensureColumnOrder() const;



    std::shared_ptr<SortFilterProxyModel> filter_proxy_;
    std::map<std::string, std::string, std::less<>> column_filters_;
    std::vector<TableColumnSpec> specs_, mapped_;
    std::shared_ptr<TableModel> model_;

    // A coordinate captured across a user callback is only valid for this revision.
    std::size_t model_revision_ = 0;

    CellEditValidator edit_validator_;

    CellEditorFactory editor_factory_;

    Widget* custom_editor_ = nullptr;
    std::shared_ptr<int> editor_session_;
    detail::DatasetRef edit_dataset_;

    CellPainter cell_painter_;

    void bindModels(std::shared_ptr<TableModel> table, std::shared_ptr<ItemModel> items);
    void applyCurrentRow(int row);
    std::shared_ptr<ItemModel> item_model_;
    bool multi_select_ = false;
    detail::DatasetRef anchor_dataset_;
    int anchor_ = -1;
    std::optional<std::string> anchor_key_;
    std::shared_ptr<ItemSelectionModel> selection_;
    ScopedConnection current_connection_;
    ScopedConnection selection_connection_;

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



struct TreeItem {
    std::string key, text;
    std::vector<TreeItem> children;
    bool expanded = false;
    bool enabled = true, checked = false;
};

enum class TreeCheckState { Unchecked, Partial, Checked, Disabled };

class TreeNode {

public:

    [[nodiscard]] bool isEnabled() const noexcept;
    [[nodiscard]] TreeCheckState checkState() const;
    explicit TreeNode(std::string text = {}, bool expanded = false);

    ~TreeNode();
    [[nodiscard]] const std::string& key() const noexcept { return key_; }

    TreeNode(const TreeNode&) = delete;

    TreeNode& operator=(const TreeNode&) = delete;



    [[nodiscard]] const std::string& text() const noexcept { return text_; }

    void setText(std::string text);

    [[nodiscard]] bool isExpanded() const noexcept { return expanded_; }

    void setExpanded(bool expanded);
    using ChildLoader = std::function<Result<std::vector<std::string>>()>;
    void setLoader(ChildLoader loader);
    [[nodiscard]] bool canExpand() const noexcept { return loader_ || !owned_children_.empty(); }
    [[nodiscard]] const std::string& loadError() const noexcept { return load_error_; }

    [[nodiscard]] TreeNode* parent() const noexcept { return parent_; }

    [[nodiscard]] std::span<TreeNode* const> children() const noexcept;

    [[nodiscard]] TreeNode& addChild(std::string text, bool expanded = false);



private:

    friend class TreeView;
    bool enabled_ = true, checked_ = false;
    std::string key_;
    void changed();
    ChildLoader loader_;
    std::string load_error_;
    bool loading_ = false;
    std::uint64_t revision_ = 0;

    std::string text_;

    bool expanded_ = false;

    TreeNode* parent_ = nullptr;

    std::vector<std::unique_ptr<TreeNode>> owned_children_;

    mutable std::vector<TreeNode*> child_view_;

};



class TreeView : public Widget {

public:
    [[nodiscard]] AccessibleInfo accessibility() override {
        AccessibleInfo info;
        info.role = AccessibleRole::Tree;
        return info;
    }

    TreeView();

    ~TreeView() override;



    [[nodiscard]] TreeNode& root();
    // A successful replacement invalidates old node pointers. Retain keys across updates.
    void setCheckable(bool value) { checkable_ = value; update(); }
    [[nodiscard]] bool isCheckable() const noexcept { return checkable_; }
    bool setChecked(TreeNode& node, bool checked);
    bool setNodeEnabled(TreeNode& node, bool enabled);
    [[nodiscard]] std::vector<std::string> checkedKeys() const;
    Signal<void()> checksChanged;
    // Match keyed nodes to model rows without coupling the model to a widget.
    void setSelectionModel(std::shared_ptr<ItemSelectionModel> selection, std::string keyPrefix = {});
    [[nodiscard]] bool followingSelection() const noexcept { return following_selection_; }
    Status replaceNodes(std::vector<TreeItem> items);
    TreeNode* findNode(std::string_view key) const;
    TreeNode* insertNode(TreeNode& parent, std::string key, std::string text);
    bool removeNode(TreeNode& node);
    bool moveNode(TreeNode& node, TreeNode& new_parent);
    void clearNodes();
    bool selectKey(std::string_view key);
    Signal<void(TreeNode*)> activated;

    [[nodiscard]] const TreeNode& root() const;

    void refresh();



    using NodeFilter = std::function<bool(const TreeNode&)>;
    using NodeOrder = std::function<bool(const TreeNode&, const TreeNode&)>;
    void setNodeFilter(NodeFilter filter);
    void setNodeSort(NodeOrder order);
    [[nodiscard]] std::vector<TreeNode*> visibleChildren(TreeNode& parent) const;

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



    [[nodiscard]] const std::vector<VisibleRow>& visibleRows() const;
    bool checkable_ = false;
    NodeFilter filter_;
    NodeOrder order_;
    mutable std::uint64_t cached_revision_ = 0;

    [[nodiscard]] int rowAt(Point position) const;

    void toggleNode(TreeNode& node);

    void finishEditing(bool commit);



    void clearDrag();

    void scrollToCurrent();



    std::unique_ptr<TreeNode> root_;

    void followCurrent();
    std::shared_ptr<ItemSelectionModel> row_selection_;
    std::string selection_prefix_;
    bool following_selection_ = false;
    ScopedConnection selection_to_tree_, tree_to_selection_;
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






