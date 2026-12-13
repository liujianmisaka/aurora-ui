// Exercise editor behavior through the same Window dispatch API as the user-facing tools.
const auto require = [&](bool ok, const std::string& reason) {
    if (!ok)
        throw std::runtime_error(std::format("{} {}x{}: {} ({})", form_path.string(), workspace.width,
                                             workspace.height, reason, status.text()));
};
const auto nameOf = [&](const NodePath& path) {
    auto* node = designer.nodeAt(path);
    return node ? node->attribute("name", node->type) : std::string("<missing>");
};
auto render = [&] { require(!window.renderToImage().isNull(), "render"); };
const auto click = [&](Point p) {
    window.dispatchMousePress(p);
    window.dispatchMouseRelease(p);
};
const auto point = [&](const NodePath& path, float x = 0.5f, float y = 0.5f) {
    auto r = canvas.surface().at(path).clip;
    const float z = canvas.zoom();
    return canvas.mapToWindow(Point{(r.x + r.width * x) * z, (r.y + r.height * y) * z});
};
const auto pick = [&](const NodePath& path) {
    auto p = point(path);
    require(viewport.boundsInWindow().contains(p),
            std::format("in viewport {} zoom={} point={},{}", nameOf(path), canvas.zoom(), p.x, p.y));
    click(p);
    auto r = canvas.surface().at(path).clip;
    require(canvas.selection() == path,
            std::format("design {} expected {} at {},{} rect [{},{},{},{}], hit {}", canvas.zoom(),
                        nameOf(path), p.x, p.y, r.x, r.y, r.width, r.height, nameOf(canvas.selection())));
};
const auto drag = [&](Point a, Point b, bool cancel = false) {
    const auto before = current_text();
    window.dispatchMousePress(a);
    window.dispatchMouseMove(b);
    require(before == current_text(), "no writes until release");
    if (cancel)
        window.dispatchKeyPress(aurora::Key::Escape);
    window.dispatchMouseRelease(b);
    if (cancel)
        require(before == current_text(), "cancelled drop");
};
const auto before = current_text();
for (auto* widget : root.children()) {
    auto r = widget->geometry();
    require(r.x >= 0 && r.y >= 0 && r.right() <= workspace.width && r.bottom() <= workspace.height &&
                !r.isEmpty(),
            "tool unreachable: " + std::string(widget->className()));
}
using K = aurora::Key;
const auto ctrl = aurora::Modifier::Control;
const bool nested = designer.resource().root().attribute("name") == "page";
for (int index : {1, 0, 4}) {
    zoom.setCurrentIndex(index);
    render();
    auto path = nested ? NodePath{0, 1, 4} : NodePath{1};
    canvas.selectPath(path);
    render();
    canvas.clearSelection();
    pick(path);
    if (nested) {
        require(canvas.surface().at({0, 1, 1}).clip.isEmpty(), "hidden occupies space");
        canvas.selectPath({1, 1});
        render();
        canvas.clearSelection();
        pick({1, 1});
    }
}
zoom.setCurrentIndex(1);
render();
if (!nested) {
    pick({0});
    require(!properties.setValue("percent", "125") && current_text() == before, "range rejection");
    // Drive a range-limited numeric editor using text and key dispatch.
    property_filter.setText("percent");
    render();
    properties.activate(properties.propertyCount() - 1);
    window.dispatchKeyPress(K::A, ctrl);
    window.dispatchTextInput("125");
    window.dispatchKeyPress(K::Enter);
    require(current_text() == before && !designer.canUndo(), "invalid numeric draft");
    window.dispatchKeyPress(K::Escape);
    properties.activate(properties.propertyCount() - 1);
    window.dispatchKeyPress(K::A, ctrl);
    window.dispatchTextInput("82");
    window.dispatchKeyPress(K::Enter);
    require(designer.nodeAt(NodePath{0})->attribute("percent") == "82", "numeric Enter");
    undo.clicked.emit();
    require(current_text() == before && !files.anyDirty(), "numeric undo");
    property_filter.setText("");
    pick({1});
    const auto a = point({1}), b = point({0}, 0.1f);
    drag(a, b, true);
    window.dispatchMousePress(a);
    window.dispatchMouseMove(b);
    canvas.cancelInteraction(); // WM_CAPTURECHANGED routes to this override.
    window.dispatchMouseRelease(b);
    require(current_text() == before && !designer.canUndo(), "lost capture");
    window.dispatchMousePress(a);
    window.dispatchMouseMove(b);
    new_document.clicked.emit();
    window.dispatchMouseRelease(b);
    require(files.current == 1 && designer.resource().root().children.empty(), "switch during drag");
    switchTab(0);
    zoom.setCurrentIndex(1);
    render();
    require(current_text() == before && !designer.canUndo(), "return after cancelled drag");
    drag(a, {a.x + 5, a.y});
    require(!designer.canUndo(), "same slot must not create undo");
    drag(a, b);
    require(nameOf({0}) == "save" && !designer.nodeAt(NodePath{0})->has("x"), "grid reorder");
    window.dispatchKeyPress(K::Z, ctrl);
    require(current_text() == before && !designer.canUndo() && canvas.selection() == NodePath{1},
            "undo order");
    canvas.clearSelection();
    require(properties.setValue("columns", "1"), "change columns");
    require(canvas.surface().at({1}).bounds.y > 0, "new grid row");
    undo.clicked.emit();
    require(current_text() == before && !files.anyDirty(), "undo columns");
    const auto r = canvas.surface().at({1}).bounds;
    const float left = r.x * canvas.zoom();
    click(canvas.mapToWindow(Point{left - 2, 10}));
    require(canvas.selection().empty(), "gap is not a control");
    click(canvas.mapToWindow(Point{left + 2, 10}));
    require(canvas.selection() == NodePath{1}, "inside adjacent edge");
} else {
    auto actions = NodePath{0, 2};
    auto start = NodePath{0, 2, 0}, stop = NodePath{0, 2, 1};
    pick(start);
    drag(point(start), point(stop, 0.95f));
    require(nameOf(stop) == "start", "flow order");
    undo.clicked.emit();
    require(current_text() == before && !designer.canUndo(), "flow undo");
    auto treePoint = [&](int index, float f) {
        auto r = outline.itemRect(index);
        return outline.mapToWindow(Point{60, r.y + r.height * f});
    };
    object_filter.setText("button");
    render();
    drag(treePoint(0, 0.5f), treePoint(1, 0.9f));
    require(nameOf({0, 1, 4}) == "hidden", "outline drag after");
    undo.clicked.emit();
    object_filter.setText("");
    canvas.selectPath(actions);
    outline.setFocus();
    window.dispatchKeyPress(K::Space);
    require(std::ranges::find(outline_paths, start) == outline_paths.end(), "collapse");
    window.dispatchKeyPress(K::Space);
    require(std::ranges::find(outline_paths, start) != outline_paths.end(), "expand");
    window.dispatchKeyPress(K::Up, ctrl);
    require(nameOf({0, 1}) == "actions", "keyboard order");
    undo.clicked.emit();
    require(!canvas.move({0}, {0, 1}, -1) && current_text() == before, "reject cycle");
    canvas.selectPath(start);
    require(canvas.move(start, {1}, 1) && nameOf({1, 1}) == "start", "insert into footer");
    require(designer.nodeAt(NodePath{1, 1})->attribute("onClick") == "test.start", "preserve command");
    const auto moved = current_text();
    undo.clicked.emit();
    require(current_text() == before && canvas.selection() == start && !designer.canUndo(), "undo reparent");
    redo.clicked.emit();
    require(current_text() == moved && canvas.selection() == NodePath{1, 1}, "redo reparent");
    undo.clicked.emit();
    simulation.setCurrentIndex(1);
    float narrow = canvas.surface().at({0, 2, 3}).local.y;
    simulation.setCurrentIndex(2);
    require(canvas.surface().at({0, 2, 3}).local.y < narrow && current_text() == before, "wrap without edit");
    simulation.setCurrentIndex(0);
    canvas.clearSelection();
    click(canvas.mapToWindow(Point{495 * canvas.zoom(), 620 * canvas.zoom()}));
    require(canvas.selection().empty(), "clipped hit");
    auto last = point({1, 1});
    pick({1, 1});
    auto corner = point({1, 1}, 1, 1);
    drag(corner, {corner.x + 10, corner.y + 5});
    require(canvas.surface().at({1, 1}).local.width > 180, "resize handle");
    undo.clicked.emit();
    require(current_text() == before && !designer.canUndo(), "resize undo");
    drag(last, {last.x + 18, last.y + 9});
    require(current_text() != before, "absolute drop");
    undo.clicked.emit();
    require(current_text() == before && !designer.canUndo(), "undo absolute move");
    pick({1, 0});
    window.dispatchMousePress(point({1, 1}), aurora::MouseButton::Left, ctrl);
    window.dispatchMouseRelease(point({1, 1}), aurora::MouseButton::Left, ctrl);
    align_left.clicked.emit();
    require(canvas.selections().size() == 2 && canvas.surface().at({1, 1}).local.x == 4, "align group");
    undo.clicked.emit();
    require(current_text() == before && !designer.canUndo(), "undo group alignment");
}
require(current_text() == before && !files.anyDirty(), "round trip dirty");
std::printf("Interactions passed %s\n", form_path.filename().string().c_str());
