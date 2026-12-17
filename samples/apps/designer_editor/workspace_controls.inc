aurora::UiDesigner designer(std::move(resource), registry);
FormFiles files(designer);
files.tabs.emplace_back(form_path, form_path.filename().string(), std::move(original), designer);
auto current_text = [&] { return aurora::UiResource::serialize(designer.resource().root()); };
aurora::Application application("Aurora UI Designer");
DesignerWindow window({.title = "Aurora UI Designer",
                       .size = workspace,
                       .minimumSize = {760, 520},
                       .resizable = true,
                       .centered = true});
auto area = std::make_unique<WorkArea>();
auto& root = *area;
window.setContent(std::move(area));
auto& viewport = root.emplaceChild<aurora::ScrollView>();
auto surface = std::make_unique<DesignerCanvas>(designer, viewport);
auto& canvas = *surface;
viewport.setContent(std::move(surface));
auto& status = root.emplaceChild<aurora::Label>("Ready");
auto& outline = root.emplaceChild<Outline>();
auto& property_scroll = root.emplaceChild<aurora::ScrollView>();
auto grid = std::make_unique<aurora::PropertyGrid>();
auto& properties = *grid;
property_scroll.setContent(std::move(grid));
auto button = [&](std::string label) -> aurora::Button& {
    return root.emplaceChild<aurora::Button>(std::move(label));
};
auto input = [&](const char* hint) -> aurora::TextBox& {
    auto& box = root.emplaceChild<aurora::TextBox>();
    box.setPlaceholder(hint);
    return box;
};
auto combo = [&](std::vector<std::string> items) -> aurora::ComboBox& {
    auto& box = root.emplaceChild<aurora::ComboBox>();
    for (auto& label : items)
        box.addItem(std::move(label));
    if (!items.empty())
        box.setCurrentIndex(0);
    return box;
};
auto palette = [&](std::string name, std::string type) -> PaletteButton& {
    auto& tool = root.emplaceChild<PaletteButton>(std::move(name), type);
    tool.dropped = [&](std::string kind, Point pos) { canvas.placeAtWindow(pos, kind); };
    tool.clicked.connect([&, type] {
        canvas.beginPlacement(type);
        status.setText("Click to place " + type + " · Esc to cancel");
    });
    return tool;
};
auto& projectButton=button("Project...");
auto& arrangeButton=button("Arrange...");
auto& new_document = button("New");
auto& open_document = button("Open");
auto& save = button("Save");
auto& save_as = button("Save As");
auto& save_all = button("Save All");
auto& reload = button("Reload");
auto& undo = button("Undo");
auto& redo = button("Redo");
auto& preview = button("Preview");
auto& run_toggle = button("Run View");
auto& documents_combo = combo({});
auto& add_label = palette("Label", "label");
auto& add_button = palette("Button", "button");
auto& add_text = palette("Text", "textbox");
auto& add_check = palette("Check", "checkbox");
auto& add_panel = palette("Panel", "panel");
auto& catalog = combo(registry->nodeTypes());
const auto types = registry->nodeTypes();
auto initial = std::ranges::find(types, "groupbox");
if (initial != types.end())
    catalog.setCurrentIndex(static_cast<int>(initial - types.begin()));
