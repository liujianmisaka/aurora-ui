module aurora.ui;

import std;

namespace aurora {
namespace {
using Kind = UiAttributeKind;

template<class T>
auto makePanel(const UiNode& node) {
    auto panel = std::make_unique<T>();
    if constexpr (std::same_as<T, GroupBox>) panel->setTitle(node.attribute("title"));
    const auto layout = node.attribute("layout", "absolute");
    const float spacing = std::stof(node.attribute("spacing", "8"));
    if (layout == "grid")
        panel->template setLayout<GridLayout>(std::stoi(node.attribute("columns", "2")), spacing);
    else if (layout == "flow")
        panel->template setLayout<FlowLayout>(spacing);
    else if (layout != "absolute")
        panel->template setLayout<BoxLayout>(
            layout == "horizontal" ? Orientation::Horizontal : Orientation::Vertical, spacing);
    return panel;
}

template<class T>
auto makeList(const UiNode& node) {
    auto list = std::make_unique<T>();
    auto items = node.attribute("items");
    for (auto part : items | std::views::split('|')) list->addItem(std::string(part.begin(), part.end()));
    if (node.has("current")) list->setCurrentIndex(std::stoi(node.attribute("current")));
    return list;
}
}  // namespace

void UiRegistry::installControls() {
    const Attributes layout{{"layout", Kind::Layout}, {"columns", Kind::Columns}, {"spacing", Kind::Spacing}};
    registerType("panel", layout, makePanel<Panel>).value();
    registerType("groupbox", layout, makePanel<GroupBox>).value();
    const Attributes list{{"items", Kind::Text}, {"current", Kind::Index}};
    registerType("combobox", list, makeList<ComboBox>).value();
    registerType("listbox", list, makeList<ListBox>).value();
    registerType("statusbar", {{"text", Kind::Text}}, [](const UiNode& n) {
        auto bar = std::make_unique<StatusBar>();
        bar->setText(n.attribute("text"));
        return bar;
    }).value();
    registerType("wizard", {{"items", Kind::Text}}, [](const UiNode& n) {
        auto wizard = std::make_unique<Wizard>();
        std::vector<WizardPage> pages;
        auto items = n.attribute("items");
        for (auto p : items | std::views::split('|')) pages.push_back({std::string(p.begin(), p.end()), {}});
        wizard->setPages(std::move(pages));
        return wizard;
    }).value();
    registerType("toast", {{"text", Kind::Text}}, [](const UiNode& n) {
        auto toast = std::make_unique<Toast>(n.attribute("text"));
        toast->setTitle(n.attribute("title"));
        return toast;
    }).value();
    registerType("notification", {{"text", Kind::Text}}, [](const UiNode& n) {
        auto alert = std::make_unique<Notification>();
        alert->setTitle(n.attribute("title"));
        alert->setMessage(n.attribute("text"));
        return alert;
    }).value();
    registerType("richtexteditor", {{"text", Kind::Text}}, [](const UiNode& n) {
        auto editor = std::make_unique<RichTextEditor>();
        editor->setRuns({TextRun{.text = n.attribute("text")}});
        return editor;
    }).value();
    registerType("radiobutton", {{"text", Kind::Text}, {"checked", Kind::Boolean}}, [](const UiNode& n) {
        auto radio = std::make_unique<RadioButton>(n.attribute("text"));
        radio->setChecked(n.attribute("checked") == "true");
        return radio;
    }).value();
    registerType("tableview", {{"editable", Kind::Boolean}, {"sorting", Kind::Boolean},
                                {"multi", Kind::Boolean}}, [](const UiNode& n) {
        auto table = std::make_unique<TableView>();
        if (n.has("editable")) table->setEditable(n.attribute("editable") == "true");
        if (n.has("sorting")) table->setSortingEnabled(n.attribute("sorting") == "true");
        if (n.has("multi")) table->setMultiSelect(n.attribute("multi") == "true");
        return table;
    }).value();
    registerType("treeview", {{"editable", Kind::Boolean}}, [](const UiNode& n) {
        auto tree = std::make_unique<TreeView>();
        if (n.has("editable")) tree->setEditable(n.attribute("editable") == "true");
        return tree;
    }).value();
    registerType("scrollbar", {{"max", Kind::Number}, {"value", Kind::Number}}, [](const UiNode& n) {
        auto bar = std::make_unique<ScrollBar>();
        bar->setRange(std::stof(n.attribute("max", "100")));
        bar->setValue(std::stof(n.attribute("value", "0")));
        return bar;
    }).value();
    registerType<ColorPickerButton>("colorpickerbutton").value();
    registerType<DatePicker>("datepicker").value();
    registerType<DateRangePicker>("daterangepicker").value();
    registerType<DockContainer>("dockcontainer").value();
    registerType<DocumentHost>("documenthost").value();
    registerType<DocumentView>("documentview").value();
    registerType<DocumentWorkspace>("documentworkspace").value();
    registerType<ImageView>("imageview").value();
    registerType<MenuBar>("menubar").value();
    registerType<PropertyGrid>("propertygrid").value();
    registerType<Ribbon>("ribbon").value();
    registerType<ScrollView>("scrollview").value();
    registerType<Separator>("separator").value();
    registerType<Spacer>("spacer").value();
    registerType<TabView>("tabview").value();
    registerType<ToolBar>("toolbar").value();
}
}  // namespace aurora
