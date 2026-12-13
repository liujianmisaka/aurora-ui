// Drive the real outline, palette, property grid, undo stack and preview handlers.
std::filesystem::create_directories(exercise);
const auto select = [&](std::string_view name) {
    for (std::size_t i = 0; i < outline_paths.size(); ++i) {
        if (designer.nodeAt(outline_paths[i])->attribute("name") != name) continue;
        outline.setCurrentIndex(static_cast<int>(i));
        return true;
    }
    return false;
};
auto snapshot = [&](std::string_view file) {
    return window.saveScreenshot(exercise / file).has_value();
};
if (!snapshot("before.png")) return 30;
auto click = [&](aurora::Point position) {
    window.dispatchMousePress(position);
    window.dispatchMouseRelease(position);
};
canvas.clearSelection();
click({310,70});
click({44,154});
if (canvas.selection().empty()) return 47;
if (!properties.setValue("name","thresholdPanel") ||
    !properties.setValue("width","380") || !properties.setValue("height","92")) return 31;
layouts.setCurrentIndex(2);
apply_layout.clicked.emit();
click({70,32});
click({50,160});
if (canvas.selection().size() != 2) return 32;
canvas.copySelected();
canvas.pasteClipboard();
if (canvas.selection().size() != 2 || canvas.selection().back() != 1) return 33;
undo.clicked.emit();
undo.clicked.emit();
for (auto name : {"reading","editor"}) {
    if (!select(name)) return 34;
    const auto before = current_text();
    click({842,32});
    if (!select("thresholdPanel")) return 35;
    if (canvas.selection().size() != 2) return 36;
    const auto after = current_text();
    undo.clicked.emit();
    if (current_text() != before) return 37;
    redo.clicked.emit();
    if (current_text() != after) return 38;
}
if (!select("heading") || !properties.setValue("text","Device threshold (%)")) return 39;
if (!snapshot("design.png")) return 40;
auto output = exercise / "form.aurora.ui";
if (!designer.save(output)) return 41;
auto reopened = aurora::UiResource::load(output);
if (!reopened) return 42;
const auto& nested = reopened->root().children.back();
if (nested.children.size() != 2 || nested.attribute("layout") != "vertical" ||
    nested.children[0].attribute("percent") != "${percent}" ||
    nested.children[1].attribute("text") != "@{percent}") return 43;
designer = aurora::UiDesigner(std::move(*reopened),registry);
canvas.clearSelection();
canvas.documentChanged.emit();
click({680,32});
if (!canvas.isRunMode() || !snapshot("preview.png")) return 44;
auto& live = *canvas.children().back();
auto* action = dynamic_cast<aurora::Button*>(live.findByName("saveButton"));
if (!action) return 45;
action->clicked.emit();
if (status.text() != "Event saveSettings") return 46;
std::printf("%s",aurora::inspectWidgetTree(live).c_str());
return 0;
