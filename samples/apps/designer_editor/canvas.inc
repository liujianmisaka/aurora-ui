class DesignerCanvas final : public aurora::Widget {
public:
    DesignerCanvas(aurora::UiDesigner& model, aurora::ScrollView& viewport)
        : Widget("DesignerCanvas"), model_(model), viewport_(viewport) {
        setFocusPolicy(aurora::FocusPolicy::StrongFocus);
    }

    const NodePath& selection() const { return selected_; }
    std::vector<NodePath> selections() const {
        if (selected_.empty())
            return {};
        auto paths = extra_;
        paths.insert(paths.begin(), selected_);
        return paths;
    }
    const Surface& surface() const { return surface_; }
    bool isRunMode() const { return live_ != nullptr; }
    float zoom() const {
        if (live_)
            return 1;
        if (zoom_ > 0)
            return zoom_;
        return std::max(0.001f, std::min(viewport_.size().width / surface_.size.width,
                                         viewport_.size().height / surface_.size.height));
    }
    void setZoom(float value) {
        cancelInteraction();
        zoom_ = value;
        viewport_.invalidateLayout();
        update();
    }
    Size sizeHint() const override {
        if (!surface_.error.empty())
            return {240, 90};
        return {surface_.size.width * zoom(), surface_.size.height * zoom()};
    }
    void simulate(std::optional<Size> size) {
        simulated_ = size;
        refresh();
    }
    Size formDimensions() const { return surface_.size; }
    void setBindings(aurora::UiBindings bindings) {
        bindings_ = std::move(bindings);
        refresh();
    }
    void refresh() {
        cancelInteraction();
        bool running = isRunMode();
        if (running)
            leaveRunMode();
        surface_.build(model_, bindings_, simulated_, scale());
        viewport_.invalidateLayout();
        update();
        if (!surface_.error.empty())
            message.emit(surface_.error);
        else if (running)
            (void)enterRunMode();
    }
    bool enterRunMode() {
        if (live_)
            return true;
        cancelInteraction();
        if (!surface_.error.empty())
            return false;
        const auto& root = model_.resource().root();
        session = std::make_unique<PreviewSession>(model_.registry(), root, bindings_);
        session->output = [this](auto& text) { message.emit(text); };
        auto made = model_.registry().buildLive(root, session->fields, session->router);
        if (!made) {
            session.reset();
            message.emit(made.error().message);
            return false;
        }
        live_ = &addChild(std::move(*made));
        live_->setGeometry({Point{}, surface_.size});
        viewport_.invalidateLayout();
        update();
        return true;
    }
    void leaveRunMode() {
        if (live_) {
            session->fields->unbind(*live_);
            live_->hide();
            removeChild(*live_);
            live_ = nullptr;
            session.reset();
            viewport_.invalidateLayout();
            update();
        }
    }
    void selectPath(NodePath path, bool reveal = true) {
        if (live_ || !model_.nodeAt(path))
            return;
        gesture_.reset();
        selected_ = std::move(path);
        extra_.clear();
        if (reveal && !selected_.empty()) {
            auto r = screen(surface_.at(selected_).clip);
            if (!r.isEmpty()) {
                auto offset = viewport_.scrollOffset();
                const auto extent = viewport_.size();
                if (r.right() > offset.x + extent.width - 12)
                    offset.x = r.right() - extent.width + 12;
                if (r.bottom() > offset.y + extent.height - 12)
                    offset.y = r.bottom() - extent.height + 12;
                viewport_.setScrollOffset(
                    {r.width > extent.width ? r.center().x - extent.width / 2 : std::min(offset.x, r.x),
                     r.height > extent.height ? r.center().y - extent.height / 2 : std::min(offset.y, r.y)});
            }
        }
        update();
        selectionChanged.emit();
    }
    void clearSelection() { selectPath({}); }
    void beginPlacement(std::string type) {
        if (live_)
            return;
        cancelInteraction();
        placement_ = std::move(type);
        setFocus();
    }
    void placeAtWindow(Point p, std::string type) {
        if (live_ || !surface_.error.empty() || !viewport_.boundsInWindow().contains(p))
            return;
        place(fromScreen(mapFromWindow(p)), type);
    }
    void duplicateSelected() {
        if (selected_.empty())
            return;
        auto next = selected_;
        ++next.back();
        edit(next, [&](auto& model) { return model.duplicateNode(selected_); });
    }
    void copySelected() {
        if (!selected_.empty())
            clipboard_ = *model_.nodeAt(selected_);
    }
    void pasteClipboard() {
        if (clipboard_)
            insert(*clipboard_, insertionParent());
    }
    bool snapEnabled = true;
    bool automatic(const NodePath& path) const {
        auto* n = model_.nodeAt(path);
        return n && (n->attribute("layout", "absolute") != "absolute" ||
                     n->type=="dockcontainer" || n->type=="tabview" || n->type=="scrollview");
    }
    bool fixedSelection() const {
        if (selected_.empty() || automatic(parentOf(selected_)))
            return false;
        return std::ranges::all_of(extra_, [&](const auto& p) { return parentOf(p) == parentOf(selected_); });
    }

    // Validate on a copy, then publish the complete transaction and one selection change.
    template <class F> bool edit(NodePath next, F apply, bool keepGroup = false) {
        if (live_) {
            message.emit("Return to Design View first");
            return false;
        }
        auto draft = model_;
        draft.beginTransaction();
        auto result = apply(draft);
        if (!result) {
            message.emit(result.error().message);
            return false;
        }
        if (!draft.endTransaction() || !draft.nodeAt(next))
            return false;
        const auto text = aurora::UiResource::serialize(draft.resource().root());
        if (text == aurora::UiResource::serialize(model_.resource().root()))
            return false;
        history.record(selected_, next);
        model_ = std::move(draft);
        selected_ = std::move(next);
        if (!keepGroup)
            extra_.clear();
        documentChanged.emit();
        return true;
    }
    bool restore(bool redo) {
        cancelInteraction();
        if (live_ || !(redo ? model_.redo() : model_.undo()))
            return false;
        auto& src = redo ? history.redo : history.undo;
        auto& dst = redo ? history.undo : history.redo;
        selected_.clear();
        extra_.clear();
        if (!src.empty()) {
            selected_ = redo ? src.back().after : src.back().before;
            dst.push_back(std::move(src.back()));
            src.pop_back();
        }
        documentChanged.emit();
        return true;
    }
    void erase() {
        if (selected_.empty())
            return;
        auto paths = selections();
        std::ranges::sort(paths, std::greater{});
        edit({}, [&](auto& model) -> aurora::Status {
            for (const auto& p : paths)
                if (auto ok = model.removeNode(p); !ok)
                    return ok;
            return {};
        });
    }
    SelectionHistory history;
    std::unique_ptr<PreviewSession> session;
    aurora::Signal<void(const std::string&)> message;
    aurora::Signal<void()> selectionChanged, documentChanged, saveRequested;

    // The index is a gap in the original destination list, before removing the source.
    bool move(const NodePath& source, NodePath dest, int gap, std::optional<Point> drop = {}) {
        const auto* target = model_.nodeAt(dest);
        if (source.empty() || !model_.nodeAt(source) || !container(model_.registry(), target) ||
            std::ranges::starts_with(dest, source) || !surface_.error.empty()) {
            message.emit("Choose a separate panel or group");
            return false;
        }
        const auto old = parentOf(source);
        int count = static_cast<int>(target->children.size());
        if (gap < 0)
            gap = count;
        if (gap > count)
            return false;
        NodePath next = dest;
        if (old == dest) {
            if (gap > source.back())
                --gap;
            if (gap == source.back())
                return false;
        } else if (std::ranges::starts_with(dest, old) && dest.size() > old.size() &&
                   dest[old.size()] > source.back())
            --next[old.size()];
        next.push_back(gap);
        if (old != dest && !automatic(dest) &&
            (!surface_.nodes.contains(source) || !surface_.nodes.contains(dest))) {
            message.emit("Cannot determine position inside this host");
            return false;
        }
        return edit(next, [&](auto& draft) -> aurora::Status {
            if (old == dest)
                return draft.reorderNode(source, gap);
            auto moved = draft.reparent(source, dest);
            if (!moved)
                return std::unexpected(moved.error());
            if (!automatic(dest)) {
                const auto xy = drop.value_or(surface_.at(source).bounds.position()) -
                                surface_.at(dest).bounds.position();
                if (auto ok = position(draft, *moved, xy); !ok)
                    return ok;
            }
            if (gap != count)
                return draft.reorderNode(*moved, gap);
            return {};
        });
    }

    void paintEvent(aurora::PaintEvent& event) override {
        auto& p = event.painter();
        const auto& palette = theme().palette;
        p.fillRect(rect(), palette.surfaceAlt);
        if (live_)
            return;
        if (surface_.dpi != scale())
            surface_.build(model_, bindings_, simulated_, scale());
        if (!surface_.error.empty()) {
            p.drawText(rect(), surface_.error, theme().fonts.body, palette.text);
            return;
        }
        p.drawImage(screen({Point{}, surface_.size}), surface_.image);
        p.drawRect(screen({Point{}, surface_.size}), palette.border);
        for (const auto& path : selections()) {
            auto area = screen(surface_.at(path).clip);
            if (area.isEmpty())
                continue;
            p.drawRect(area, palette.accent, 2);
            if (path == selected_ && extra_.empty() && fixedSelection() &&
                surface_.at(path).clip == surface_.at(path).bounds)
                for (const auto& [x, y] : handles(area))
                    p.fillRect({x - 3, y - 3, 6, 6}, palette.accent);
        }
        if (gesture_ && gesture_->active) {
            if (!gesture_->guide.isEmpty())
                p.fillRect(screen(gesture_->guide), palette.accent);
            if (gesture_->valid)
                p.drawRect(screen(gesture_->preview), palette.accent, 2);
            if (gesture_->snapX)
                p.fillRect(screen({*gesture_->snapX, 0, 1, surface_.size.height}), palette.accent);
            if (gesture_->snapY)
                p.fillRect(screen({0, *gesture_->snapY, surface_.size.width, 1}), palette.accent);
        }
    }
    void cancelInteraction() override {
        placement_.clear();
        gesture_.reset();
        update();
    }

protected:
    void mousePressEvent(aurora::MouseEvent& e) override {
        if (live_ || e.button() != aurora::MouseButton::Left || !surface_.error.empty())
            return;
        e.accept();
        setFocus();
        auto pt = fromScreen(e.position());
        if (!placement_.empty()) {
            auto type = std::exchange(placement_, {});
            place(pt, type);
            return;
        }
        gesture_.reset();
        if (fixedSelection() && extra_.empty()) {
            auto n = surface_.at(selected_);
            if (!n.clip.isEmpty() && n.clip == n.bounds) {
                int i = 0;
                for (auto q : handles(screen(n.bounds))) {
                    if (std::abs(e.position().x - q.x) <= 4 && std::abs(e.position().y - q.y) <= 4) {
                        gesture_.emplace(pt, n.bounds, i);
                        return;
                    }
                    ++i;
                }
            }
        }
        auto hit = surface_.hit(pt);
        if (hit.empty()) {
            clearSelection();
            return;
        }
        if ((e.modifiers() & aurora::Modifier::Control) != aurora::Modifier::None && !selected_.empty()) {
            if (hit == selected_) {
                if (extra_.empty())
                    selected_.clear();
                else {
                    selected_ = extra_.back();
                    extra_.pop_back();
                }
            } else if (auto it = std::ranges::find(extra_, hit); it != extra_.end())
                extra_.erase(it);
            else if (parentOf(hit) == parentOf(selected_))
                extra_.push_back(hit);
            else {
                message.emit("Multi-select siblings only");
                return;
            }
            selectionChanged.emit();
            update();
            return;
        }
        if (auto it = std::ranges::find(extra_, hit); it != extra_.end()) {
            std::swap(selected_, *it);
            selectionChanged.emit();
        } else if (hit != selected_)
            selectPath(hit, false);
        gesture_.emplace(pt, surface_.at(hit).bounds, -1);
    }
    void mouseMoveEvent(aurora::MouseEvent& e) override {
        if (!gesture_)
            return;
        previewDrop(fromScreen(e.position()), e.modifiers());
        e.accept();
    }
    void mouseReleaseEvent(aurora::MouseEvent& e) override {
        if (!gesture_ || e.button() != aurora::MouseButton::Left)
            return;
        e.accept();
        previewDrop(fromScreen(e.position()), e.modifiers());
        auto g = *gesture_;
        cancelInteraction();
        if (!g.active || !g.valid || !viewport_.boundsInWindow().contains(e.globalPosition()))
            return;
        if (g.gap >= 0 || g.parent != parentOf(selected_)) {
            move(selected_, g.parent, g.gap, g.preview.position());
            return;
        }
        auto paths = selections();
        const auto delta = g.preview.position() - g.start.position();
        edit(
            selected_,
            [&](auto& draft) -> aurora::Status {
                for (const auto& path : paths) {
                    if (delta.x != 0 || delta.y != 0) {
                        if (auto ok = position(draft, path, surface_.at(path).local.position() + delta); !ok)
                            return ok;
                    }
                }
                if (g.handle >= 0)
                    return draft.resizeNode(selected_, g.preview.width, g.preview.height);
                return {};
            },
            true);
    }

    void keyPressEvent(aurora::KeyEvent& e) override {
        if (live_) {
            if (session && session->router->dispatch(e.key(),e.modifiers())) e.accept();
            return;
        }
        using K = aurora::Key;
        const auto k = e.key();
        const bool ctrl = (e.modifiers() & aurora::Modifier::Control) != aurora::Modifier::None;
        if (k == K::Escape)
            cancelInteraction();
        else if (ctrl && k == K::Z)
            restore(false);
        else if (ctrl && k == K::Y)
            restore(true);
        else if (ctrl && k == K::C)
            copySelected();
        else if (ctrl && k == K::V)
            pasteClipboard();
        else if (ctrl && k == K::D)
            duplicateSelected();
        else if (ctrl && k == K::S)
            saveRequested.emit();
        else if (k == K::Delete)
            erase();
        else
            return;
        e.accept();
    }

private:
    struct Gesture {
        Point down;
        Rect start;
        int handle;
        Rect preview{}, guide{};
        bool valid = false, active = false;
        NodePath parent;
        int gap = -1;
        std::optional<float> snapX, snapY;
        Gesture(Point p, Rect bounds, int index) : down(p), start(bounds), handle(index) {}
    };
    static std::array<Point, 8> handles(Rect r) {
        const auto x = r.x + r.width / 2, y = r.y + r.height / 2;
        return {{{r.x, r.y},
                 {x, r.y},
                 {r.right(), r.y},
                 {r.x, y},
                 {r.right(), y},
                 {r.x, r.bottom()},
                 {x, r.bottom()},
                 {r.right(), r.bottom()}}};
    }
    Rect screen(Rect r) const {
        float z = zoom();
        return {r.x * z, r.y * z, r.width * z, r.height * z};
    }
    Point fromScreen(Point p) const { return {p.x / zoom(), p.y / zoom()}; }
    static aurora::Status position(aurora::UiDesigner& draft, const NodePath& path, Point p) {
        if (auto ok = draft.setAttribute(path, "x", std::format("{:.2f}", p.x)); !ok)
            return ok;
        return draft.setAttribute(path, "y", std::format("{:.2f}", p.y));
    }
    NodePath insertionParent() const {
        return container(model_.registry(), model_.nodeAt(selected_)) ? selected_ : parentOf(selected_);
    }
    void insert(aurora::UiNode node, NodePath parent) {
        auto* target = model_.nodeAt(parent);
        if (!container(model_.registry(), target)) {
            message.emit("Select a container");
            return;
        }
        auto path = parent;
        path.push_back(static_cast<int>(target->children.size()));
        edit(path, [&](auto& draft) { return draft.addChild(parent, std::move(node)); });
    }
    void place(Point p, const std::string& type) {
        if (!surface_.error.empty() || !surface_.at({}).clip.contains(p))
            return;
        auto parent = insertionParent();
        if (!surface_.at(parent).clip.contains(p)) {
            parent = surface_.hit(p);
            while (!parent.empty() && !container(model_.registry(), model_.nodeAt(parent)))
                parent.pop_back();
        }
        aurora::UiNode node;
        node.type = type;
        const auto* info = model_.registry().describe(type);
        if (!info && model_.registry().attributes(type).contains("text"))
            node.attributes["text"] = type;
        if (!automatic(parent)) {
            const auto local = p - surface_.at(parent).bounds.position();
            node.attributes["x"] = std::format("{:.0f}", local.x);
            node.attributes["y"] = std::format("{:.0f}", local.y);
        }
        node.attributes["width"] = container(model_.registry(), &node) ? "180" : "140";
        node.attributes["height"] = container(model_.registry(), &node) ? "100" : "32";
        if (info) {
            node.attributes["width"] = std::format("{}", info->size.width);
            node.attributes["height"] = std::format("{}", info->size.height);
        }
        insert(std::move(node), parent);
    }
    void previewDrop(Point pt, aurora::Modifier mods) {
        auto& g = *gesture_;
        const auto delta = pt - g.down;
        g.active = std::max(std::abs(delta.x), std::abs(delta.y)) * zoom() >= 3;
        g.valid = false;
        g.gap = -1;
        g.guide = {};
        g.snapX.reset();
        g.snapY.reset();
        update();
        if (!g.active || !surface_.at({}).clip.contains(pt))
            return;
        g.preview = g.start.translated(delta);
        g.parent = parentOf(selected_);
        if (g.handle >= 0) {
            auto r = g.start;
            if (g.handle == 0 || g.handle == 3 || g.handle == 5) {
                r.x += delta.x;
                r.width -= delta.x;
            }
            if (g.handle == 2 || g.handle == 4 || g.handle == 7)
                r.width += delta.x;
            if (g.handle < 3) {
                r.y += delta.y;
                r.height -= delta.y;
            }
            if (g.handle >= 5)
                r.height += delta.y;
            g.preview = r;
            g.valid = r.width >= 1 && r.height >= 1;
            return;
        }
        if ((mods & aurora::Modifier::Shift) != aurora::Modifier::None) {
            g.parent = surface_.hit(pt);
            while (!g.parent.empty() && !container(model_.registry(), model_.nodeAt(g.parent)))
                g.parent.pop_back();
            if (std::ranges::starts_with(g.parent, selected_))
                return;
        }
        auto area = surface_.at(g.parent);
        if (!area.clip.contains(pt)) {
            message.emit("Shift-drag to another panel");
            return;
        }
        if (!extra_.empty() && (!fixedSelection() || g.parent != parentOf(selected_))) {
            message.emit("Drag one item in a managed layout");
            return;
        }
        g.valid = true;
        const auto* target = model_.nodeAt(g.parent);
        const bool managed = automatic(g.parent);
        bool vertical = target->attribute("layout") == "vertical";
        float best = std::numeric_limits<float>::max();
        float nearestX = 4 / zoom(), nearestY = 4 / zoom();
        const auto snap = [&](Rect r) {
            if(!snapEnabled)return;
            for (float x : {r.x, r.right(), r.x + r.width / 2})
                for (float own : {g.preview.x, g.preview.right(), g.preview.x + g.preview.width / 2})
                    if (std::abs(x - own) < std::abs(nearestX)) {
                        nearestX = x - own;
                        g.snapX = x;
                    }
            for (float y : {r.y, r.bottom(), r.y + r.height / 2})
                for (float own : {g.preview.y, g.preview.bottom(), g.preview.y + g.preview.height / 2})
                    if (std::abs(y - own) < std::abs(nearestY)) {
                        nearestY = y - own;
                        g.snapY = y;
                    }
        };
        if (!managed)
            snap(area.bounds);
        for (int i = 0; i < static_cast<int>(target->children.size()); ++i) {
            auto child = g.parent;
            child.push_back(i);
            auto r = surface_.at(child).clip;
            if (r.isEmpty())
                continue;
            if (!managed) {
                if (child != selected_ && std::ranges::find(extra_, child) == extra_.end())
                    snap(r);
                continue;
            }
            // Use actual row edges, including wraps, hidden slots and partially clipped cells.
            for (int after : {0, 1}) {
                const float edge = vertical ? (after ? r.bottom() : r.y) : (after ? r.right() : r.x);
                float cross = vertical ? pt.x - std::clamp(pt.x, r.x, r.right())
                                       : pt.y - std::clamp(pt.y, r.y, r.bottom());
                const float distance = std::abs((vertical ? pt.y : pt.x) - edge) + std::abs(cross) * 4;
                if (distance < best) {
                    best = distance;
                    g.gap = i + after;
                    g.guide = vertical ? Rect{r.x, edge - 1, r.width, 2} : Rect{edge - 1, r.y, 2, r.height};
                }
            }
        }
        if (managed && g.gap < 0)
            g.gap = static_cast<int>(target->children.size());
        if (g.snapX)
            g.preview.x += nearestX;
        if (g.snapY)
            g.preview.y += nearestY;
        message.emit(std::format("{} · {}", target->attribute("name", target->type),
                                 managed ? "Insert " + std::to_string(g.gap + 1) : "Move"));
    }
    aurora::UiDesigner& model_;
    aurora::ScrollView& viewport_;
    aurora::Widget* live_ = nullptr;
    Surface surface_;
    NodePath selected_;
    std::vector<NodePath> extra_;
    std::optional<Gesture> gesture_;
    std::string placement_;
    std::optional<aurora::UiNode> clipboard_;
    aurora::UiBindings bindings_;
    std::optional<Size> simulated_;
    float zoom_ = 1;
};