auto& browse = button("Tools...");
auto& place = root.emplaceChild<PaletteButton>("Place", "");
place.dropped = [&](std::string, Point pos) { canvas.placeAtWindow(pos, catalog.currentText()); };
auto& layouts = combo({"absolute", "horizontal", "vertical", "flow", "grid"});
auto& apply_layout = button("Set layout");
auto& duplicate = button("Copy +");
auto& remove = button("Delete");
auto& align_left = button("Left");
auto& align_top = button("Top");
auto& align_center = button("Center");
auto& move_up = button("Up");
auto& move_down = button("Down");
auto& move_into = button("Move into...");
auto& object_filter = input("Find object or type");
auto& property_filter = input("Filter properties");
auto& reset_property = button("Reset");
auto& issue = button("Issues");
auto& key_edit = input("Property");
auto& value_edit = input("Literal or binding");
auto& set_attribute = button("Apply");
auto& suggestions = combo({});
auto& collection = button("Items...");
auto& use_suggestion = button("Use");
auto& bindings_edit = input("key=value");
auto& zoom = combo({"100%", "Fit", "50%", "150%", "200%"});
auto& simulation = combo({"Form size", "440 x 300", "720 x 460"});
auto& apply_size = button("Set size");
auto& dimensions = root.emplaceChild<aurora::Label>("");
// Tight padding keeps toolbar labels readable at the minimum supported width.
for (auto* item : root.children()) {
    if (dynamic_cast<aurora::Button*>(item) || dynamic_cast<aurora::ComboBox*>(item)) {
        aurora::StyleProperties compact;
        compact.padding = aurora::Insets::symmetric(3, 0);
        compact.font = aurora::Font("Segoe UI", 12);
        item->setStyle(std::move(compact));
    }
}
run_toggle.setVariant(aurora::ButtonVariant::Primary);
save.setVariant(aurora::ButtonVariant::Primary);
root.arrange = [&](Size size) {
    const float w = size.width - 20, h = size.height;
    const float side = std::clamp(size.width * 0.32f, 332.0f, 440.0f);
    const float main = w - side - 10, right = main + 20, tree = std::floor((h - 220) * 0.38f);
    row(10, 8, w,
        {{&new_document, 49.0f},
         {&open_document, 53.0f},
         {&save, 52.0f},
         {&save_as, 67.0f},
         {&save_all, 68.0f},
         {&reload, 63.0f},
         {&undo, 53.0f},
         {&redo, 53.0f},
         {&documents_combo, 121.0f},
         {&preview, 73.0f},
         {&run_toggle, 95.0f}});
    row(10, 45, w,
        {{&add_label, 59.0f},
         {&add_button, 66.0f},
         {&add_text, 56.0f},
         {&add_check, 62.0f},
         {&add_panel, 60.0f},
         {&catalog, 110.0f},
         {&browse, 70.0f},
         {&place, 58.0f},
         {&layouts, 113.0f},
         {&apply_layout, 91.0f},
         {&dimensions, 105.0f}});
    viewport.setGeometry({10, 84, main, h - 192});
    row(10, h - 100, main,
        {{&duplicate, 82.0f},
         {&remove, 63.0f},
         {&align_left, 45.0f},
         {&align_top, 44.0f},
         {&align_center, 65.0f},
         {&move_up, 39.0f},
         {&move_down, 57.0f}});
    row(10, h - 64, main,
        {{&zoom, 99.0f}, {&simulation, 135.0f}, {&apply_size, 66.0f}, {&bindings_edit, 113.0f}});
    row(right, 84, side, {{&object_filter, 202.0f}, {&move_into, 114.0f}});
    outline.setGeometry({right, 119, side, tree});
    row(right, 125 + tree, side, {{&property_filter, 160.0f}, {&reset_property, 69.0f}, {&issue, 76.0f}});
    property_scroll.setGeometry({right, 160 + tree, side, h - 264 - tree});
    row(right, h - 100, side, {{&key_edit, 97.0f}, {&value_edit, 150.0f}, {&set_attribute, 67.0f}});
    row(right, h - 64, side, {{&suggestions, 177.0f}, {&use_suggestion, 52.0f}, {&collection, 85.0f}});
    status.setGeometry({10, h - 31, w-274, 28});
    projectButton.setGeometry({w-252,h-31,152,28});
    arrangeButton.setGeometry({w-92,h-31,102,28});
    viewport.invalidateLayout();
};
root.arrange(workspace);
canvas.message.connect([&](const std::string& msg) { status.setText(msg); });

auto bindings = previewData(form_path);
canvas.setBindings(bindings);
bool syncing = false, switching = false;
std::optional<NodePath> moving;
std::vector<NodePath> outline_paths;
std::set<NodePath> collapsed;
auto updateTitle = [&] {
    switching = true;
    documents_combo.clearItems();
    for (int i = 0; i < static_cast<int>(files.tabs.size()); ++i)
        documents_combo.addItem(files.tabs[i].title + (files.tabs[i].dirty(files.at(i)) ? " *" : ""));
    documents_combo.setCurrentIndex(files.current);
    window.setTitle(documents_combo.currentText() + " — Aurora UI Designer");
    switching = false;
};
