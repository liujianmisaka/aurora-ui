// Aurora module implementation unit: self-owned tree widget.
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
constexpr float kIndent = 18.0f;
constexpr float kEdgePadding = 8.0f;
}

TreeNode::TreeNode(std::string text, bool expanded) : text_(std::move(text)), expanded_(expanded) {}

TreeNode::~TreeNode() = default;

void TreeNode::setText(std::string text) {
    text_ = std::move(text);
}

void TreeNode::setExpanded(bool expanded) {
    expanded_ = expanded;
}

std::span<TreeNode* const> TreeNode::children() const noexcept {
    child_view_.clear();
    child_view_.reserve(owned_children_.size());
    for (const auto& child : owned_children_) {
        child_view_.push_back(child.get());
    }
    return child_view_;
}

TreeNode& TreeNode::addChild(std::string text, bool expanded) {
    auto child = std::make_unique<TreeNode>(std::move(text), expanded);
    child->parent_ = this;
    owned_children_.push_back(std::move(child));
    return *owned_children_.back();
}

TreeView::TreeView() : Widget("TreeView"), root_(std::make_unique<TreeNode>("Root")) {
    setFocusPolicy(FocusPolicy::StrongFocus);
}

TreeView::~TreeView() = default;

TreeNode& TreeView::root() {
    return *root_;
}

const TreeNode& TreeView::root() const {
    return *root_;
}

void TreeView::refresh() {
    rows_cache_.clear();
    update();
}

void TreeView::setCurrentNode(TreeNode* node) {
    if (current_node_ == node) {
        return;
    }
    current_node_ = node;
    scrollToCurrent();
    update();
    currentChanged.emit(current_node_);
}

void TreeView::setRowHeight(float row_height) {
    row_height_ = std::max(16.0f, row_height);
    update();
}

Rect TreeView::nodeRect(TreeNode* node) const {
    if (node == nullptr) {
        return {};
    }
    const std::vector<VisibleRow> rows = visibleRows();
    for (std::size_t index = 0; index < rows.size(); ++index) {
        if (rows[index].node == node) {
            const Rect area = rect();
            return {area.x,
                    area.y + static_cast<float>(static_cast<int>(index) - first_visible_row_) *
                                 row_height_,
                    area.width, row_height_};
        }
    }
    return {};
}

void TreeView::setEditable(bool editable) {
    editable_ = editable;
    if (!editable_) {
        finishEditing(false);
    }
}

void TreeView::beginEdit(TreeNode* node) {
    if (!editable_ || node == nullptr) {
        return;
    }
    const std::vector<VisibleRow> rows = visibleRows();
    int index = -1;
    int depth = 0;
    for (std::size_t i = 0; i < rows.size(); ++i) {
        if (rows[i].node == node) {
            index = static_cast<int>(i);
            depth = rows[i].depth;
            break;
        }
    }
    if (index < 0) {
        return;
    }
    finishEditing(false);
    edit_node_ = node;
    if (index < first_visible_row_) {
        first_visible_row_ = index;
    }
    const int visible_rows = std::max(1, static_cast<int>(rect().height / row_height_));
    if (index >= first_visible_row_ + visible_rows) {
        first_visible_row_ = index - visible_rows + 1;
    }
    const float indent = kEdgePadding + static_cast<float>(depth) * kIndent;
    const float text_x = indent + (node->children().empty() ? 4.0f : 16.0f);
    const float y = static_cast<float>(index - first_visible_row_) * row_height_;
    editor_ = &emplaceChild<TextBox>(node->text());
    editor_->setGeometry({text_x, y, std::max(80.0f, rect().width - text_x - kEdgePadding),
                          row_height_});
    editor_->submitted.connect([this] { commitEdit(); });
    editor_->setFocus();
    update();
}

void TreeView::finishEditing(bool commit) {
    if (editor_ == nullptr) {
        return;
    }
    TextBox* editor = editor_;
    editor_ = nullptr;
    TreeNode* node = edit_node_;
    edit_node_ = nullptr;
    const std::string value = editor->text();
    editor->hide();
    editor->deleteLater();
    if (commit && node != nullptr) {
        node->setText(value);
        refresh();
        nodeRenamed.emit(node, value);
    }
    update();
}

void TreeView::commitEdit() {
    finishEditing(true);
}

void TreeView::cancelEdit() {
    finishEditing(false);
}

void TreeView::setDragEnabled(bool enabled) {
    drag_enabled_ = enabled;
    if (!enabled) {
        clearDrag();
    }
}

void TreeView::clearDrag() {
    drag_node_ = nullptr;
    drop_target_ = nullptr;
    dragging_ = false;
}

