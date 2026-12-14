bool syncingTree = false;
auto syncTree = [&] {
    syncingTree = true;
    auto pos = std::ranges::find(outline_paths, canvas.selection());
    outline.setCurrentIndex(pos == outline_paths.end() ? -1 : static_cast<int>(pos - outline_paths.begin()));
    syncingTree = false;
};
auto rebuildTree = [&] {
    syncingTree = true;
    outline.cancelInteraction();
    outline.clearItems();
    outline_paths.clear();
    auto walk = [&](auto&& self, const aurora::UiNode& n, NodePath path) -> void {
        auto name = n.attribute("name", n.type);
        const bool folded = collapsed.contains(path) && object_filter.text().empty();
        if (matches(name, object_filter.text()) || matches(n.type, object_filter.text())) {
            auto mark = n.children.empty() ? "   " : folded ? "+ " : "- ";
            auto label = mark + std::string(path.size() * 3, ' ') + name + "  · " + n.type;
            if (n.attribute("visible") == "false")
                label += " (hidden)";
            outline.addItem(std::move(label));
            outline_paths.push_back(path);
        }
        if (folded)
            return;
        for (int i = 0; i < static_cast<int>(n.children.size()); ++i) {
            path.push_back(i);
            self(self, n.children[i], path);
            path.pop_back();
        }
    };
    walk(walk, designer.resource().root(), {});
    syncTree();
};
object_filter.textChanged.connect([&] { rebuildTree(); });
outline.fold = [&](int i) {
    const auto p = outline_paths.at(i);
    if (!designer.nodeAt(p)->children.empty()) {
        if (!collapsed.erase(p))
            collapsed.insert(p);
        rebuildTree();
    }
};
outline.itemActivated.connect([&](int i) {
    if (i >= 0)
        outline.fold(i);
});
outline.drop = [&](int src, int dest, int side) {
    auto source = outline_paths.at(src), target = outline_paths.at(dest);
    if (!side && container(*registry, designer.nodeAt(target)))
        canvas.move(source, target, -1);
    else if (!target.empty())
        canvas.move(source, parentOf(target), target.back() + (side > 0));
};
outline.reorder = [&](int delta) {
    auto path = canvas.selection();
    if (path.empty())
        return;
    const int gap = path.back() + (delta < 0 ? -1 : 2);
    if (gap >= 0)
        canvas.move(path, parentOf(path), gap);
};
move_up.clicked.connect([&] { outline.reorder(-1); });
move_down.clicked.connect([&] { outline.reorder(1); });
move_into.clicked.connect([&] {
    if (moving || canvas.selection().empty() || canvas.isRunMode()) {
        moving.reset();
        status.setText("Select one child first");
        return;
    }
    moving = canvas.selection();
    status.setText("Pick a target panel in the tree · Esc cancels");
});
outline.cancel = [&] { moving.reset(); };
outline.currentChanged.connect([&](int index) {
    if (syncingTree || index < 0 || index >= static_cast<int>(outline_paths.size()))
        return;
    auto path = outline_paths[index];
    if (moving) {
        auto from = *moving;
        moving.reset();
        if (!canvas.move(from, path, -1))
            syncTree();
    } else
        canvas.selectPath(path);
});
canvas.selectionChanged.connect([&] {
    if (std::ranges::find(outline_paths, canvas.selection()) == outline_paths.end()) {
        auto p = canvas.selection();
        while (!p.empty()) {
            p.pop_back();
            collapsed.erase(p);
        }
        object_filter.setText("");
        rebuildTree();
    } else
        syncTree();
    refreshProperties();
    if (canvas.automatic(parentOf(canvas.selection())) && !canvas.selection().empty())
        status.setText("Drag to reorder · Shift-drag to another panel · use stretch in Layout");
});
canvas.documentChanged.connect([&] {
    moving.reset();
    canvas.refresh();
    diagnose();
    // A path can now denote another object. Do not apply stale fold targets.
    collapsed.clear();
    rebuildTree();
    refreshProperties();
    updateTitle();
});
