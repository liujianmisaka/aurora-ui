if (!canvas.surface().error.empty() || std::filesystem::exists(managerOutput))
    return 101;
auto locate = [&](std::string_view name) -> NodePath {
    for (const auto& path : outline_paths)
        if (designer.nodeAt(path)->attribute("name") == name)
            return path;
    throw std::runtime_error("Missing authored control: " + std::string(name));
};
auto editProperty = [&](std::string_view name, std::string key, std::string value) {
    auto path = locate(name);
    canvas.selectPath(path);
    auto before = current_text();
    canvas.edit(path, [&](auto& draft) { return draft.setAttribute(path, key, value); });
    auto after = current_text();
    undo.clicked.emit();
    if (before != current_text())
        throw std::runtime_error("Undo failed");
    redo.clicked.emit();
    if (after != current_text() || after == before)
        throw std::runtime_error("Redo failed");
};
auto name = designer.resource().root().attribute("name");
if (name == "shell") {
    editProperty("shell", "title", "Production devices");
    editProperty("navigation", "dockSize", "248");
    auto path = locate("devices");
    canvas.selectPath(path);
    canvas.edit(path, [&](auto& draft) -> aurora::Status {
        auto cols = draft.nodeAt(path)->attribute("columnsSpec");
        auto sample = aurora::parseUiRows("sampleRows", draft.nodeAt(path)->attribute("sampleRows")).value();
        for (auto& row : sample)
            row.push_back("Simulated");
        if (auto ok = draft.setAttribute(path, "sampleRows", aurora::serializeUiRows(sample)); !ok)
            return ok;
        return draft.setAttribute(path, "columnsSpec", cols + "|notes;Notes;110;left;false;true");
    });
    if (!designer.nodeAt(path)->attribute("columnsSpec").contains("notes;Notes"))
        return 102;
    auto actions = designer.nodeAt(locate("tools"))->attribute("actions");
    editProperty("tools", "actions", actions + "|About;about;;?;Product information");
} else if (name == "details") {
    editProperty("endpoint", "width", "426");
    editProperty("details", "height", "492");
    canvas.edit({}, [](auto& draft) {
        return draft.addChild({}, aurora::UiNode{"textbox",
                                                 {{"name", "temporaryTag"},
                                                  {"placeholder", "Optional draft tag"},
                                                  {"x", "12"},
                                                  {"y", "440"},
                                                  {"width", "310"},
                                                  {"height", "32"}},
                                                 {}});
    });
    (void)locate("temporaryTag");
} else if (name == "preferences") {
    editProperty("thresholdGauge", "warning", "80");
} else
    return 103;
if (!canvas.surface().error.empty())
    throw std::runtime_error(canvas.surface().error);
if (!designer.save(managerOutput))
    return 104;
auto checkSaved = aurora::UiResource::load(managerOutput);
if (!checkSaved || aurora::UiResource::serialize(checkSaved->root()) != current_text())
    return 105;
std::puts("Manager form edited, undo/redo checked, saved and reopened");
return 0;
