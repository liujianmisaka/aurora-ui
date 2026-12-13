// Aurora UI visual designer: canvas selection/drag, property panel, add/save.
// The editing model is aurora::UiDesigner; the preview is a lightweight canvas
// so control widgets do not intercept designer mouse input.
#include <cstdio>

import std;
import aurora;
#include "../designer_preview/preview_data.inc"

namespace {

float numberAttribute(const aurora::UiNode& node, std::string_view key, float fallback) {
    try {
        const float value = std::stof(node.attribute(key));
        return std::isfinite(value) ? value : fallback;
    } catch (const std::exception&) {
        return fallback;
    }
}

class PaletteButton final : public aurora::Button {
public:
    PaletteButton(std::string text, std::string type)
        : Button(std::move(text)), type_(std::move(type)) {}

    std::function<void(std::string, aurora::Point)> dropped;

protected:
    void mousePressEvent(aurora::MouseEvent& event) override {
        Button::mousePressEvent(event);
        press_global_ = event.globalPosition();
        dragging_ = false;
    }

    void mouseMoveEvent(aurora::MouseEvent& event) override {
        if (!dragging_) {
            const aurora::Point current = event.globalPosition();
            if (std::abs(current.x - press_global_.x) > 4.0f ||
                std::abs(current.y - press_global_.y) > 4.0f) {
                dragging_ = true;
                setPressed(true);
            }
        }
        if (dragging_) {
            event.accept();
        }
    }

    void mouseReleaseEvent(aurora::MouseEvent& event) override {
        if (dragging_) {
            dragging_ = false;
            setPressed(false);
            if (dropped) {
                dropped(type_, event.globalPosition());
            }
            event.accept();
            return;
        }
        Button::mouseReleaseEvent(event);
    }

private:
    std::string type_;
    aurora::Point press_global_{};
    bool dragging_ = false;
};

class DesignerWindow final : public aurora::Window {
public:
    explicit DesignerWindow(aurora::WindowOptions options) : Window(std::move(options)) {}
    std::function<bool()> confirm_close;

protected:
    void closeEvent(aurora::CloseEvent& event) override {
        if (confirm_close && !confirm_close()) {
            event.ignore();
            return;
        }
        Window::closeEvent(event);
    }
};

class DesignerCanvas final : public aurora::Widget {
public:
    explicit DesignerCanvas(aurora::UiDesigner& designer) : Widget("DesignerCanvas"), designer_(designer) {
        setFocusPolicy(aurora::FocusPolicy::StrongFocus);
        designer_.setGridSize(8.0f);
    }

    [[nodiscard]] const std::vector<int>& selection() const noexcept { return selected_; }
    [[nodiscard]] std::vector<std::vector<int>> selections() const {
        std::vector<std::vector<int>> result;
        if (!selected_.empty()) {
            result.push_back(selected_);
        }
        result.insert(result.end(), extra_selected_.begin(), extra_selected_.end());
        return result;
    }
    [[nodiscard]] bool isRunMode() const noexcept { return run_mode_; }
    bool enterRunMode() {
        if (run_mode_) {
            return true;
        }
        const std::string text = aurora::UiResource::serialize(designer_.resource().root());
        const auto resource = aurora::UiResource::parse(text);
        if (!resource.has_value()) {
            return false;
        }
        auto trace = std::make_shared<aurora::CommandTarget>();
        const auto observe = [&](auto&& self, const aurora::UiNode& node) -> void {
            for (const auto& [key, kind] : designer_.registry().attributes(node.type)) {
                if (kind != aurora::UiAttributeKind::Command || !node.has(key)) continue;
                const auto id = node.attribute(key);
                trace->add(id, [this, id] { commandTriggered.emit(id); return true; });
            }
            for (const auto& child : node.children) self(self, child);
        };
        observe(observe, resource->root());
        auto commands = std::make_shared<aurora::CommandRouter>();
        commands->setApplication(trace);
        auto built = designer_.registry().build(resource->root(), bindings_, commands);
        if (!built.has_value()) {
            return false;
        }
        preview_root_ = &addChild(std::move(*built));
        preview_root_->setGeometry({0.0f, 0.0f, rect().width, rect().height});
        run_mode_ = true;
        clearSelection();
        update();
        return true;
    }
    void leaveRunMode() {
        if (!run_mode_) {
            return;
        }
        if (preview_root_ != nullptr) {
            removeChild(*preview_root_);
            preview_root_ = nullptr;
        }
        run_mode_ = false;
        update();
    }
    void selectPath(std::vector<int> path) {
        if (run_mode_) {
            return;
        }
        selected_ = std::move(path);
        extra_selected_.clear();
        update();
        selectionChanged.emit();
    }
    void beginPlacement(std::string type) {
        placement_type_ = std::move(type);
    }
    void placeAtWindow(aurora::Point window_position, std::string type) {
        const aurora::Point local = mapFromWindow(window_position);
        if (local.x < 0.0f || local.y < 0.0f || local.x > rect().width ||
            local.y > rect().height) {
            return;
        }
        placeNode(local, type);
    }

    void duplicateSelected() {
        if (selected_.empty()) {
            return;
        }
        std::vector<int> path = selected_;
        if (designer_.duplicateNode(std::span<const int>(path)).has_value()) {
            path.back() += 1;
            selected_ = std::move(path);
            update();
            selectionChanged.emit();
            documentChanged.emit();
        }
    }

    void copySelected() {
        const aurora::UiNode* node = nodeAtPath(selected_);
        if (node != nullptr) {
            clipboard_ = *node;
        }
    }

    std::vector<int> insertionParent() const {
        auto path = selected_;
        const auto* node = designer_.nodeAt(path);
        if (!node) return {};
        if (!path.empty() && node->type != "panel" && node->type != "groupbox") path.pop_back();
        return path;
    }

    void pasteClipboard() {
        if (!clipboard_.has_value()) {
            return;
        }
        auto parent = insertionParent();
        const int index = static_cast<int>(designer_.nodeAt(parent)->children.size());
        if (designer_.addChild(parent, *clipboard_).has_value()) {
            parent.push_back(index);
            selected_ = std::move(parent);
            extra_selected_.clear();
            update();
            selectionChanged.emit();
            documentChanged.emit();
        }
    }
    void setBindings(aurora::UiBuilder::Bindings bindings) {
        bindings_ = std::move(bindings);
    }
    void refreshRunMode() {
        if (!run_mode_) {
            return;
        }
        leaveRunMode();
        (void)enterRunMode();
    }
    [[nodiscard]] bool isPlacing() const noexcept { return !placement_type_.empty(); }
    void clearSelection() {
        selected_.clear();
        extra_selected_.clear();
        update();
        selectionChanged.emit();
    }

    aurora::Signal<void(const std::string&)> commandTriggered;
    aurora::Signal<void()> selectionChanged;
    aurora::Signal<void()> documentChanged;

    [[nodiscard]] aurora::Size sizeHint() const override { return {700.0f, 520.0f}; }

