// Drive the real outline, palette, property grid, undo stack and preview handlers.
std::filesystem::create_directories(exercise);
const auto select = [&](std::string_view name) {
    for (std::size_t i = 0; i < outline_paths.size(); ++i) {
        if (designer.nodeAt(outline_paths[i])->attribute("name") != name)
            continue;
        outline.setCurrentIndex(static_cast<int>(i));
        return true;
    }
    return false;
};
auto snapshot = [&](std::string_view file) { return window.saveScreenshot(exercise / file).has_value(); };
if (!snapshot("before.png"))
    return 30;
auto click = [&](aurora::Point position) {
    window.dispatchMousePress(position);
    window.dispatchMouseRelease(position);
};
auto hitTool = [&](aurora::Widget& widget) {
    const auto box = widget.boundsInWindow();
    click({box.x + box.width / 2, box.y + box.height / 2});
};
canvas.clearSelection();
hitTool(add_panel);
click(canvas.mapToWindow(Point{24, 54}));
if (canvas.selection().empty())
    return 47;
if (!properties.setValue("name", "thresholdPanel") || !properties.setValue("width", "380") ||
    !properties.setValue("height", "92"))
    return 31;
layouts.setCurrentIndex(2);
apply_layout.clicked.emit();
hitTool(add_label);
click(canvas.mapToWindow(Point{30, 60}));
if (canvas.selection().size() != 2)
    return 32;
canvas.copySelected();
canvas.pasteClipboard();
if (canvas.selection().size() != 2 || canvas.selection().back() != 1)
    return 33;
undo.clicked.emit();
undo.clicked.emit();
for (auto name : {"reading", "editor"}) {
    if (!select(name))
        return 34;
    const auto before = current_text();
    hitTool(move_into);
    if (!select("thresholdPanel"))
        return 35;
    if (canvas.selection().size() != 2)
        return 36;
    const auto after = current_text();
    undo.clicked.emit();
    if (current_text() != before)
        return 37;
    redo.clicked.emit();
    if (current_text() != after)
        return 38;
}
if (!select("reading") || properties.setValue("percent", "125") ||
    designer.nodeAt(canvas.selection())->attribute("percent") != "${percent}")
    return 48;
const auto vertical = current_text();
move_down.clicked.emit();
if (designer.nodeAt(canvas.selection())->attribute("name") != "reading" || current_text() == vertical)
    return 49;
undo.clicked.emit();
if (current_text() != vertical)
    return 50;
if (!select("heading") || !properties.setValue("text", "Device threshold (%)"))
    return 39;
if (!snapshot("design.png"))
    return 40;
auto output = exercise / "form.aurora.ui";
if (!designer.save(output))
    return 41;
auto reopened = aurora::UiResource::load(output);
if (!reopened)
    return 42;
const auto& nested = reopened->root().children.back();
if (nested.children.size() != 2 || nested.attribute("layout") != "vertical" ||
    nested.children[0].attribute("percent") != "${percent}" ||
    nested.children[1].attribute("text") != "@{percent}")
    return 43;
designer = aurora::UiDesigner(std::move(*reopened), registry);
canvas.history = {};
canvas.clearSelection();
canvas.documentChanged.emit();
hitTool(run_toggle);
if (!canvas.isRunMode() || !snapshot("preview.png"))
    return 44;
auto& live = *canvas.children().back();
auto* action = dynamic_cast<aurora::Button*>(live.findByName("saveButton"));
if (!action)
    return 45;
action->clicked.emit();
if (status.text() != "Event saveSettings")
    return 46;
std::printf("%s", aurora::inspectWidgetTree(live).c_str());
return 0;
