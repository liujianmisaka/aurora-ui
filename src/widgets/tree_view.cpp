// Aurora module implementation unit: self-owned tree widget.
module aurora.ui;

import std;

namespace aurora {

namespace {
constexpr float kIndent = 18.0f;
constexpr float kEdgePadding = 8.0f;
}

TreeNode::TreeNode(std::string text, bool expanded) : text_(std::move(text)), expanded_(expanded) {}

TreeNode::~TreeNode() = default;

bool TreeNode::isEnabled() const noexcept {
    return enabled_ && (!parent_ || parent_->isEnabled());
}

TreeCheckState TreeNode::checkState() const {
    if (!isEnabled()) return TreeCheckState::Disabled;
    if (owned_children_.empty())
        return loader_ ? TreeCheckState::Disabled :
               checked_ ? TreeCheckState::Checked : TreeCheckState::Unchecked;
    auto result = TreeCheckState::Disabled;
    for (const auto& child : owned_children_) {
        auto state = child->checkState();
        if (state == TreeCheckState::Disabled) continue;
        if (state == TreeCheckState::Partial || (result != TreeCheckState::Disabled && result != state))
            return TreeCheckState::Partial;
        result = state;
    }
    return result;
}

bool TreeView::setChecked(TreeNode& node, bool checked) {
    auto* top = &node;
    while (top->parent_) top = top->parent_;
    if (!checkable_ || top != root_.get() || !node.isEnabled()) return false;
    bool modified = false;
    auto apply = [&](auto&& self, TreeNode& n) -> void {
        if (!n.enabled_) return;
        if (!n.canExpand() && &n != top && n.checked_ != checked) {
            n.checked_ = checked;
            modified = true;
        }
        for (auto& child : n.owned_children_) self(self, *child);
    };
    apply(apply, node);
    if (modified) {
        update();
        checksChanged.emit();
    }
    return modified;
}

bool TreeView::setNodeEnabled(TreeNode& node, bool enabled) {
    auto* top = &node;
    while (top->parent_) top = top->parent_;
    if (top != root_.get() || node.enabled_ == enabled) return false;
    node.enabled_ = enabled;
    if (edit_node_ && !edit_node_->isEnabled()) cancelEdit();
    update();
    checksChanged.emit();
    return true;
}

std::vector<std::string> TreeView::checkedKeys() const {
    std::vector<std::string> result;
    auto visit = [&](auto&& self, const TreeNode& n) -> void {
        if (!n.enabled_) return;
        if (!n.canExpand() && n.checked_ && !n.key_.empty()) result.push_back(n.key_);
        for (const auto& child : n.owned_children_) self(self, *child);
    };
    visit(visit, *root_);
    return result;
}

void TreeNode::setText(std::string text) {
    text_ = std::move(text);
    changed();
}

void TreeNode::changed() {
    TreeNode* top = this;
    while (top->parent_) top = top->parent_;
    ++top->revision_;
}

void TreeNode::setLoader(ChildLoader loader) {
    if (loading_) return;
    loader_ = std::move(loader);
    load_error_.clear();
    if (loader_) expanded_ = false;
    changed();
}

void TreeNode::setExpanded(bool expanded) {
    if (loading_ || expanded == expanded_) return;
    if (expanded && loader_) {
        loading_ = true;
        try {
            auto items = loader_();
            loading_ = false;
            if (!items) {
                load_error_ = items.error().message;
                return;
            }
            for (auto& text : *items) (void)addChild(std::move(text));
            loader_ = {};
            load_error_.clear();
        } catch (const std::exception& ex) {
            loading_ = false;
            load_error_ = ex.what();
            return;
        }
    }
    expanded_ = expanded;
    changed();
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
    changed();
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
    const auto& rows = visibleRows();
    const auto hidden = [&](TreeNode* node) {
        return node && std::ranges::find(rows, node, &VisibleRow::node) == rows.end();
    };
    if (hidden(edit_node_)) finishEditing(false);
    if (hidden(current_node_)) setCurrentNode(nullptr);
    first_visible_row_ = std::clamp(first_visible_row_, 0, std::max(0, static_cast<int>(rows.size()) - 1));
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
    const auto& rows = visibleRows();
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
    if (!node || !node->isEnabled()) return;
    if (!editable_ || node == nullptr) {
        return;
    }
    const auto& rows = visibleRows();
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
    const float text_x = indent + (checkable_ ? 40.0f : node->canExpand() ? 16.0f : 4.0f);
    const float y = static_cast<float>(index - first_visible_row_) * row_height_;
    editor_ = &emplaceChild<TextBox>(node->text());
    editor_->setGeometry({text_x, y, std::max(80.0f, rect().width - text_x - kEdgePadding),
                          row_height_});
    // A retired editor remains alive until the current dispatch returns.
    editor_->submitted.connect([this, source = editor_] {
        if (editor_ == source) commitEdit();
    });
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

namespace {
bool belongs(TreeNode& node, TreeNode& parent) {
    for (auto* p = &node; p; p = p->parent()) if (p == &parent) return true;
    return false;
}
}

TreeNode* TreeView::findNode(std::string_view key) const {
    if (key.empty()) return nullptr;
    auto visit = [&](auto&& self, TreeNode& n) -> TreeNode* {
        if (n.key_ == key) return &n;
        for (auto& child : n.owned_children_)
            if (auto* found = self(self, *child)) return found;
        return nullptr;
    };
    return visit(visit, *root_);
}

void TreeView::setSelectionModel(std::shared_ptr<ItemSelectionModel> selection, std::string prefix) {
    selection_to_tree_.disconnect();
    tree_to_selection_.disconnect();
    row_selection_ = std::move(selection);
    selection_prefix_ = std::move(prefix);
    if (!row_selection_) return;
    selection_to_tree_ = row_selection_->currentChanged.connect([this](int) { followCurrent(); });
    tree_to_selection_ = currentChanged.connect([this](TreeNode* node) {
        if (following_selection_ || node != current_node_) return;
        auto selection = row_selection_;
        auto model = selection->model();
        if (!model) return;
        int row = -1;
        if (node && node->key().starts_with(selection_prefix_)) {
            auto key = std::string_view(node->key()).substr(selection_prefix_.size());
            if (!key.empty()) {
                row = model->rowForKey(key);
                if (row < 0 || row >= model->rowCount() || model->rowKey(row) != key) row = -1;
            }
        }
        selection->setCurrentRow(row);
    });
    followCurrent();
}

void TreeView::followCurrent() {
    if (!row_selection_ || following_selection_) return;
    struct Guard {
        bool& flag;
        ~Guard() { flag = false; }
    } guard{following_selection_};
    following_selection_ = true;
    auto model = row_selection_->model();
    auto row = row_selection_->currentRow();
    if (model && row >= 0 && row < model->rowCount()) {
        auto key = model->rowKey(row);
        if (key && !key->empty() && selectKey(selection_prefix_ + *key)) return;
    }
    if (current_node_ && current_node_ != root_.get() && current_node_->key().starts_with(selection_prefix_))
        setCurrentNode(nullptr);
}

bool TreeView::selectKey(std::string_view key) {
    auto* node = findNode(key);
    if (!node) return false;
    for (auto* p=node->parent(); p; p=p->parent()) p->setExpanded(true);
    const auto& rows = visibleRows();
    if (std::ranges::find(rows, node, &VisibleRow::node) == rows.end()) return false;
    if (current_node_ == node) { scrollToCurrent(); update(); }
    else setCurrentNode(node);
    return true;
}

TreeNode* TreeView::insertNode(TreeNode& parent, std::string key, std::string text) {
    if (key.empty() || !belongs(parent, *root_) || findNode(key)) return nullptr;
    auto& node = parent.addChild(std::move(text));
    node.key_ = std::move(key);
    update();
    return &node;
}

bool TreeView::removeNode(TreeNode& node) {
    if (!node.parent_ || !belongs(node,*root_)) return false;
    const bool lost = current_node_ && belongs(*current_node_, node);
    if (lost) current_node_ = nullptr;
    if (edit_node_ && belongs(*edit_node_,node)) cancelEdit();
    clearDrag();
    auto& parent = *node.parent_;
    auto pos = std::ranges::find(parent.owned_children_, &node, [](const auto& child){ return child.get(); });
    parent.owned_children_.erase(pos);
    parent.changed();
    refresh();
    if (lost) currentChanged.emit(nullptr);
    return true;
}

Status TreeView::replaceNodes(std::vector<TreeItem> items) {
    std::map<std::string, bool> expanded;
    auto remember = [&](auto&& self, const TreeNode& n) -> void {
        if (!n.key_.empty()) expanded[n.key_] = n.isExpanded();
        for (auto& child : n.owned_children_) self(self, *child);
    };
    remember(remember, *root_);
    std::set<std::string> seen;
    TreeNode candidate;
    auto build = [&](auto&& self, TreeNode& parent, std::vector<TreeItem>& batch, int depth) -> bool {
        if (depth > 128 && !batch.empty()) return false;
        for (auto& item : batch) {
            if (item.key.empty() || !seen.insert(item.key).second) return false;
            auto previous = expanded.find(item.key);
            auto& node = parent.addChild(std::move(item.text),
                previous == expanded.end() ? item.expanded : previous->second);
            node.key_ = std::move(item.key);
            node.enabled_ = item.enabled;
            node.checked_ = item.checked;
            if (!self(self, node, item.children, depth+1)) return false;
        }
        return true;
    };
    if (!build(build,candidate,items,1))
        return std::unexpected(Error::make(ErrorCode::InvalidArgument,"Invalid tree depth or empty/duplicate key"));
    const bool had = current_node_ && current_node_ != root_.get();
    std::string selected = had ? current_node_->key_ : "";
    clearDrag();
    cancelEdit();
    if (had) current_node_ = nullptr;
    root_->owned_children_.swap(candidate.owned_children_);
    for (auto& child : root_->owned_children_) child->parent_ = root_.get();
    root_->changed();
    refresh();
    if (row_selection_ && row_selection_->currentRow() >= 0) followCurrent();
    else if (had && !selectKey(selected)) currentChanged.emit(nullptr);
    return {};
}

void TreeView::clearNodes() { (void)replaceNodes({}); }

bool TreeView::moveNode(TreeNode& node, TreeNode& new_parent) {
    if (!belongs(node, *root_) || !belongs(new_parent, *root_)) return false;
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
    new_parent.setExpanded(true);
    new_parent.changed();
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
    const auto& rows = visibleRows();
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
    const auto& rows = visibleRows();
    const int index = rowAt(event.position());
    if (index >= 0 && index < static_cast<int>(rows.size())) {
        TreeNode* node = rows[static_cast<std::size_t>(index)].node;
        setCurrentNode(node);
        if (node == current_node_ && node->isEnabled()) {
            if (editable_) beginEdit(node);
            else activated.emit(node);
        }
        event.accept();
    }
    Widget::mouseDoubleClickEvent(event);
}

Size TreeView::sizeHint() const {
    return {360.0f, 320.0f};
}

void TreeView::setNodeFilter(NodeFilter filter) {
    filter_ = std::move(filter);
    clearDrag();
    refresh();
}

void TreeView::setNodeSort(NodeOrder order) {
    order_ = std::move(order);
    clearDrag();
    refresh();
}

const std::vector<TreeView::VisibleRow>& TreeView::visibleRows() const {
    if (!rows_cache_.empty() && cached_revision_ == root_->revision_) return rows_cache_;
    std::vector<VisibleRow> rows;
    const auto visit = [&](const auto& self, TreeNode& node, int depth) -> bool {
        const auto start = rows.size();
        rows.push_back({&node, depth});
        bool keep = !filter_ || depth == 0 || filter_(node);
        if (node.isExpanded() || filter_) {
            const auto children = node.children();
            std::vector<TreeNode*> ordered(children.begin(), children.end());
            if (order_) std::stable_sort(ordered.begin(), ordered.end(), [this](auto a, auto b) {
                return order_(*a, *b);
            });
            for (TreeNode* child : ordered) {
                if (self(self, *child, depth + 1)) keep = true;
            }
            // Retain matching ancestors without expanding or loading on search.
            if (!node.isExpanded()) rows.resize(start + 1);
        }
        if (!keep) rows.resize(start);
        return keep;
    };
    visit(visit, *root_, 0);
    rows_cache_ = std::move(rows);
    cached_revision_ = root_->revision_;
    return rows_cache_;
}

std::vector<TreeNode*> TreeView::visibleChildren(TreeNode& parent) const {
    std::vector<TreeNode*> result;
    for (const auto& row : visibleRows())
        if (row.node->parent() == &parent) result.push_back(row.node);
    return result;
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
    const auto& rows = visibleRows();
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
    const auto& rows = visibleRows();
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
        const bool has_children = row.node->canExpand();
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
        const float text_x = area.x + indent + (checkable_ ? 40.0f : has_children ? 16.0f : 4.0f);
        if (checkable_) {
            const Rect mark{area.x + indent + 19, row_rect.center().y - 7, 14, 14};
            auto state = row.node->checkState();
            painter.drawRect(mark, state == TreeCheckState::Disabled ? current_theme.palette.border :
                             current_theme.palette.textSecondary, 1.0f);
            if (state == TreeCheckState::Checked)
                painter.fillRect(mark.deflated(Insets::all(2)), current_theme.palette.accent);
            else if (state == TreeCheckState::Partial)
                painter.fillRect({mark.x+2,mark.y+6,10,3},current_theme.palette.accent);
        }
        const Rect text_rect{text_x, row_rect.y, std::max(0.0f, area.right() - text_x - kEdgePadding),
                             row_height_};
        painter.drawText(text_rect, row.node->text(), resolvedStyle().font.value_or(current_theme.fonts.body),
                         row.node->isEnabled() ? resolvedStyle().text.value_or(current_theme.palette.text)
                                               : current_theme.palette.textDisabled,
                         TextAlignment{TextHAlign::Left, TextVAlign::Middle}, false, true);
        if (row.node == drop_target_) {
            painter.drawRect(row_rect.deflated(Insets::all(1.0f)), current_theme.palette.accent, 1.5f);
        }
    }
    painter.drawRect(area, resolvedStyle().border.value_or(current_theme.palette.border), 1.0f);
}

void TreeView::mousePressEvent(MouseEvent& event) {
    const auto& rows = visibleRows();
    const int index = rowAt(event.position());
    if (index < first_visible_row_ || index >= static_cast<int>(rows.size())) {
        return;
    }
    TreeNode* node = rows[static_cast<std::size_t>(index)].node;
    const float indent = kEdgePadding + rows[static_cast<std::size_t>(index)].depth * kIndent;
    if (checkable_ && event.position().x > indent + 18 && event.position().x <= indent + 38) {
        event.accept();
        setFocus();
        setChecked(*node, node->checkState() != TreeCheckState::Checked);
        return;
    }
    if (event.position().x >= indent - 4.0f && event.position().x <= indent + 18.0f &&
        node->canExpand()) {
        toggleNode(*node);
        event.accept();
        return;
    }
    setFocus();
    setCurrentNode(node);
    if (drag_enabled_ && node == current_node_ && node->isEnabled() && node != root_.get()) {
        drag_node_ = node;
        drag_start_ = event.position();
        dragging_ = false;
        drop_target_ = nullptr;
    }
    event.accept();
}

void TreeView::wheelEvent(WheelEvent& event) {
    const auto& rows = visibleRows();
    const int visible_rows = std::max(1, static_cast<int>(rect().height / row_height_));
    const int max_first = std::max(0, static_cast<int>(rows.size()) - visible_rows);
    first_visible_row_ = std::clamp(first_visible_row_ - static_cast<int>(event.deltaY()), 0, max_first);
    update();
    event.accept();
}

void TreeView::keyPressEvent(KeyEvent& event) {
    const auto& rows = visibleRows();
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
                if (current_node_->canExpand() && !current_node_->isExpanded()) {
                    current_node_->setExpanded(true);
                    refresh();
                } else if (index + 1 < static_cast<int>(rows.size()) &&
                           rows[index + 1].node->parent() == current_node_) {
                    setCurrentNode(rows[index + 1].node);
                }
            }
            event.accept();
            return;
        case Key::Enter:
            if (current_node_ && current_node_->isEnabled()) activated.emit(current_node_);
            event.accept();
            return;
        case Key::Space:
            if (checkable_ && current_node_) {
                event.accept();
                setChecked(*current_node_, current_node_->checkState() != TreeCheckState::Checked);
                return;
            }
            if (current_node_ != nullptr && current_node_->canExpand()) {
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