    void paintEvent(aurora::PaintEvent& event) override {
        aurora::Painter& painter = event.painter();
        painter.fillRect(rect(), theme().palette.surfaceAlt);
        painter.drawRect(rect(), theme().palette.border);
        if (run_mode_) {
            return;
        }
        const float grid = designer_.gridSize();
        if (grid > 0.0f) {
            aurora::Color grid_color = theme().palette.border;
            grid_color.a = 45;
            for (float x = grid; x < rect().width; x += grid) {
                painter.fillRect({rect().x + x, rect().y, 1.0f, rect().height}, grid_color);
            }
            for (float y = grid; y < rect().height; y += grid) {
                painter.fillRect({rect().x, rect().y + y, rect().width, 1.0f}, grid_color);
            }
        }
        drawNode(painter, designer_.resource().root(), {});
        drawSelectionHandles(painter);
        if (guide_x_.has_value()) {
            painter.fillRect({rect().x + *guide_x_, rect().y, 1.0f, rect().height},
                             theme().palette.accent);
        }
        if (guide_y_.has_value()) {
            painter.fillRect({rect().x, rect().y + *guide_y_, rect().width, 1.0f},
                             theme().palette.accent);
        }
    }

protected:
    void mousePressEvent(aurora::MouseEvent& event) override {
        if (run_mode_) {
            return;
        }
        if (event.button() != aurora::MouseButton::Left) {
            return;
        }
        setFocus();
        const aurora::Point position = event.position();
        if (!placement_type_.empty()) {
            placeNode({position.x - rect().x, position.y - rect().y}, placement_type_);
            event.accept();
            return;
        }
        if (!selected_.empty()) {
            const ResizeHandle handle = handleAt(position);
            if (handle != ResizeHandle::None) {
                const aurora::Rect bounds = selectedBounds();
                active_handle_ = handle;
                mode_ = DragMode::Resize;
                drag_start_ = position;
                resize_start_x_ = bounds.x;
                resize_start_y_ = bounds.y;
                resize_start_width_ = bounds.width;
                resize_start_height_ = bounds.height;
                designer_.beginTransaction();
                gesture_active_ = true;
                update();
                event.accept();
                return;
            }
        }
        std::vector<int> path;
        if (hitTest(designer_.resource().root(), position, {}, path)) {
            const bool control =
                (event.modifiers() & aurora::Modifier::Control) != aurora::Modifier::None;
            if (control) {
                if (selected_.empty()) {
                    selected_ = std::move(path);
                } else if (path == selected_) {
                    if (!extra_selected_.empty()) {
                        selected_ = std::move(extra_selected_.front());
                        extra_selected_.erase(extra_selected_.begin());
                    } else {
                        selected_.clear();
                    }
                } else {
                    const auto existing =
                        std::find(extra_selected_.begin(), extra_selected_.end(), path);
                    if (existing != extra_selected_.end()) {
                        extra_selected_.erase(existing);
                    } else {
                        extra_selected_.push_back(std::move(path));
                    }
                }
                update();
                selectionChanged.emit();
                event.accept();
                return;
            }
            if (!extra_selected_.empty() && isSelected(path)) {
                // Promote the clicked member to primary while preserving the
                // rest of the multi-selection, then drag the group.
                const auto existing =
                    std::find(extra_selected_.begin(), extra_selected_.end(), path);
                if (existing != extra_selected_.end()) {
                    extra_selected_.erase(existing);
                }
                selected_ = std::move(path);
            } else {
                selected_ = std::move(path);
                extra_selected_.clear();
            }
            const aurora::Rect bounds = selectedBounds();
            mode_ = DragMode::Move;
            drag_start_ = position;
            resize_start_x_ = bounds.x;
            resize_start_y_ = bounds.y;
            resize_start_width_ = bounds.width;
            resize_start_height_ = bounds.height;
            designer_.beginTransaction();
            gesture_active_ = true;
            update();
            selectionChanged.emit();
        } else {
            clearSelection();
        }
        event.accept();
    }

    void mouseMoveEvent(aurora::MouseEvent& event) override {
        if (mode_ == DragMode::None || selected_.empty()) {
            return;
        }
        const aurora::Point position = event.position();
        const float dx = position.x - drag_start_.x;
        const float dy = position.y - drag_start_.y;
        if (dx == 0.0f && dy == 0.0f) {
            return;
        }
        if (mode_ == DragMode::Resize) {
            float x = resize_start_x_;
            float y = resize_start_y_;
            float width = resize_start_width_;
            float height = resize_start_height_;
            const bool west = active_handle_ == ResizeHandle::NW ||
                              active_handle_ == ResizeHandle::W ||
                              active_handle_ == ResizeHandle::SW;
            const bool east = active_handle_ == ResizeHandle::NE ||
                              active_handle_ == ResizeHandle::E ||
                              active_handle_ == ResizeHandle::SE;
            const bool north = active_handle_ == ResizeHandle::NW ||
                               active_handle_ == ResizeHandle::N ||
                               active_handle_ == ResizeHandle::NE;
            const bool south = active_handle_ == ResizeHandle::SW ||
                               active_handle_ == ResizeHandle::S ||
                               active_handle_ == ResizeHandle::SE;
            if (west) {
                x += dx;
                width -= dx;
            } else if (east) {
                width += dx;
            }
            if (north) {
                y += dy;
                height -= dy;
            } else if (south) {
                height += dy;
            }
            width = std::max(8.0f, width);
            height = std::max(8.0f, height);
            (void)designer_.setAttribute(std::span<const int>(selected_), "x",
                                         std::format("{:.0f}", x));
            (void)designer_.setAttribute(std::span<const int>(selected_), "y",
                                         std::format("{:.0f}", y));
            if (designer_.resizeNode(std::span<const int>(selected_), width, height)
                    .has_value()) {
                update();
            }
        } else if (mode_ == DragMode::Move) {
            const aurora::Rect selected = selectedBounds();
            const auto snapped = snapMove(selected, dx, dy);
            bool moved = false;
            for (const std::vector<int>& path : selections()) {
                moved = designer_.moveNode(std::span<const int>(path), snapped.first,
                                           snapped.second)
                            .has_value() ||
                        moved;
            }
            if (moved) {
                drag_start_ = position;
                update();
            }
        }
        event.accept();
    }

    void mouseReleaseEvent(aurora::MouseEvent& event) override {
        if (mode_ != DragMode::None) {
            mode_ = DragMode::None;
            guide_x_.reset();
            guide_y_.reset();
            if (gesture_active_) {
                gesture_active_ = false;
                if (designer_.endTransaction()) {
                    documentChanged.emit();
                }
            }
            update();
            event.accept();
        }
    }

    void keyPressEvent(aurora::KeyEvent& event) override {
        if (run_mode_) {
            return;
        }
        const bool control = (event.modifiers() & aurora::Modifier::Control) != aurora::Modifier::None;
        if (control && event.key() == aurora::Key::Z && designer_.undo()) {
            selected_.clear();
            extra_selected_.clear();
            update();
            selectionChanged.emit();
            documentChanged.emit();
            event.accept();
            return;
        }
        if (control && event.key() == aurora::Key::Y && designer_.redo()) {
            selected_.clear();
            extra_selected_.clear();
            update();
            selectionChanged.emit();
            documentChanged.emit();
            event.accept();
            return;
        }
        if (event.key() == aurora::Key::Delete && !selected_.empty()) {
            std::vector<std::vector<int>> paths = selections();
            std::sort(paths.begin(), paths.end(), [](const auto& left, const auto& right) {
                return left > right;
            });
            bool removed = false;
            for (const std::vector<int>& path : paths) {
                removed = designer_.removeNode(std::span<const int>(path)).has_value() || removed;
            }
            if (removed) {
                selected_.clear();
                extra_selected_.clear();
                update();
                selectionChanged.emit();
                documentChanged.emit();
            }
            event.accept();
            return;
        }
        if (control && event.key() == aurora::Key::D) {
            duplicateSelected();
            event.accept();
            return;
        }
        if (control && event.key() == aurora::Key::C) {
            copySelected();
            event.accept();
            return;
        }
        if (control && event.key() == aurora::Key::V) {
            pasteClipboard();
            event.accept();
        }
    }

private:
    void drawNode(aurora::Painter& painter, const aurora::UiNode& node, const std::vector<int>& path) {
        const auto bounds = boundsForPath(path);
        const aurora::Rect area{rect().x + bounds.x, rect().y + bounds.y, bounds.width, bounds.height};
        const bool selected = isSelected(path);
        painter.fillRoundedRect(area, 4.0f, theme().palette.surface);
        painter.drawRoundedRect(area, 4.0f,
                                selected ? theme().palette.accent : theme().palette.border);
        const std::string text = node.children.empty() ? node.attribute("text", node.type) : "";
        painter.drawText(area.deflated(aurora::Insets::all(6.0f)), text, theme().fonts.body,
                         theme().palette.text,
                         aurora::TextAlignment{aurora::TextHAlign::Left,
                                               aurora::TextVAlign::Middle},
                         false, true);
        for (std::size_t index = 0; index < node.children.size(); ++index) {
            std::vector<int> child_path = path;
            child_path.push_back(static_cast<int>(index));
            drawNode(painter, node.children[index], child_path);
        }
    }