bool TreeView::moveNode(TreeNode& node, TreeNode& new_parent) {
    if (&node == root_.get() || node.parent_ == nullptr || &node == &new_parent) {
        return false;
    }
    for (TreeNode* ancestor = &new_parent; ancestor != nullptr; ancestor = ancestor->parent_) {
        if (ancestor == &node) {
            return false;
        }
    }
    if (node.parent_ == &new_parent) {
        return false;
    }
    TreeNode* old_parent = node.parent_;
    auto& siblings = old_parent->owned_children_;
    const auto position = std::find_if(siblings.begin(), siblings.end(),
                                       [&node](const std::unique_ptr<TreeNode>& child) {
                                           return child.get() == &node;
                                       });
    if (position == siblings.end()) {
        return false;
    }
    std::unique_ptr<TreeNode> owned = std::move(*position);
    siblings.erase(position);
    owned->parent_ = &new_parent;
    new_parent.owned_children_.push_back(std::move(owned));
    new_parent.expanded_ = true;
    refresh();
    nodeMoved.emit(&node, &new_parent);
    return true;
}

void TreeView::mouseMoveEvent(MouseEvent& event) {
    if (drag_node_ == nullptr) {
        return;
    }
    const float dx = event.position().x - drag_start_.x;
    const float dy = event.position().y - drag_start_.y;
    if (!dragging_ && dx * dx + dy * dy < 16.0f) {
        return;
    }
    dragging_ = true;
    const std::vector<VisibleRow> rows = visibleRows();
    const int index = rowAt(event.position());
    TreeNode* target = nullptr;
    if (index >= 0 && index < static_cast<int>(rows.size())) {
        target = rows[static_cast<std::size_t>(index)].node;
    }
    if (target == drag_node_ || target == nullptr) {
        target = nullptr;
    } else {
        for (TreeNode* ancestor = target; ancestor != nullptr; ancestor = ancestor->parent_) {
            if (ancestor == drag_node_) {
                target = nullptr;
                break;
            }
        }
    }
    if (drop_target_ != target) {
        drop_target_ = target;
        update();
    }
    event.accept();
}

void TreeView::mouseReleaseEvent(MouseEvent& event) {
    if (drag_node_ != nullptr && dragging_ && drop_target_ != nullptr) {
        TreeNode* node = drag_node_;
        TreeNode* target = drop_target_;
        clearDrag();
        (void)moveNode(*node, *target);
        event.accept();
        return;
    }
    clearDrag();
    update();
    Widget::mouseReleaseEvent(event);
}

void TreeView::mouseDoubleClickEvent(MouseEvent& event) {
    const std::vector<VisibleRow> rows = visibleRows();
    const int index = rowAt(event.position());
    if (index >= 0 && index < static_cast<int>(rows.size())) {
        TreeNode* node = rows[static_cast<std::size_t>(index)].node;
        setCurrentNode(node);
        if (editable_) {
            beginEdit(node);
        }
        event.accept();
    }
    Widget::mouseDoubleClickEvent(event);
}

Size TreeView::sizeHint() const {
    return {360.0f, 320.0f};
}

std::vector<TreeView::VisibleRow> TreeView::visibleRows() const {
    std::vector<VisibleRow> rows;
    const auto visit = [&](const auto& self, TreeNode& node, int depth) -> void {
        rows.push_back(VisibleRow{&node, depth});
        if (node.isExpanded()) {
            for (TreeNode* child : node.children()) {
                self(self, *child, depth + 1);
            }
        }
    };
    visit(visit, *root_, 0);
    return rows;
}

int TreeView::rowAt(Point position) const {
    if (position.y < 0.0f) {
        return -1;
    }
    const int visible_row = first_visible_row_ + static_cast<int>(position.y / row_height_);
    return visible_row;
}

void TreeView::toggleNode(TreeNode& node) {
    node.setExpanded(!node.isExpanded());
    refresh();
}

void TreeView::scrollToCurrent() {
    if (current_node_ == nullptr) {
        return;
    }
    const std::vector<VisibleRow> rows = visibleRows();
    const int visible_rows = std::max(1, static_cast<int>(rect().height / row_height_));
    for (int index = 0; index < static_cast<int>(rows.size()); ++index) {
        if (rows[static_cast<std::size_t>(index)].node == current_node_) {
            if (index < first_visible_row_) {
                first_visible_row_ = index;
            } else if (index >= first_visible_row_ + visible_rows) {
                first_visible_row_ = index - visible_rows + 1;
            }
            break;
        }
    }
}

