module aurora.ui;

import std;

namespace aurora {
Date parseUiDate(std::string_view text);
namespace {
using Kind = UiAttributeKind;

template <class T> auto makePanel(const UiNode& node) {
    auto panel = std::make_unique<T>();
    if constexpr (std::same_as<T, GroupBox>) panel->setTitle(node.attribute("title"));
    const auto layout = node.attribute("layout", "absolute");
    const float spacing = std::stof(node.attribute("spacing", "8"));
    if (layout == "grid")
        panel->template setLayout<GridLayout>(std::stoi(node.attribute("columns", "2")), spacing);
    else if (layout == "flow")
        panel->template setLayout<FlowLayout>(spacing);
    else if (layout != "absolute")
        panel->template setLayout<BoxLayout>(layout == "horizontal" ? Orientation::Horizontal : Orientation::Vertical,
                                             spacing);
    return panel;
}

template <class T> auto makeList(const UiNode& node) {
    auto list = std::make_unique<T>();
    if constexpr (std::same_as<T, ComboBox>) {
        list->setSearchable(node.attribute("searchable") == "true");
        list->setPlaceholder(node.attribute("placeholder"));
    }
    if (node.has("choices")) {
        auto rows = parseUiRows("choices", node.attribute("choices")).value();
        for (auto& row : rows)
            list->addChoice(row[0], row[1]);
    } else {
        auto items = node.attribute("items");
        for (auto part : items | std::views::split('|'))
            list->addItem(std::string(part.begin(), part.end()));
    }
    if (node.has("current")) {
        const int index = std::stoi(node.attribute("current"));
        if (index >= list->count()) throw std::invalid_argument("current outside option range");
        list->setCurrentIndex(index);
    }
    if (node.has("value")) {
        const auto value = node.attribute("value");
        const int index = list->indexOfValue(value);
        if (!value.empty() && index < 0) throw std::invalid_argument("unknown choice value: " + value);
        list->setCurrentIndex(index);
    }
    return list;
}
} // namespace

void UiRegistry::installControls() {
    const Attributes layout{{"layout", Kind::Layout}, {"columns", Kind::Columns}, {"spacing", Kind::Spacing}};
    auto panel = layout;
    panel.insert({{"dialog", Kind::Boolean},
                  {"fields", Kind::Text},
                  {"minWidth", Kind::Number},
                  {"minHeight", Kind::Number},
                  {"acceptText", Kind::Text},
                  {"cancelText", Kind::Text},
                  {"applyText", Kind::Text}});
    registerType("panel", panel, makePanel<Panel>).value();
    registerType("groupbox", layout, makePanel<GroupBox>).value();
    const Attributes list{
        {"items", Kind::Text}, {"current", Kind::Index}, {"choices", Kind::Text}, {"value", Kind::Text}};
    auto combo = list;
    combo.emplace("searchable", Kind::Boolean);
    combo.emplace("placeholder", Kind::Text);
    registerType("combobox", combo, makeList<ComboBox>).value();
    registerType("listbox", list, makeList<ListBox>).value();
    registerType("statusbar", {{"text", Kind::Text}, {"rightText", Kind::Text}}, [](const UiNode& n) {
        auto bar = std::make_unique<StatusBar>();
        bar->setText(n.attribute("text"));
        bar->setRightText(n.attribute("rightText"));
        return bar;
    }).value();
    registerType("wizard", {{"items", Kind::Text}}, [](const UiNode& n) {
        auto wizard = std::make_unique<Wizard>();
        std::vector<WizardPage> pages;
        auto items = n.attribute("items");
        for (auto p : items | std::views::split('|'))
            pages.push_back({std::string(p.begin(), p.end()), {}});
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
    registerType("radiobutton", {{"text", Kind::Text}, {"checked", Kind::Boolean}, {"group", Kind::Text}},
                 [](const UiNode& n) {
                     auto radio = std::make_unique<RadioButton>(n.attribute("text"));
                     radio->setGroup(n.attribute("group"));
                     radio->setChecked(n.attribute("checked") == "true");
                     return radio;
                 })
        .value();
    registerType("tableview",
                 {{"editable", Kind::Boolean},
                  {"sorting", Kind::Boolean},
                  {"multi", Kind::Boolean},
                  {"reorder", Kind::Boolean},
                  {"columnsSpec", Kind::Text},
                  {"sampleRows", Kind::Text}},
                 [](const UiNode& n) {
                     auto table = std::make_unique<TableView>();
                     if (n.has("editable")) table->setEditable(n.attribute("editable") == "true");
                     if (n.has("sorting")) table->setSortingEnabled(n.attribute("sorting") == "true");
                     if (n.has("reorder")) table->setColumnReorderEnabled(n.attribute("reorder") == "true");
                     if (n.has("multi")) table->setMultiSelect(n.attribute("multi") == "true");
                     return table;
                 })
        .value();
    registerType("treeview", {{"checkable", Kind::Boolean}, {"checkedNodes", Kind::Text},
                              {"disabledNodes", Kind::Text}, {"editable", Kind::Boolean}, {"nodes", Kind::Text}}, [](const UiNode& n) {
        auto tree = std::make_unique<TreeView>();
        if (n.has("editable")) tree->setEditable(n.attribute("editable") == "true");
        tree->setCheckable(n.attribute("checkable") == "true");
        auto paths = n.attribute("nodes");
        std::map<std::string, TreeNode*> nodes;
        for (auto path : paths | std::views::split('|')) {
            TreeNode* parent = &tree->root();
            std::string id;
            for (auto part : path | std::views::split('/')) {
                std::string name(part.begin(), part.end());
                if (name.empty()) throw std::invalid_argument("empty tree node");
                if (!id.empty()) id += "/";
                id += name;
                auto& current = nodes[id];
                parent->setExpanded(true);
                if (!current) current = tree->isCheckable() ? tree->insertNode(*parent, id, name)
                                                            : &parent->addChild(name);
                parent = current;
            }
        }
        for (auto key : {"disabledNodes", "checkedNodes"}) {
            auto pathsToApply = n.attribute(key);
            for (auto path : pathsToApply | std::views::split('|')) {
                auto* node = tree->findNode(std::string(path.begin(), path.end()));
                if (!node) throw std::invalid_argument("unknown tree path");
                if (key == std::string_view("disabledNodes")) tree->setNodeEnabled(*node, false);
                else tree->setChecked(*node, true);
            }
        }
        return tree;
    }).value();
    registerType("scrollbar", {{"max", Kind::Number}, {"value", Kind::Number}, {"page", Kind::Number}},
                 [](const UiNode& n) {
                     auto bar = std::make_unique<ScrollBar>();
                     if (n.has("page")) bar->setPageSize(std::stof(n.attribute("page")));
                     bar->setRange(std::stof(n.attribute("max", "100")));
                     bar->setValue(std::stof(n.attribute("value", "0")));
                     return bar;
                 })
        .value();
    registerType<ColorPickerButton>("colorpickerbutton").value();
    registerType("datepicker", {{"date", Kind::Text}}, [](const UiNode& n) {
        auto picker = std::make_unique<DatePicker>();
        if (n.has("date")) picker->setDate(parseUiDate(n.attribute("date")));
        return picker;
    }).value();
    registerType("daterangepicker", {{"start", Kind::Text}, {"end", Kind::Text}}, [](const UiNode& n) {
        auto picker = std::make_unique<DateRangePicker>();
        if (n.has("start")) picker->setStartDate(parseUiDate(n.attribute("start")));
        if (n.has("end")) picker->setEndDate(parseUiDate(n.attribute("end")));
        return picker;
    }).value();
    registerType<DockContainer>("dockcontainer").value();
    registerType<DocumentHost>("documenthost").value();
    registerType<DocumentView>("documentview").value();
    registerType<DocumentWorkspace>("documentworkspace").value();
    registerType("imageview", {{"stretchImage", Kind::Boolean}}, [](const UiNode& n) {
        auto view = std::make_unique<ImageView>();
        if (n.has("stretchImage")) view->setStretch(n.attribute("stretchImage") == "true");
        return view;
    }).value();
    registerType("menubar", {{"menus", Kind::Text}}, [](const UiNode&) { return std::make_unique<MenuBar>(); }).value();
    registerType<PropertyGrid>("propertygrid").value();
    registerType<Ribbon>("ribbon").value();
    registerType<ScrollView>("scrollview").value();
    registerType<Separator>("separator").value();
    registerType<Spacer>("spacer").value();
    registerType("tabview", {{"current", Kind::Index}}, [](const UiNode&) {
        return std::make_unique<TabView>();
    }).value();
    registerType("toolbar", {{"actions", Kind::Text}}, [](const UiNode&) {
        return std::make_unique<ToolBar>();
    }).value();
}
} // namespace aurora