    bool hitTest(const aurora::UiNode& node, aurora::Point position,
                 const std::vector<int>& path, std::vector<int>& result) {
        const auto area = boundsForPath(path);
        if (!area.contains({position.x - rect().x, position.y - rect().y})) {
            return false;
        }
        for (std::size_t index = node.children.size(); index > 0; --index) {
            std::vector<int> child_path = path;
            child_path.push_back(static_cast<int>(index - 1));
            if (hitTest(node.children[index - 1], position, child_path, result)) {
                return true;
            }
        }
        result = path;
        return !path.empty();
    }

    aurora::Rect selectedBounds() const {
        if (selected_.empty()) {
            return {};
        }
        aurora::Rect result = boundsForPath(selected_);
        for (const std::vector<int>& path : extra_selected_) {
            const aurora::Rect bounds = boundsForPath(path);
            const float right = std::max(result.x + result.width, bounds.x + bounds.width);
            const float bottom = std::max(result.y + result.height, bounds.y + bounds.height);
            result.x = std::min(result.x, bounds.x);
            result.y = std::min(result.y, bounds.y);
            result.width = right - result.x;
            result.height = bottom - result.y;
        }
        return result;
    }

    [[nodiscard]] bool isSelected(const std::vector<int>& path) const {
        if (path == selected_) {
            return true;
        }
        return std::find(extra_selected_.begin(), extra_selected_.end(), path) !=
               extra_selected_.end();
    }

    aurora::Rect boundsForPath(const std::vector<int>& path) const {
        const aurora::UiNode* node = &designer_.resource().root();
        aurora::Rect box{0,0,numberAttribute(*node,"width",120),numberAttribute(*node,"height",28)};
        for (int index : path) {
            if (index < 0 || index >= static_cast<int>(node->children.size())) return {};
            const auto& child = node->children[static_cast<std::size_t>(index)];
            auto layout = node->attribute("layout");
            if (layout == "vertical" || layout == "horizontal") {
                // Use the same outline order for drawing, selection, and hit testing.
                const bool vertical = layout == "vertical";
                const float gap = numberAttribute(*node,"spacing",8);
                const auto extent = [&](const aurora::UiNode& item) {
                    return vertical ? numberAttribute(item,"height",28) : numberAttribute(item,"width",120);
                };
                float total = 0;
                float preceding = 0;
                for (const auto& item : node->children) {
                    if (&item == &child) preceding = total;
                    total += extent(item);
                }
                float size = (vertical ? box.height : box.width) - gap * static_cast<float>(node->children.size() - 1);
                float factor = total > 0 ? std::clamp(size / total,0.0f,1.0f) : 1.0f;
                (vertical ? box.y : box.x) += preceding * factor + static_cast<float>(index) * gap;
                (vertical ? box.height : box.width) = extent(child) * factor;
            } else {
                box.x += numberAttribute(child,"x",0);
                box.y += numberAttribute(child,"y",0);
                box.width = numberAttribute(child,"width",120);
                box.height = numberAttribute(child,"height",28);
            }
            node = &child;
        }
        return box;
    }

    std::pair<float, float> snapMove(const aurora::Rect& selected, float dx, float dy) {
        guide_x_.reset();
        guide_y_.reset();
        constexpr float threshold = 4.0f;
        const float own_x[3] = {selected.x + dx, selected.x + dx + selected.width / 2.0f,
                                selected.x + dx + selected.width};
        const float own_y[3] = {selected.y + dy, selected.y + dy + selected.height / 2.0f,
                                selected.y + dy + selected.height};
        std::vector<float> targets_x{rect().width / 2.0f};
        std::vector<float> targets_y{rect().height / 2.0f};
        const auto& root = designer_.resource().root();
        for (std::size_t index = 0; index < root.children.size(); ++index) {
            if (selected_.size() == 1 && selected_[0] == static_cast<int>(index)) {
                continue;
            }
            bool extra = false;
            for (const std::vector<int>& path : extra_selected_) {
                if (path.size() == 1 && path[0] == static_cast<int>(index)) {
                    extra = true;
                    break;
                }
            }
            if (extra) {
                continue;
            }
            const aurora::Rect child =
                boundsForPath({static_cast<int>(index)});
            targets_x.push_back(child.x);
            targets_x.push_back(child.x + child.width / 2.0f);
            targets_x.push_back(child.x + child.width);
            targets_y.push_back(child.y);
            targets_y.push_back(child.y + child.height / 2.0f);
            targets_y.push_back(child.y + child.height);
        }
        float best_dx = 0.0f;
        float best_diff_x = threshold;
        for (const float target : targets_x) {
            for (const float own : own_x) {
                const float diff = target - own;
                if (std::abs(diff) < best_diff_x) {
                    best_diff_x = std::abs(diff);
                    best_dx = diff;
                    guide_x_ = target;
                }
            }
        }
        float best_dy = 0.0f;
        float best_diff_y = threshold;
        for (const float target : targets_y) {
            for (const float own : own_y) {
                const float diff = target - own;
                if (std::abs(diff) < best_diff_y) {
                    best_diff_y = std::abs(diff);
                    best_dy = diff;
                    guide_y_ = target;
                }
            }
        }
        return {dx + best_dx, dy + best_dy};
    }

    void placeNode(aurora::Point local, const std::string& type) {
        aurora::UiNode node;
        node.type = type;
        if (designer_.registry().attributes(type).contains("text"))
            node.attributes["text"] = defaultTextFor(type);
        auto parent = insertionParent();
        const auto origin = boundsForPath(parent);
        local.x -= origin.x;
        local.y -= origin.y;
        node.attributes["x"] = std::format("{:.0f}", local.x);
        node.attributes["y"] = std::format("{:.0f}", local.y);
        node.attributes["width"] = type == "panel" ? "180" : "140";
        node.attributes["height"] = type == "panel" ? "100" : "32";
        const int child_index = static_cast<int>(designer_.nodeAt(parent)->children.size());
        if (designer_.addChild(parent, std::move(node)).has_value()) {
            parent.push_back(child_index);
            selected_ = std::move(parent);
            extra_selected_.clear();
            placement_type_.clear();
            update();
            selectionChanged.emit();
            documentChanged.emit();
        }
    }

    enum class DragMode { None, Move, Resize };

    enum class ResizeHandle { None, NW, N, NE, W, E, SW, S, SE };

    struct HandlePoint {
        ResizeHandle handle = ResizeHandle::None;
        aurora::Point point{};
    };

    std::array<HandlePoint, 8> handlePoints(const aurora::Rect& bounds) const {
        const float left = bounds.x;
        const float center_x = bounds.x + bounds.width / 2.0f;
        const float right = bounds.x + bounds.width;
        const float top = bounds.y;
        const float center_y = bounds.y + bounds.height / 2.0f;
        const float bottom = bounds.y + bounds.height;
        return {{
            {ResizeHandle::NW, {left, top}},
            {ResizeHandle::N, {center_x, top}},
            {ResizeHandle::NE, {right, top}},
            {ResizeHandle::W, {left, center_y}},
            {ResizeHandle::E, {right, center_y}},
            {ResizeHandle::SW, {left, bottom}},
            {ResizeHandle::S, {center_x, bottom}},
            {ResizeHandle::SE, {right, bottom}},
        }};
    }