void TreeView::paintEvent(PaintEvent& event) {
    Painter& painter = event.painter();
    const Theme& current_theme = theme();
    const Rect area = rect();
    if (area.isEmpty()) {
        return;
    }
    const std::vector<VisibleRow> rows = visibleRows();
    const int visible_rows = std::max(1, static_cast<int>(area.height / row_height_));
    first_visible_row_ = std::clamp(first_visible_row_, 0,
                                    std::max(0, static_cast<int>(rows.size()) - 1));
    painter.fillRect(area, resolvedStyle().background.value_or(current_theme.palette.surface));
    for (int index = 0; index < visible_rows; ++index) {
        const int row_index = first_visible_row_ + index;
        if (row_index >= static_cast<int>(rows.size())) {
            break;
        }
        const VisibleRow& row = rows[static_cast<std::size_t>(row_index)];
        const Rect row_rect{area.x, area.y + index * row_height_, area.width, row_height_};
        if (row.node == current_node_) {
            painter.fillRect(row_rect, current_theme.palette.selection);
        } else if (index % 2 != 0) {
            painter.fillRect(row_rect, current_theme.palette.surfaceAlt);
        }
        const float indent = kEdgePadding + row.depth * kIndent;
        const bool has_children = !row.node->children().empty();
        if (has_children) {
            const Rect arrow{area.x + indent, row_rect.y + row_height_ * 0.5f - 4.0f, 8.0f, 8.0f};
            if (row.node->isExpanded()) {
                painter.drawLine({arrow.x + 1.0f, arrow.y + 1.0f},
                                 {arrow.x + arrow.width - 1.0f, arrow.y + 1.0f},
                                 current_theme.palette.textSecondary, 1.5f);
            } else {
                painter.drawLine({arrow.x + 2.0f, arrow.y},
                                 {arrow.x + 2.0f, arrow.y + arrow.height},
                                 current_theme.palette.textSecondary, 1.5f);
                painter.drawLine({arrow.x, arrow.y + arrow.height * 0.5f},
                                 {arrow.x + arrow.width, arrow.y + arrow.height * 0.5f},
                                 current_theme.palette.textSecondary, 1.5f);
            }
        }
        const float text_x = area.x + indent + (has_children ? 16.0f : 4.0f);
        const Rect text_rect{text_x, row_rect.y, std::max(0.0f, area.right() - text_x - kEdgePadding),
                             row_height_};
        painter.drawText(text_rect, row.node->text(), resolvedStyle().font.value_or(current_theme.fonts.body),
                         resolvedStyle().text.value_or(current_theme.palette.text),
                         TextAlignment{TextHAlign::Left, TextVAlign::Middle}, false, true);
        if (row.node == drop_target_) {
            painter.drawRect(row_rect.deflated(Insets::all(1.0f)), current_theme.palette.accent, 1.5f);
        }
    }
    painter.drawRect(area, resolvedStyle().border.value_or(current_theme.palette.border), 1.0f);
}

void TreeView::mousePressEvent(MouseEvent& event) {
    const std::vector<VisibleRow> rows = visibleRows();
    const int index = rowAt(event.position());
    if (index < first_visible_row_ || index >= static_cast<int>(rows.size())) {
        return;
    }
    TreeNode* node = rows[static_cast<std::size_t>(index)].node;
    const float indent = kEdgePadding + rows[static_cast<std::size_t>(index)].depth * kIndent;
    if (event.position().x >= indent - 4.0f && event.position().x <= indent + 18.0f &&
        !node->children().empty()) {
        toggleNode(*node);
        event.accept();
        return;
    }
    setFocus();
    setCurrentNode(node);
    if (drag_enabled_ && node != root_.get()) {
        drag_node_ = node;
        drag_start_ = event.position();
        dragging_ = false;
        drop_target_ = nullptr;
    }
    event.accept();
}

void TreeView::wheelEvent(WheelEvent& event) {
    const std::vector<VisibleRow> rows = visibleRows();
    const int visible_rows = std::max(1, static_cast<int>(rect().height / row_height_));
    const int max_first = std::max(0, static_cast<int>(rows.size()) - visible_rows);
    first_visible_row_ = std::clamp(first_visible_row_ - static_cast<int>(event.deltaY()), 0, max_first);
    update();
    event.accept();
}

void TreeView::keyPressEvent(KeyEvent& event) {
    const std::vector<VisibleRow> rows = visibleRows();
    if (rows.empty()) {
        return;
    }
    int index = first_visible_row_;
    if (current_node_ != nullptr) {
        for (int i = 0; i < static_cast<int>(rows.size()); ++i) {
            if (rows[static_cast<std::size_t>(i)].node == current_node_) {
                index = i;
                break;
            }
        }
    }
    switch (event.key()) {
        case Key::Up:
            index = std::max(0, index - 1);
            break;
        case Key::Down:
            index = std::min(static_cast<int>(rows.size()) - 1, index + 1);
            break;
        case Key::Home:
            index = 0;
            break;
        case Key::End:
            index = static_cast<int>(rows.size()) - 1;
            break;
        case Key::Left:
            if (current_node_ != nullptr) {
                if (current_node_->isExpanded()) {
                    current_node_->setExpanded(false);
                    refresh();
                } else if (current_node_->parent() != nullptr) {
                    setCurrentNode(current_node_->parent());
                }
            }
            event.accept();
            return;
        case Key::Right:
            if (current_node_ != nullptr) {
                if (!current_node_->children().empty() && !current_node_->isExpanded()) {
                    current_node_->setExpanded(true);
                    refresh();
                } else if (!current_node_->children().empty()) {
                    index = std::min(static_cast<int>(rows.size()) - 1, index + 1);
                }
            }
            event.accept();
            return;
        case Key::Space:
            if (current_node_ != nullptr && !current_node_->children().empty()) {
                toggleNode(*current_node_);
                event.accept();
                return;
            }
            break;
        default:
            return;
    }
    if (index >= 0 && index < static_cast<int>(rows.size())) {
        setCurrentNode(rows[static_cast<std::size_t>(index)].node);
        event.accept();
    }
}

}  // namespace aurora

