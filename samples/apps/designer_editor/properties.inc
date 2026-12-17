// Property inputs and diagnostics share one validation and transaction path.
using Kind = aurora::UiAttributeKind;
struct Problem {
    NodePath path;
    std::string key, message;
};
std::vector<Problem> problems;
std::set<std::string> commands;
std::size_t nextProblem = 0;
auto diagnose = [&] {
    problems.clear();
    commands.clear();
    nextProblem = 0;
    auto declared = aurora::parseUiFields(designer.resource().root().attribute("fields"));
    auto walk = [&](auto&& self, const aurora::UiNode& n, NodePath path) -> void {
        const auto attrs = registry->attributes(n.type);
        for (const auto& [key, value] : n.attributes) {
            if (key == "menus" || key == "actions") {
                if (auto rows = aurora::parseUiRows(key,value))
                    for (auto& row : *rows)
                        if (!row[key=="menus"?2:1].empty()) commands.insert(row[key=="menus"?2:1]);
            }
            if (attrs.contains(key) && attrs.at(key) == Kind::Command)
                commands.insert(value);
            if (value.size() > 3 && (value.starts_with("${") || value.starts_with("@{")) &&
                value.back() == '}') {
                const auto field = value.substr(2, value.size() - 3);
                if (declared) {
                    if (auto ok = registry->checkField(*declared, n.type, key, value); !ok)
                        problems.push_back({path, key, ok.error().message});
                    else if (declared->contains(field) && bindings.contains(field)) {
                        if (auto parsed = declared->at(field).parse(bindings.at(field)); !parsed)
                            problems.push_back({path, key, field + ": " + parsed.error().message});
                    }
                }
                auto mode = registry->bindingMode(n.type,key);
                if (mode == aurora::UiBindingMode::Unknown)
                    problems.push_back({path,key,"Proxy only, binding not verified: "+key});
                if (!bindings.contains(field))
                    problems.push_back({path, key, "No example for " + field});
                else if (auto ok = registry->validateAttribute(n.type, key, bindings.at(field)); !ok)
                    problems.push_back({path, key, ok.error().message});
            }
        }
        aurora::UiNode single{n.type, n.attributes, {}};
        // The whole-form check below validates the selected tab against the actual page count.
        if (n.type == "tabview") single.children.resize(n.children.size(), aurora::UiNode{"panel", {}, {}});
        for (const auto& diag : registry->diagnostics(aurora::UiResource::serialize(single))) {
            auto pos = diag.message.find_last_of(' ');
            problems.push_back({path, diag.message.substr(pos + 1), diag.message});
        }
        for (int i = 0; i < static_cast<int>(n.children.size()); ++i) {
            path.push_back(i);
            self(self, n.children[i], path);
            path.pop_back();
        }
    };
    walk(walk, designer.resource().root(), {});
    if (auto ok = aurora::validateForm(designer.resource().root()); !ok)
        problems.push_back({{}, "", ok.error().message});
    issue.setText("Issues " + std::to_string(problems.size()));
};
auto propertyKey = [&] {
    const int i = properties.selectedIndex();
    if (i < 0 || i >= properties.propertyCount())
        return std::string{};
    auto& row = properties.properties()[i];
    return row.read_only ? std::string{} : row.key;
};
auto selectProperty = [&] {
    const auto key = propertyKey();
    key_edit.setText(key);
    value_edit.setText(properties.value(key));
    suggestions.clearItems();
    auto* n = designer.nodeAt(canvas.selection());
    if (!n)
        return;
    auto attrs = registry->attributes(n->type);
    if (attrs.contains(key) && attrs.at(key) == Kind::Command) {
        suggestions.setPlaceholder("Command ID · resolved by app");
        for (const auto& command : commands)
            suggestions.addItem(command);
    } else {
        using Mode = aurora::UiBindingMode;
        const auto mode = registry->bindingMode(n->type,key);
        suggestions.setPlaceholder(mode == Mode::Static ? "Literal only" :
                                   mode == Mode::Unknown ? "Unverified proxy" :
                                   mode == Mode::Read ? "Read only" : "Read / edit");
        if (auto* meta = registry->describe(n->type); meta && meta->properties.contains(key)) {
            const auto& spec = meta->properties.at(key);
            for (const auto& v : spec.choices) suggestions.addItem(v);
            if (!spec.description.empty()) status.setText(spec.description);
        }
        auto declared = aurora::parseUiFields(designer.resource().root().attribute("fields"));
        if (declared && !declared->empty()) {
            for (const auto& [name, spec] : *declared) {
                for (const auto& expr : {"${"+name+"}", "@{"+name+"}"}) {
                    if (registry->checkField(*declared, n->type, key, expr))
                        suggestions.addItem(expr);
                    if (expr == n->attribute(key))
                        status.setText(name + " · " + spec.description() + (spec.writable ? " · read/write" : " · read only"));
                }
            }
        } else for (const auto& [name, value] : bindings) {
            if (mode == Mode::Read || mode == Mode::WriteBack)
                suggestions.addItem("${" + name + "}");
            if (mode == Mode::WriteBack) suggestions.addItem("@{" + name + "}");
        }
    }
    const auto label = n->type=="tableview" ? "Columns" : n->type=="menubar" ? "Menus" :
        n->type=="treeview" ? "Nodes" : n->type=="toolbar" ? "Actions" : n->type=="combobox" || n->type=="listbox" ? "Options" : "";
    collection.setEnabled(canvas.isRunMode() || *label);
    collection.setText(canvas.isRunMode() ? "Data..." : *label ? label : "Items...");
    suggestions.setCurrentIndex(0);
};
auto sharedProperty = [&](const std::string& key) {
    auto paths=canvas.selections();
    if(paths.size()<2) return true;
    if(key=="name" || key=="tabIndex") return false;
    const auto first=registry->attributes(designer.nodeAt(paths[0])->type);
    if(!first.contains(key))return false;
    for(const auto& p:paths) {
        const auto other=registry->attributes(designer.nodeAt(p)->type);
        if(!other.contains(key) || other.at(key)!=first.at(key))return false;
    }
    return true;
};
auto validateEdit = [&](const std::string& key, std::string_view value) -> aurora::Status {
    auto path = canvas.selection();
    auto* n = designer.nodeAt(path);
    auto invalid = [](std::string reason) -> aurora::Status {
        return std::unexpected(aurora::Error::make(aurora::ErrorCode::InvalidArgument, std::move(reason)));
    };
    if (canvas.isRunMode())
        return invalid("Return to Design View first");
    if (!n || key.empty() || key.find_first_of(" \t\r\n=\"") != std::string::npos)
        return invalid("Choose a property");
    if (!path.empty() && (key == "x" || key == "y") && canvas.automatic(parentOf(path)))
        return invalid("Position is controlled by the parent layout");
    if (key == "name" && value != n->attribute("name")) {
        const auto exists = [&](auto&& self, const aurora::UiNode& other) -> bool {
            if (other.has("name") && other.attribute("name") == value)
                return true;
            for (const auto& child : other.children)
                if (self(self, child))
                    return true;
            return false;
        };
        if (exists(exists, designer.resource().root()))
            return invalid("Duplicate name: " + std::string(value));
    }
    if (key == "name" && value.empty())
        return invalid("Use Reset to remove a name");
    if (value.starts_with("${") || value.starts_with("@{")) {
        if (value.size() <= 3 || value.find('}') != value.size() - 1)
            return invalid("Incomplete field expression");
    }
    if(!sharedProperty(key))return invalid("Choose a shared property");
    for(const auto& p:canvas.selections())
        if(auto ok=registry->validateAttribute(designer.nodeAt(p)->type,key,value);!ok)return ok;
    return registry->validateAttribute(n->type, key, value);
};
auto refreshProperties = [&] {
    auto path = canvas.selection();
    const auto* n = designer.nodeAt(path);
    if (!n)
        return;
    syncing = true;
    const auto previous = propertyKey();
    const auto offset = property_scroll.scrollOffset();
    if (container(*registry, n)) {
        const std::array<std::string_view, 5> names = {"absolute", "horizontal", "vertical", "flow", "grid"};
        auto pos = std::ranges::find(names, n->attribute("layout", "absolute"));
        layouts.setCurrentIndex(pos == names.end() ? -1 : static_cast<int>(pos - names.begin()));
    }
    auto arranged = canvas.surface().at(path);
    auto r = arranged.local;
    dimensions.setText(
        std::format("{:.0f} × {:.0f}", canvas.formDimensions().width, canvas.formDimensions().height));
    const bool proxy = registry->isProxy(n->type);
    std::vector<aurora::PropertyEntry> rows{
        {"Selection", "Type", n->type + (proxy ? " (placeholder)" : ""), "", true},
        {"Selection", "Actual x, y, w, h",
         canvas.surface().nodes.contains(path)
             ? std::format("{:.1f}, {:.1f}, {:.1f}, {:.1f}", r.x, r.y, r.width, r.height)
             : "Unavailable",
         "", true}};
    auto attrs = registry->attributes(n->type);
    for (const auto& [k, v] : n->attributes)
        attrs.try_emplace(k, Kind::Text);
    std::map<std::string, std::string> ranges;
    if (auto schema = registry->exportSchema(n->type, 2)) {
        std::istringstream data(*schema);
        for (std::string line; std::getline(data, line);)
            if (line.starts_with("@range ")) {
                std::istringstream in(line.substr(7));
                std::string key, lo, hi;
                if (in >> key >> lo >> hi)
                    ranges[key] = lo + ".." + hi;
            }
    }
    auto selection=canvas.selections();
    if(selection.size()>1) rows[0].value=std::format("{} selected",selection.size());
    for (auto& [key, kind] : attrs) {
        if(!sharedProperty(key))continue;
        const bool layout = key == "x" || key == "y" || key == "width" || key == "height" ||
                            key == "stretch" || key == "columns" || key == "spacing" || key == "layout";
        std::string group = layout ? "Layout" : kind == Kind::Command ? "Events · trace only" : "Properties";
        const auto* meta = registry->describe(n->type);
        const auto* prop = meta && meta->properties.contains(key) ? &meta->properties.at(key) : nullptr;
        if (prop && !prop->category.empty()) group = prop->category;
        if (!matches(key, property_filter.text()) && !matches(group, property_filter.text()))
            continue;
        std::string label = key;
        if(std::ranges::any_of(selection,[&](const auto& other) {
            return designer.nodeAt(other)->attribute(key)!=n->attribute(key);
        }))label+=" · mixed";
        if (ranges.contains(key))
            label += " (" + ranges[key] + ")";
        if (!n->has(key))
            label += prop && prop->initial ? " · default" : " · unset";
        aurora::PropertyEntry entry{group, label, n->attribute(key), key};
        entry.read_only = canvas.isRunMode() ||
                          (!path.empty() && canvas.automatic(parentOf(path)) && (key == "x" || key == "y"));
        if (prop) {
            if (!n->has(key) && prop->initial) entry.value = *prop->initial;
            entry.choices = prop->choices;
        }
        if (kind == Kind::Boolean)
            entry.choices = {"true", "false"};
        if (kind == Kind::Layout)
            entry.choices = {"absolute", "horizontal", "vertical", "flow", "grid"};
        if (kind == Kind::Dock)
            entry.choices = {"left", "top", "right", "bottom", "fill"};
        if (key == "variant")
            entry.choices = {"default", "primary", "ghost", "danger"};
        properties.setValidator(key, [&, key](std::string_view v) { return validateEdit(key, v); });
        // Enter commits only a complete, valid value. Invalid drafts remain editable.
        using Editor = aurora::PropertyGrid::EditorContext;
        if (kind == Kind::Number || kind == Kind::Columns || kind == Kind::Index || kind == Kind::Spacing) {
            properties.setEditorFactory(
                key, [&, key, hint = ranges.contains(key) ? ranges[key] : "number"](const Editor& ctx) {
                    auto editor = std::make_unique<aurora::TextBox>(ctx.value);
                    auto* box = editor.get();
                    box->setPlaceholder(hint);
                    box->selectRange(0, static_cast<int>(ctx.value.size()));
                    box->textChanged.connect([&, box, key] {
                        auto valid = validateEdit(key, box->text());
                        status.setText(valid ? "Enter to apply · Esc to cancel" : valid.error().message);
                    });
                    box->submitted.connect([&, box, key, commit = ctx.commit] {
                        auto valid = validateEdit(key, box->text());
                        if (!valid) {
                            status.setText(valid.error().message);
                            return;
                        }
                        commit(box->text());
                    });
                    return editor;
                });
        } else
            properties.setEditorFactory(key, {});
        rows.push_back(std::move(entry));
    }
    std::stable_sort(rows.begin() + 2, rows.end(), [](auto& a, auto& b) { return a.category < b.category; });
    properties.setProperties(std::move(rows));
    property_scroll.invalidateLayout();
    property_scroll.setScrollOffset(previous.empty() ? Point{} : offset);
    for (int i = 0; i < properties.propertyCount(); ++i) {
        auto& entry = properties.properties()[i];
        if (!entry.read_only && (previous == entry.key || previous.empty())) {
            properties.setSelectedIndex(i);
            break;
        }
    }
    syncing = false;
    selectProperty();
};
auto submit = [&](std::string key, std::string value, bool reset = false) {
    auto path = canvas.selection();
    if (key.empty() || canvas.isRunMode())
        return;
    if(!sharedProperty(key)) {status.setText("Choose a shared property");return;}
    if (!reset && canvas.selections().size()<2 && designer.nodeAt(path)->has(key) && designer.nodeAt(path)->attribute(key) == value)
        return;
    if (!reset) {
        if (auto ok = validateEdit(key, value); !ok) {
            status.setText(ok.error().message);
            return;
        }
    }
    const auto schema = registry->attributes(designer.nodeAt(path)->type);
    const bool event = schema.contains(key) && schema.at(key) == Kind::Command;
    auto targets=canvas.selections();
    if(targets.empty())targets.push_back(path);
    const bool edited = canvas.edit(path, [&](auto& draft) -> aurora::Status {
        for(const auto& p:targets) {
            if(reset && !draft.nodeAt(p)->has(key)) continue;
            auto ok=reset ? draft.removeAttribute(p,key) : event ? draft.bindEvent(p,key,value) : draft.setAttribute(p,key,value);
            if(!ok)return ok;
        }
        return {};
    },true);
    if (!edited)
        refreshProperties();
    else if (canvas.surface().error.empty())
        status.setText(reset   ? "Reset " + key
                       : event ? "Trace " + value + " · handler resolved by app"
                               : "Updated " + key);
};
properties.selectionChanged.connect([&](int) {
    if (!syncing)
        selectProperty();
});
properties.editRejected.connect([&](const std::string& key, const std::string& why) {
    status.setText(key + " · " + why);
});
properties.valueChanged.connect([&](const std::string& key, const std::string& value) {
    if (!syncing)
        submit(key, value);
});
property_filter.textChanged.connect([&] { refreshProperties(); });
set_attribute.clicked.connect([&] { submit(key_edit.text(), value_edit.text()); });
value_edit.submitted.connect([&] { set_attribute.clicked.emit(); });
reset_property.clicked.connect([&] { submit(key_edit.text(), {}, true); });
use_suggestion.clicked.connect([&] {
    if (!suggestions.currentText().empty())
        submit(key_edit.text(), suggestions.currentText());
});
issue.clicked.connect([&] {
    if (problems.empty()) {
        status.setText("No form diagnostics");
        return;
    }
    auto problem = problems[nextProblem++ % problems.size()];
    canvas.selectPath(problem.path);
    property_filter.setText(problem.key);
    property_scroll.setScrollOffset({});
    status.setText(problem.message);
});