    const aurora::UiNode* nodeAtPath(const std::vector<int>& path) const {
        const aurora::UiNode* node = &designer_.resource().root();
        for (const int index : path) {
            if (index < 0 || index >= static_cast<int>(node->children.size())) {
                return nullptr;
            }
            node = &node->children[static_cast<std::size_t>(index)];
        }
        return node;
    }

    ResizeHandle handleAt(aurora::Point position) const {
        if (selected_.empty() || !extra_selected_.empty()) {
            return ResizeHandle::None;
        }
        const aurora::Point local{position.x - rect().x, position.y - rect().y};
        for (const HandlePoint& handle : handlePoints(selectedBounds())) {
            if (std::abs(local.x - handle.point.x) <= 6.0f &&
                std::abs(local.y - handle.point.y) <= 6.0f) {
                return handle.handle;
            }
        }
        return ResizeHandle::None;
    }

    void drawSelectionHandles(aurora::Painter& painter) {
        if (selected_.empty() || !extra_selected_.empty()) {
            return;
        }
        const float size = 7.0f;
        const aurora::Color color = theme().palette.accent;
        for (const HandlePoint& handle : handlePoints(selectedBounds())) {
            painter.fillRect({rect().x + handle.point.x - size / 2.0f,
                              rect().y + handle.point.y - size / 2.0f, size, size},
                             color);
        }
    }

    static std::string defaultTextFor(const std::string& type) {
        if (type == "button") {
            return "Button";
        }
        if (type == "textbox") {
            return "Text";
        }
        if (type == "checkbox") {
            return "Check";
        }
        if (type == "panel") {
            return "Panel";
        }
        return "Label";
    }

