// Aurora UI public module partition: Table/Model and Tree view.
export module aurora:model_view;

import std;
import :core;
import :events;
import :paint;
import :theme;
import :widget;
import :controls;

export {
// ===== widgets/model_view.hpp =====

namespace aurora {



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

    // Emitted when row/cell data changes; TableView refreshes automatically.

    void notifyChanged() { changed.emit(); }

    Signal<void()> changed;

};



class TableView : public Widget {

public:

    TableView();

    ~TableView() override;



    void setModel(std::shared_ptr<TableModel> model);

    [[nodiscard]] std::shared_ptr<TableModel> model() const noexcept { return model_; }

    void refresh();



    [[nodiscard]] int currentRow() const noexcept { return current_row_; }

    void setCurrentRow(int row);

    void setRowHeight(float row_height);

    [[nodiscard]] float rowHeight() const noexcept { return row_height_; }



    [[nodiscard]] Size sizeHint() const override;

    void paintEvent(PaintEvent& event) override;



    Signal<void(int)> currentChanged;

    Signal<void(int)> rowActivated;



protected:

    void mousePressEvent(MouseEvent& event) override;

    void mouseDoubleClickEvent(MouseEvent& event) override;

    void wheelEvent(WheelEvent& event) override;

    void keyPressEvent(KeyEvent& event) override;



private:

    [[nodiscard]] int rowAt(Point position) const;

    void clampCurrentRow();

    void scrollToCurrent();



    std::shared_ptr<TableModel> model_;

    ScopedConnection model_changed_connection_;

    int current_row_ = -1;

    int first_visible_row_ = 0;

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



    [[nodiscard]] Size sizeHint() const override;

    void paintEvent(PaintEvent& event) override;



    Signal<void(TreeNode*)> currentChanged;



protected:

    void mousePressEvent(MouseEvent& event) override;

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

    void scrollToCurrent();



    std::unique_ptr<TreeNode> root_;

    TreeNode* current_node_ = nullptr;

    int first_visible_row_ = 0;

    float row_height_ = 28.0f;

    mutable std::vector<VisibleRow> rows_cache_;

};



}  // namespace aurora



}  // export