    aurora::UiDesigner& designer_;
    std::vector<int> selected_;
    std::vector<std::vector<int>> extra_selected_;
    DragMode mode_ = DragMode::None;
    bool gesture_active_ = false;
    bool run_mode_ = false;
    aurora::Widget* preview_root_ = nullptr;
    aurora::Point drag_start_{};
    float resize_start_x_ = 0.0f;
    float resize_start_y_ = 0.0f;
    float resize_start_width_ = 0.0f;
    float resize_start_height_ = 0.0f;
    ResizeHandle active_handle_ = ResizeHandle::None;
    std::optional<aurora::UiNode> clipboard_;
    std::optional<float> guide_x_;
    std::optional<float> guide_y_;
    std::string placement_type_;
    aurora::UiBuilder::Bindings bindings_;
};

aurora::UiResource loadOrCreate(const std::filesystem::path& path) {
    if (std::filesystem::exists(path)) {
        const auto loaded = aurora::UiResource::load(path);
        if (loaded.has_value()) {
            return *loaded;
        }
        throw std::runtime_error("cannot parse UI resource: " + path.string() + ": " +
                                 loaded.error().message);
    }
    const auto fallback = aurora::UiResource::parse(
        "panel name=root title=\"Designer\" width=640 height=420\n"
        "  label text=\"Label\" x=24 y=24 width=120 height=24\n"
        "  button text=\"Button\" x=24 y=64 width=120 height=32\n");
    return fallback.has_value() ? *fallback : aurora::UiResource{};
}

int runSelfTest() {
    const auto parsed = aurora::UiResource::parse(
        "panel name=root width=400 height=200\n  label text=\"A\" x=10 y=10 width=80 height=24\n");
    if (!parsed.has_value()) {
        return 1;
    }
    aurora::UiDesigner designer(*parsed);
    const int path[] = {0};
    if (!designer.moveNode(path, 5.0f, 7.0f).has_value() ||
        designer.nodeAt(path)->attribute("x") != "15") {
        return 1;
    }
    designer.setGridSize(8.0f);
    if (!designer.moveNode(path, 3.0f, 4.0f).has_value() ||
        designer.nodeAt(path)->attribute("x") != "16" ||
        designer.nodeAt(path)->attribute("y") != "24") {
        return 1;
    }
    if (!designer.resizeNode(path, 200.0f, 40.0f).has_value() ||
        designer.nodeAt(path)->attribute("width") != "200") {
        return 1;
    }
    if (!designer.duplicateNode(path).has_value() ||
        designer.resource().root().children.size() != 2) {
        return 1;
    }
    if (!designer.undo() || designer.resource().root().children.size() != 1 ||
        !designer.redo() || designer.resource().root().children.size() != 2) {
        return 1;
    }
    if (!designer.setAttribute(path, "text", "B").has_value() ||
        designer.nodeAt(path)->attribute("text") != "B") {
        return 1;
    }
    if (!designer.removeAttribute(path, "text").has_value() ||
        !designer.nodeAt(path)->attribute("text").empty()) {
        return 1;
    }
    const auto binding_resource =
        aurora::UiResource::parse("panel width=200 height=80\n  label text=@{title}\n");
    if (!binding_resource.has_value()) {
        return 1;
    }
    auto bound = aurora::UiBuilder::build(binding_resource->root(), {{"title", "Bound"}});
    if (!bound.has_value()) {
        return 1;
    }
    auto* bound_label = dynamic_cast<aurora::Label*>((*bound)->children()[0]);
    if (bound_label == nullptr || bound_label->text() != "Bound") {
        return 1;
    }
    return 0;
}

int run(int argc, char** argv) {
    auto registry = std::make_shared<aurora::UiRegistry>(aurora::desktopRegistry());
    bool check = false;
    std::filesystem::path roundtrip, exercise;
    std::filesystem::path form_path = "designer-form.aurora.ui";
    for (int index = 1; index < argc; ++index) {
        const std::string_view argument = argv[index];
        if (argument == "--form" && index + 1 < argc) {
            form_path = argv[++index];
        } else if (argument == "--schema-dir" && index + 1 < argc) {
            if (auto ok = registry->discoverSchemas(argv[++index]); !ok) throw std::runtime_error(ok.error().message);
        } else if (argument == "--check") {
            check = true;
        } else if (argument == "--exercise-settings" && index + 1 < argc) {
            exercise = argv[++index];
        } else if (argument == "--smoke-design" && index + 1 < argc) {
            roundtrip = argv[++index];
        } else if (argument == "--self-test") {
            return runSelfTest();
        }
    }

    if (check && !std::filesystem::is_regular_file(form_path)) return 1;
    aurora::UiResource resource = loadOrCreate(form_path);
    if (check) {
        std::ifstream input(form_path, std::ios::binary);
        std::string source{std::istreambuf_iterator<char>(input), {}};
        for (const auto& diag : registry->diagnostics(source)) {
            std::fprintf(stderr, "%s:%d: %s\n", form_path.string().c_str(), diag.line, diag.message.c_str());
            if (diag.severity == "error") return 1;
        }
        auto checked = registry->build(resource.root(), previewData(form_path));
        if (!checked) std::fprintf(stderr,"%s: %s\n",form_path.string().c_str(),checked.error().message.c_str());
        return checked ? 0 : 1;
    }
    std::vector<aurora::UiDesigner> documents;
    std::vector<std::filesystem::path> document_paths;
    std::vector<std::string> document_titles;
    documents.emplace_back(std::move(resource), registry);
    document_paths.push_back(form_path);
    document_titles.push_back(form_path.filename().string());
    aurora::UiDesigner designer = std::move(documents.front());
    int current_document = 0;
    std::vector<std::string> saved_snapshots;
    saved_snapshots.push_back(aurora::UiResource::serialize(designer.resource().root()));

    aurora::Application application("Aurora UI Designer");
    aurora::WindowOptions options{
        .title = "Aurora UI Designer",
        .size = {1040.0f, 760.0f},
        .minimumSize = {760.0f, 520.0f},
        .resizable = true,
        .centered = true,
    };
    DesignerWindow window(options);
    aurora::Widget& root = window.content();

    auto& canvas = root.emplaceChild<DesignerCanvas>(designer);
    canvas.setGeometry({20.0f, 100.0f, 740.0f, 540.0f});

    const auto current_text = [&] { return aurora::UiResource::serialize(designer.resource().root()); };
    const auto current_dirty = [&] {
        return saved_snapshots[static_cast<std::size_t>(current_document)] != current_text();
    };
    const auto any_dirty = [&] {
        if (current_dirty()) {
            return true;
        }
        for (int index = 0; index < static_cast<int>(documents.size()); ++index) {
            if (index == current_document) {
                continue;
            }
            if (aurora::UiResource::serialize(documents[static_cast<std::size_t>(index)].resource().root()) !=
                saved_snapshots[static_cast<std::size_t>(index)]) {
                return true;
            }
        }
        return false;
    };
    const auto update_title = [&] {
        window.setTitle(document_titles[static_cast<std::size_t>(current_document)] +
                        (current_dirty() ? " *" : "") + " - Aurora UI Designer");
    };
    update_title();

    auto& add_label = root.emplaceChild<PaletteButton>("Add Label", "label");
    add_label.setGeometry({20.0f, 16.0f, 110.0f, 32.0f});
    auto& add_button = root.emplaceChild<PaletteButton>("Add Button", "button");
    add_button.setGeometry({140.0f, 16.0f, 110.0f, 32.0f});
    auto& add_text = root.emplaceChild<PaletteButton>("Add Text", "textbox");
    add_text.setGeometry({20.0f, 56.0f, 110.0f, 32.0f});
    auto& add_check = root.emplaceChild<PaletteButton>("Add Check", "checkbox");
    add_check.setGeometry({140.0f, 56.0f, 110.0f, 32.0f});
    auto& add_panel = root.emplaceChild<PaletteButton>("Add Panel", "panel");
    add_panel.setGeometry({260.0f, 56.0f, 110.0f, 32.0f});
    auto& preview = root.emplaceChild<aurora::Button>("Preview");
    preview.setGeometry({380.0f, 56.0f, 110.0f, 32.0f});
    auto& duplicate = root.emplaceChild<aurora::Button>("Duplicate");
    duplicate.setGeometry({500.0f, 56.0f, 100.0f, 32.0f});
    auto& documents_combo = root.emplaceChild<aurora::ComboBox>();
    documents_combo.setGeometry({610.0f, 56.0f, 130.0f, 28.0f});
    documents_combo.addItem(document_titles.front());
    auto& align_left = root.emplaceChild<aurora::Button>("Align Left");
    align_left.setGeometry({20.0f, 660.0f, 90.0f, 28.0f});
    auto& align_top = root.emplaceChild<aurora::Button>("Align Top");
    align_top.setGeometry({115.0f, 660.0f, 90.0f, 28.0f});
    auto& align_center = root.emplaceChild<aurora::Button>("Align Center");
    align_center.setGeometry({210.0f, 660.0f, 100.0f, 28.0f});
    auto& move_up = root.emplaceChild<aurora::Button>("Move Up");
    move_up.setGeometry({320.0f, 660.0f, 90.0f, 28.0f});
    auto& move_down = root.emplaceChild<aurora::Button>("Move Down");
    move_down.setGeometry({415.0f, 660.0f, 100.0f, 28.0f});
    auto& save = root.emplaceChild<aurora::Button>("Save");
    save.setGeometry({260.0f, 16.0f, 90.0f, 32.0f});
    auto& undo = root.emplaceChild<aurora::Button>("Undo");
    undo.setGeometry({360.0f, 16.0f, 80.0f, 32.0f});
    auto& redo = root.emplaceChild<aurora::Button>("Redo");
    redo.setGeometry({450.0f, 16.0f, 80.0f, 32.0f});
    auto& remove = root.emplaceChild<aurora::Button>("Delete");
    remove.setGeometry({540.0f, 16.0f, 90.0f, 32.0f});
    auto& run_toggle = root.emplaceChild<aurora::Button>("Run View");
    run_toggle.setGeometry({640.0f, 16.0f, 100.0f, 32.0f});

    auto& move_into = root.emplaceChild<aurora::Button>("Move into...");
    move_into.setGeometry({780,16,140,32});
    std::optional<std::vector<int>> moving;
    std::string moving_snapshot;
    auto& outline = root.emplaceChild<aurora::ListBox>();
    outline.setGeometry({780.0f, 60.0f, 240.0f, 170.0f});
    auto& property_scroll = root.emplaceChild<aurora::ScrollView>();
    property_scroll.setGeometry({780.0f, 240.0f, 240.0f, 120.0f});
    auto grid = std::make_unique<aurora::PropertyGrid>();
    auto& properties = *grid;
    property_scroll.setContent(std::move(grid));

    auto& text_label = root.emplaceChild<aurora::Label>("Text");
    text_label.setGeometry({780.0f, 370.0f, 60.0f, 28.0f});
    auto& text_edit = root.emplaceChild<aurora::TextBox>();
    text_edit.setGeometry({840.0f, 370.0f, 180.0f, 28.0f});

    auto& x_label = root.emplaceChild<aurora::Label>("X");
    x_label.setGeometry({780.0f, 410.0f, 60.0f, 28.0f});
    auto& x_edit = root.emplaceChild<aurora::TextBox>();
    x_edit.setGeometry({840.0f, 410.0f, 80.0f, 28.0f});

    auto& y_label = root.emplaceChild<aurora::Label>("Y");
    y_label.setGeometry({780.0f, 450.0f, 60.0f, 28.0f});
    auto& y_edit = root.emplaceChild<aurora::TextBox>();
    y_edit.setGeometry({840.0f, 450.0f, 80.0f, 28.0f});

    auto& width_label = root.emplaceChild<aurora::Label>("W");
    width_label.setGeometry({780.0f, 490.0f, 60.0f, 28.0f});
    auto& width_edit = root.emplaceChild<aurora::TextBox>();
    width_edit.setGeometry({840.0f, 490.0f, 80.0f, 28.0f});

    auto& height_label = root.emplaceChild<aurora::Label>("H");
    height_label.setGeometry({780.0f, 530.0f, 60.0f, 28.0f});
    auto& height_edit = root.emplaceChild<aurora::TextBox>();
    height_edit.setGeometry({840.0f, 530.0f, 80.0f, 28.0f});

    auto& key_edit = root.emplaceChild<aurora::TextBox>();
    key_edit.setPlaceholder("attribute");
    key_edit.setGeometry({780.0f, 570.0f, 100.0f, 28.0f});
    auto& value_edit = root.emplaceChild<aurora::TextBox>();
    value_edit.setPlaceholder("value");
    value_edit.setGeometry({890.0f, 570.0f, 130.0f, 28.0f});
    auto& set_attribute = root.emplaceChild<aurora::Button>("Set Attribute");
    set_attribute.setGeometry({780.0f, 610.0f, 110.0f, 28.0f});
    auto& remove_attribute = root.emplaceChild<aurora::Button>("Remove Attribute");
    remove_attribute.setGeometry({900.0f, 610.0f, 120.0f, 28.0f});

    auto& status = root.emplaceChild<aurora::Label>("Ready");
    status.setGeometry({780.0f, 650.0f, 240.0f, 28.0f});
    auto& bindings_label = root.emplaceChild<aurora::Label>("Bindings");
    bindings_label.setGeometry({780.0f, 690.0f, 60.0f, 28.0f});
    auto& bindings_edit = root.emplaceChild<aurora::TextBox>();
    bindings_edit.setPlaceholder("name=Alice;role=Admin");
    bindings_edit.setGeometry({840.0f, 690.0f, 180.0f, 28.0f});
    auto& variant_label = root.emplaceChild<aurora::Label>("Variant");
    variant_label.setGeometry({588.0f, 660.0f, 60.0f, 28.0f});
    auto& variant_combo = root.emplaceChild<aurora::ComboBox>();
    variant_combo.addItem("default");
    variant_combo.addItem("primary");
    variant_combo.addItem("ghost");
    variant_combo.addItem("danger");
    variant_combo.setPlaceholder("variant");
    variant_combo.setGeometry({650.0f, 660.0f, 108.0f, 28.0f});

    auto& catalog = root.emplaceChild<aurora::ComboBox>();
    catalog.setGeometry({260, 700, 176, 28});
    for (const auto& type : registry->nodeTypes()) catalog.addItem(type);
    catalog.setCurrentIndex(0);
    auto& place = root.emplaceChild<aurora::Button>("Place");
    place.setGeometry({440, 700, 65, 28});
    auto& layouts = root.emplaceChild<aurora::ComboBox>();
    layouts.setGeometry({515, 700, 130, 28});
    for (const auto* name : {"absolute", "horizontal", "vertical", "flow", "grid"}) layouts.addItem(name);
    layouts.setCurrentIndex(2);
    auto& apply_layout = root.emplaceChild<aurora::Button>("Set layout");
    apply_layout.setGeometry({650, 700, 108, 28});
    canvas.commandTriggered.connect([&](const std::string& id) { status.setText("Event " + id); });

    bool syncing = false;
    bool syncing_outline = false;
    std::vector<std::vector<int>> outline_paths;
    const auto rebuild_outline = [&] {
        outline_paths.clear();
        outline.clearItems();
        std::function<void(const aurora::UiNode&, std::vector<int>, int)> walk;
        walk = [&](const aurora::UiNode& node, std::vector<int> path, int depth) {
            std::string label(static_cast<std::size_t>(depth) * 2U, ' ');
            label += node.attribute("name", node.type);
            label += " (" + node.type + ")";
            outline.addItem(std::move(label));
            outline_paths.push_back(path);
            for (std::size_t index = 0; index < node.children.size(); ++index) {
                std::vector<int> child_path = path;
                child_path.push_back(static_cast<int>(index));
                walk(node.children[index], std::move(child_path), depth + 1);
            }
        };
        walk(designer.resource().root(), {}, 0);
    };
    const auto sync_outline_selection = [&] {
        if (canvas.selection().empty()) {
            syncing_outline = true;
            outline.setCurrentIndex(-1);
            syncing_outline = false;
            return;
        }
        for (std::size_t index = 0; index < outline_paths.size(); ++index) {
            if (outline_paths[index] == canvas.selection()) {
                syncing_outline = true;
                outline.setCurrentIndex(static_cast<int>(index));
                syncing_outline = false;
                break;
            }
        }
    };
    const auto refreshProperties = [&] {
        const aurora::UiNode* node = designer.nodeAt(std::span<const int>(canvas.selection()));
        if (node == nullptr) {
            return;
        }
        syncing = true;
        std::vector<aurora::PropertyEntry> rows{{"Node", "type", node->type, {}, true}};
        for (const auto& [key, kind] : registry->attributes(node->type)) {
            const bool event = kind == aurora::UiAttributeKind::Command;
            aurora::PropertyEntry row{event ? "Events" : "Properties", key, node->attribute(key)};
            if (kind == aurora::UiAttributeKind::Boolean) row.choices = {"true", "false"};
            if (kind == aurora::UiAttributeKind::Layout)
                row.choices = {"absolute", "horizontal", "vertical", "flow", "grid"};
            rows.push_back(std::move(row));
            properties.setValidator(key, [&, type = node->type, key](std::string_view value) {
                return registry->validateAttribute(type, key, value);
            });
        }
        properties.setProperties(std::move(rows));
        property_scroll.setScrollOffset({});
        property_scroll.invalidateLayout();
        text_edit.setText(node->attribute("text"));
        x_edit.setText(node->attribute("x", "0"));
        y_edit.setText(node->attribute("y", "0"));
        width_edit.setText(node->attribute("width", "120"));
        height_edit.setText(node->attribute("height", "28"));
        const std::string variant = node->attribute("variant", "default");
        variant_combo.setCurrentIndex(variant == "primary" ? 1 : variant == "ghost" ? 2 : 0);
        syncing = false;
    };

    bool switching_document = false;
    const auto rebuild_document_combo = [&] {
        switching_document = true;
        documents_combo.clearItems();
        for (const std::string& title : document_titles) {
            documents_combo.addItem(title);
        }
        documents_combo.setCurrentIndex(current_document);
        switching_document = false;
    };
    auto bindings = std::make_shared<aurora::UiBuilder::Bindings>(previewData(form_path));
    canvas.setBindings(*bindings);
    const auto switch_document = [&](int index) {
        if (index < 0 || index >= static_cast<int>(documents.size()) || index == current_document) {
            return;
        }
        documents[static_cast<std::size_t>(current_document)] = std::move(designer);
        designer = std::move(documents[static_cast<std::size_t>(index)]);
        current_document = index;
        moving.reset();
        if (canvas.isRunMode()) canvas.leaveRunMode();
        run_toggle.setText("Run View");
        bindings_edit.setText("");
        *bindings = previewData(document_paths[static_cast<std::size_t>(index)]);
        canvas.setBindings(*bindings);
        canvas.clearSelection();
        canvas.update();
        rebuild_outline();
        refreshProperties();
        rebuild_document_combo();
        status.setText("Document: " + document_titles[static_cast<std::size_t>(current_document)]);
        update_title();
    };
    documents_combo.currentChanged.connect([&](int index) {
        if (!switching_document) {
            switch_document(index);
        }
    });
    auto& new_document = root.emplaceChild<aurora::Button>("New");
    new_document.setGeometry({520.0f, 660.0f, 60.0f, 28.0f});
    auto& open_document = root.emplaceChild<aurora::Button>("Open");
    open_document.setGeometry({20.0f, 700.0f, 60.0f, 28.0f});
    auto& save_as = root.emplaceChild<aurora::Button>("Save As");
    save_as.setGeometry({85.0f, 700.0f, 80.0f, 28.0f});
    auto& save_all = root.emplaceChild<aurora::Button>("Save All");
    save_all.setGeometry({170.0f, 700.0f, 80.0f, 28.0f});
    new_document.clicked.connect([&] {
        auto parsed = aurora::UiResource::parse(
            "panel name=root title=\"Designer\" width=640 height=420\n");
        if (!parsed.has_value()) {
            return;
        }
        documents.emplace_back(std::move(*parsed), registry);
        const std::string title = "Untitled " + std::to_string(documents.size());
        document_titles.push_back(title);
        document_paths.push_back({});
        saved_snapshots.emplace_back();
        const int index = static_cast<int>(documents.size()) - 1;
        switch_document(index);
        saved_snapshots[static_cast<std::size_t>(index)] = current_text();
        update_title();
        rebuild_document_combo();
    });

    open_document.clicked.connect([&] {
        auto selected = aurora::FileDialog::open(
            &window, aurora::FileDialogOptions{
                        .title = "Open UI resource",
                        .filters = {{"Aurora UI", "*.aurora.ui"}},
                        .default_extension = "aurora.ui",
                    });
        if (!selected.has_value()) {
            return;
        }
        const std::filesystem::path path(*selected);
        for (int index = 0; index < static_cast<int>(document_paths.size()); ++index) {
            if (document_paths[static_cast<std::size_t>(index)] == path) {
                switch_document(index);
                return;
            }
        }
        auto loaded = aurora::UiResource::load(path);
        if (!loaded.has_value()) {
            status.setText("Open failed: " + loaded.error().message);
            return;
        }
        documents.emplace_back(std::move(*loaded), registry);
        document_titles.push_back(path.filename().string());
        document_paths.push_back(path);
        saved_snapshots.emplace_back();
        const int index = static_cast<int>(documents.size()) - 1;
        switch_document(index);
        saved_snapshots[static_cast<std::size_t>(index)] = current_text();
        update_title();
        rebuild_document_combo();
        status.setText("Opened " + path.string());
    });

    const auto save_document_to = [&](int index, const std::filesystem::path& path) -> bool {
        aurora::Status result{};
        if (index == current_document) {
            result = designer.save(path);
        } else {
            result = documents[static_cast<std::size_t>(index)].save(path);
        }
        if (!result) {
            status.setText("Save failed: " + result.error().message);
            return false;
        }
        document_paths[static_cast<std::size_t>(index)] = path;
        document_titles[static_cast<std::size_t>(index)] = path.filename().string();
        if (index == current_document) {
            saved_snapshots[static_cast<std::size_t>(index)] = current_text();
        } else {
            saved_snapshots[static_cast<std::size_t>(index)] =
                aurora::UiResource::serialize(
                    documents[static_cast<std::size_t>(index)].resource().root());
        }
        return true;
    };

    save_as.clicked.connect([&] {
        auto selected = aurora::FileDialog::save(
            &window, aurora::FileDialogOptions{
                        .title = "Save UI resource as",
                        .filters = {{"Aurora UI", "*.aurora.ui"}},
                        .default_extension = "aurora.ui",
                    });
        if (!selected.has_value()) {
            return;
        }
        const std::filesystem::path path(*selected);
        if (save_document_to(current_document, path)) {
            rebuild_document_combo();
            update_title();
            status.setText("Saved " + path.string());
        }
    });

    save_all.clicked.connect([&] {
        int saved = 0;
        for (int index = 0; index < static_cast<int>(documents.size()); ++index) {
            std::filesystem::path path = document_paths[static_cast<std::size_t>(index)];
            if (path.empty()) {
                path = "designer-untitled-" + std::to_string(index + 1) + ".aurora.ui";
            }
            if (save_document_to(index, path)) {
                ++saved;
            } else {
                return;
            }
        }
        rebuild_document_combo();
        update_title();
        status.setText("Saved " + std::to_string(saved) + " documents");
    });

    properties.valueChanged.connect([&](const std::string& key, const std::string& value) {
        if (syncing) return;
        const auto path = canvas.selection();
        const auto* selected = designer.nodeAt(path);
        if (!selected) return;
        auto attrs = registry->attributes(selected->type);
        if (!attrs.contains(key)) return;
        const auto changed = attrs.at(key) == aurora::UiAttributeKind::Command
            ? designer.bindEvent(path, key, value) : designer.setAttribute(path, key, value);
        if (changed) {
            canvas.update();
            update_title();
        }
        if (changed && key == "text") {
            syncing = true;
            text_edit.setText(value);
            syncing = false;
        }
        if (changed && key == "name") {
            rebuild_outline();
            sync_outline_selection();
        }
        if (!changed) refreshProperties();
        status.setText(changed ? "Updated " + key : changed.error().message);
    });
    apply_layout.clicked.connect([&] {
        auto changed = designer.setLayout(canvas.selection(), layouts.currentText());
        if (changed) {
            canvas.documentChanged.emit();
            status.setText("Layout set. See Run View");
        } else status.setText(changed.error().message);
    });
    canvas.selectionChanged.connect([&] {
        refreshProperties();
        sync_outline_selection();
    });
    variant_combo.currentChanged.connect([&](int) {
        if (syncing || canvas.selection().empty()) {
            return;
        }
        (void)designer.setAttribute(std::span<const int>(canvas.selection()), "variant",
                                    variant_combo.currentText());
        canvas.update();
        canvas.refreshRunMode();
    });
    canvas.documentChanged.connect([&] {
        refreshProperties();
        rebuild_outline();
        sync_outline_selection();
        canvas.refreshRunMode();
        update_title();
    });
    move_into.clicked.connect([&] {
        if (moving || canvas.selection().empty() || canvas.isRunMode()) {
            moving.reset();
            status.setText("Select a child first");
            return;
        }
        moving = canvas.selection();
        moving_snapshot = current_text();
        status.setText("Pick a panel in the tree");
    });
    outline.currentChanged.connect([&](int index) {
        if (syncing_outline || index < 0 || index >= static_cast<int>(outline_paths.size())) {
            return;
        }
        if (moving) {
            const auto path = *moving;
            moving.reset();
            if (moving_snapshot != current_text() || canvas.isRunMode()) {
                status.setText("Form changed. Select again");
                sync_outline_selection();
                return;
            }
            auto result = designer.reparent(path, outline_paths[static_cast<std::size_t>(index)]);
            if (!result) {
                sync_outline_selection();
                status.setText(result.error().message);
                return;
            }
            canvas.selectPath(*result);
            canvas.documentChanged.emit();
            status.setText("Moved into panel");
            return;
        }
        canvas.selectPath(outline_paths[static_cast<std::size_t>(index)]);
        status.setText("Selected " + designer.nodeAt(std::span<const int>(canvas.selection()))->type);
    });
    rebuild_outline();

    const auto place_node = [&](std::string type) {
        canvas.beginPlacement(type);
        status.setText("Click canvas to place " + type);
    };
    place.clicked.connect([&] { place_node(catalog.currentText()); });
    const auto wire_drop = [&](PaletteButton& button) {
        button.dropped = [&](std::string type, aurora::Point position) {
            canvas.placeAtWindow(position, type);
            status.setText("Placed " + type);
        };
    };
    wire_drop(add_label);
    wire_drop(add_button);
    wire_drop(add_text);
    wire_drop(add_check);
    wire_drop(add_panel);
    add_label.clicked.connect([&] { place_node("label"); });
    add_button.clicked.connect([&] { place_node("button"); });
    add_text.clicked.connect([&] { place_node("textbox"); });
    add_check.clicked.connect([&] { place_node("checkbox"); });
    add_panel.clicked.connect([&] { place_node("panel"); });

    const auto parse_bindings = [&] {
        *bindings = previewData(document_paths[static_cast<std::size_t>(current_document)]);
        std::string_view text = bindings_edit.text();
        while (!text.empty()) {
            const std::size_t separator = text.find(';');
            const std::string_view part = text.substr(0, separator);
            const std::size_t equals = part.find('=');
            if (equals != std::string_view::npos && equals > 0) {
                (*bindings)[std::string(part.substr(0, equals))] =
                    std::string(part.substr(equals + 1));
            }
            if (separator == std::string_view::npos) {
                break;
            }
            text.remove_prefix(separator + 1);
        }
        canvas.setBindings(*bindings);
        canvas.refreshRunMode();
    };
    bindings_edit.textChanged.connect(parse_bindings);

    auto preview_window = std::make_shared<std::unique_ptr<aurora::Window>>();
    duplicate.clicked.connect([&] {
        canvas.duplicateSelected();
        status.setText("Duplicated selection");
    });
    const auto align_selection = [&](aurora::DesignerAlignment alignment, const char* name) {
        const std::vector<std::vector<int>> paths = canvas.selections();
        if (paths.size() < 2) {
            status.setText("Select at least two nodes to align");
            return;
        }
        const aurora::Status result = designer.align(paths, alignment);
        status.setText(result ? std::string("Aligned: ") + name
                              : "Align failed: " + result.error().message);
        canvas.update();
        refreshProperties();
        rebuild_outline();
    };
    align_left.clicked.connect([&] { align_selection(aurora::DesignerAlignment::Left, "left"); });
    align_top.clicked.connect([&] { align_selection(aurora::DesignerAlignment::Top, "top"); });
    align_center.clicked.connect(
        [&] { align_selection(aurora::DesignerAlignment::CenterX, "center"); });

    const auto reorder_selection = [&](int delta) {
        std::vector<int> path = canvas.selection();
        if (path.empty()) {
            status.setText("Select a node to reorder");
            return;
        }
        const int target = path.back() + delta;
        const aurora::Status result = designer.reorderNode(std::span<const int>(path), target);
        if (result) {
            path.back() = target;
            canvas.selectPath(path);
            status.setText(delta < 0 ? "Moved up" : "Moved down");
            rebuild_outline();
            refreshProperties();
        } else {
            status.setText("Reorder failed: " + result.error().message);
        }
    };
    move_up.clicked.connect([&] { reorder_selection(-1); });
    move_down.clicked.connect([&] { reorder_selection(1); });

    preview.clicked.connect([&] {
        const std::string text = aurora::UiResource::serialize(designer.resource().root());
        const auto resource = aurora::UiResource::parse(text);
        if (!resource.has_value()) {
            status.setText("Preview parse failed");
            return;
        }
        auto built = designer.registry().build(resource->root(), *bindings);
        if (!built.has_value()) {
            status.setText("Preview build failed");
            return;
        }
        preview_window->reset();
        aurora::WindowOptions options{
            .title = resource->root().attribute("title", "Designer Preview"),
            .size = {numberAttribute(resource->root(), "width", 640.0f),
                     numberAttribute(resource->root(), "height", 420.0f)},
            .minimumSize = {240.0f, 180.0f},
            .resizable = true,
            .centered = true,
        };
        *preview_window = std::make_unique<aurora::Window>(options);
        (*preview_window)->setContent(std::move(*built));
        (*preview_window)->show();
        status.setText("Preview opened");
    });

    text_edit.textChanged.connect([&] {
        if (syncing || canvas.selection().empty()) {
            return;
        }
        (void)designer.setAttribute(std::span<const int>(canvas.selection()), "text",
                                    text_edit.text());
        canvas.update();
        canvas.refreshRunMode();
    });
    x_edit.textChanged.connect([&] {
        if (syncing || canvas.selection().empty()) {
            return;
        }
        (void)designer.setAttribute(std::span<const int>(canvas.selection()), "x", x_edit.text());
        canvas.update();
        canvas.refreshRunMode();
    });
    y_edit.textChanged.connect([&] {
        if (syncing || canvas.selection().empty()) {
            return;
        }
        (void)designer.setAttribute(std::span<const int>(canvas.selection()), "y", y_edit.text());
        canvas.update();
        canvas.refreshRunMode();
    });
    const auto resize_selection = [&] {
        if (syncing || canvas.selection().empty()) {
            return;
        }
        try {
            const aurora::Status result =
                designer.resizeNode(std::span<const int>(canvas.selection()),
                                    std::stof(width_edit.text()),
                                    std::stof(height_edit.text()));
            if (result) {
                canvas.update();
                canvas.refreshRunMode();
            } else {
                status.setText("Resize failed: " + result.error().message);
            }
        } catch (const std::exception&) {
            status.setText("Resize failed: W/H must be numbers");
        }
    };
    width_edit.textChanged.connect(resize_selection);
    height_edit.textChanged.connect(resize_selection);

    set_attribute.clicked.connect([&] {
        if (key_edit.text().empty()) {
            return;
        }
        const aurora::Status result = designer.setAttribute(
            std::span<const int>(canvas.selection()), key_edit.text(), value_edit.text());
        status.setText(result ? "Attribute set" : "Attribute failed: " + result.error().message);
        if (result) {
            refreshProperties();
            canvas.update();
        }
    });
    remove_attribute.clicked.connect([&] {
        if (key_edit.text().empty()) {
            return;
        }
        const aurora::Status result = designer.removeAttribute(
            std::span<const int>(canvas.selection()), key_edit.text());
        status.setText(result ? "Attribute removed" : "Remove failed: " + result.error().message);
        if (result) {
            refreshProperties();
            canvas.update();
        }
    });

    undo.clicked.connect([&] {
        status.setText(designer.undo() ? "Undo" : "Nothing to undo");
        canvas.clearSelection();
        canvas.documentChanged.emit();
    });
    redo.clicked.connect([&] {
        status.setText(designer.redo() ? "Redo" : "Nothing to redo");
        canvas.clearSelection();
        canvas.documentChanged.emit();
    });
    remove.clicked.connect([&] {
        if (canvas.selection().empty()) {
            return;
        }
        const aurora::Status result =
            designer.removeNode(std::span<const int>(canvas.selection()));
        if (result) {
            status.setText("Deleted node");
            canvas.clearSelection();
            canvas.update();
            rebuild_outline();
        } else {
            status.setText("Delete failed: " + result.error().message);
        }
    });

    save.clicked.connect([&] {
        std::filesystem::path& path = document_paths[static_cast<std::size_t>(current_document)];
        if (path.empty()) {
            path = "designer-untitled-" + std::to_string(current_document + 1) + ".aurora.ui";
        }
        const aurora::Status result = designer.save(path);
        if (result) {
            saved_snapshots[static_cast<std::size_t>(current_document)] = current_text();
            document_titles[static_cast<std::size_t>(current_document)] =
                path.filename().string();
            rebuild_document_combo();
            update_title();
        }
        status.setText(result ? "Saved " + path.string()
                              : "Save failed: " + result.error().message);
    });
    run_toggle.clicked.connect([&] {
        if (canvas.isRunMode()) {
            canvas.leaveRunMode();
            run_toggle.setText("Run View");
            status.setText("Design view");
        } else if (canvas.enterRunMode()) {
            run_toggle.setText("Design View");
            status.setText("Run view");
        } else {
            status.setText("Cannot build run view");
        }
        canvas.update();
    });

    refreshProperties();
    if (!exercise.empty()) {
#include "exercise_settings.inc"
    }
    if (!roundtrip.empty()) {
        // Drive the same controls used interactively. The fixture includes an extension.
        if (!registry->attributes("gauge").contains("percent")) return 3;
        layouts.setCurrentIndex(4);
        apply_layout.clicked.emit();
        canvas.selectPath({0});
        if (!properties.setValue("percent", "73")) return 4;
        canvas.selectPath({1});
        if (!properties.setValue("onClick", "device.save")) return 5;
        if (!designer.save(roundtrip)) return 6;
        auto restored = aurora::UiResource::load(roundtrip);
        if (!restored || !registry->diagnostics(aurora::UiResource::serialize(restored->root())).empty() ||
            restored->root().attribute("layout") != "grid" ||
            restored->root().children.at(0).attribute("percent") != "73" ||
            restored->root().children.at(1).attribute("onClick") != "device.save") return 7;
        if (!canvas.enterRunMode()) return 8;
        (void)window.renderToImage();
        if (canvas.children().empty()) return 9;
        auto& panel = *canvas.children().back();
        auto& button = dynamic_cast<aurora::Button&>(*panel.children()[1]);
        button.clicked.emit();
        if (status.text() != "Event device.save" || button.geometry().x <= 0) return 10;
        std::printf("%s", aurora::inspectWidgetTree(panel).c_str());
        return 0;
    }
    window.confirm_close = [&] {
        if (!any_dirty()) {
            return true;
        }
        return aurora::MessageDialog::show(&window, "Unsaved changes",
                                           "Discard unsaved changes and close the designer?",
                                           aurora::MessageBoxButtons::OkCancel) ==
               aurora::DialogResult::Accepted;
    };

    window.show();
    return application.run();
}

}  // namespace

int main(int argc, char** argv) {
    try {
        return run(argc, argv);
    } catch (const std::exception& error) {
        std::fprintf(stderr, "designer_editor: %s\n", error.what());
        return 2;
    }
}




