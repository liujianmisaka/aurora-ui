module manager.workspace;
import std;
import aurora.core;
import aurora.ui;
import device.app;
import manager.domain;
import manager.directory;

namespace manager {
namespace {
struct Guard {
    bool& flag;
    explicit Guard(bool& f) : flag(f) { flag = true; }
    ~Guard() { flag = false; }
};
} // namespace
Workspace::Workspace(Store storage, bool ephemeral)
    : store(std::move(storage)), transient(ephemeral), catalog(transient ? demo() : store.load()),
      prefs(transient ? Settings{} : store.preferences()),
      window({.title = "Aurora Device Manager", .size = {1120, 740}, .minimumSize = {1000, 660}}) {
    savedCatalog = !transient && fs::exists(store.folder / "devices.json");
    auto dir = device::appDirectory() / "resources";
    device::registerLibrary(registry, dir).value();
    std::ifstream index(dir / "aurora.resources");
    require(bool(index), "Missing resources/aurora.resources");
    for (string entry; std::getline(index, entry);) {
        if (!entry.starts_with("forms/"))
            continue;
        auto leaf = fs::path(entry).filename().string();
        require(entry == "forms/" + leaf && leaf.ends_with(".aurora.ui"), "Invalid form in resource index");
        constexpr std::string_view suffix = ".aurora.ui";
        auto name = leaf.substr(0, leaf.size() - suffix.size());
        auto loaded = ui::UiResource::load(dir / (string(name) + ".aurora.ui"));
        if (!loaded)
            throw std::runtime_error(string(name) + ": " + loaded.error().message);
        require(forms.emplace(name, std::move(*loaded)).second, "Duplicate form: " + name);
    }
    require(index.eof() && forms.contains("main"), "Invalid resource index or missing main form");
    fields = std::make_shared<ui::UiBindingContext>(Row{{"summary", ""},
                                                        {"message", "Simulation only"},
                                                        {"search", ""},
                                                        {"filterBy", "all"},
                                                        {"type", "all"},
                                                        {"stateFilter", "all"},
                                                        {"state", "offline"},
                                                        {"load", "0"},
                                                        {"history", ""},
                                                        {"headline", ""},
                                                        {"endpoint", ""},
                                                        {"notes", ""},
                                                        {"location", ""},
                                                        {"sample", ""}});
    router->setApplication(commands);
    auto& root = forms.at("main").root();
    window.setTitle(root.attribute("title"));
    auto content = registry.buildLive(root, fields, router);
    if (!content)
        throw std::runtime_error(content.error().message);
    window.setContent(std::move(*content));
    window.setCommandRouter(router);
    auto& keys = model->keys;
    if (std::ranges::any_of(table().columnSpecs(), [](const auto& spec) { return spec.key == "notes"; })) {
        keys.push_back("notes");
    }
    auto mapped = table().setMappedModel(model, keys);
    if (!mapped)
        throw std::runtime_error(mapped.error().message);
    table().prepareColumnFilters().value();
    auto selection = table().selectionModel();
    selection->retainHiddenKeys([this](std::string_view key) {
        return catalog.device(string(key)) != nullptr;
    });
    nav().setSelectionModel(selection, "d:");
    selectionLink = selection->selectionChanged.connect([this] {
        if (!syncing) details();
    });
    model->writeThreshold = [this](string id, string value) {
        try {
            auto* d = catalog.device(id);
            require(d && d->enabled, "This device is disabled");
            auto next = catalog.withThresholds({id}, number(value, 1, 100));
            commit(std::move(next), id, group, true);
            return true;
        } catch (const std::exception& e) {
            message(e.what());
            return false;
        }
    };
    table().setCellEditorFactory([this](const ui::TableView::CellEditorContext& edit) -> std::unique_ptr<ui::Widget> {
        if (edit.column != model->column("threshold")) return {};
        auto box = std::make_unique<ui::TextBox>(edit.value);
        box->setName("Alarm threshold");
        box->setNumericInput(ui::NumericInput{1, 100, true, true, "%"}).value();
        box->selectRange(0, static_cast<int>(edit.value.size()));
        box->submitted.connect([input=box.get(), commit=edit.commit] { commit(input->text()); });
        return box;
    });
    nav().root().setText("All devices");
    nav().root().setExpanded(true);
    nav().setMinimumSize({174, 100});
    table().setMinimumSize({700, 162});
    get<ui::DockContainer>("right").setMinimumSize({704, 430});
    get<ui::TabView>("details").setMinimumSize({690, 204});
    get<ui::Panel>("filters").setMinimumSize({690, 60});
    get<ui::TreeView>("navigation").setRowHeight(31);
    connect();
    refresh(true);
    if (!transient && prefs.restore && fs::exists(store.folder / "layout.json"))
        restore();
    window.beforeClose = [this] {
        clock.stop();
        saveLayout();
    };
}
void Workspace::show() {
    window.show();
    configureTimer();
}
void Workspace::message(const string& text) {
    set("message", text);
    history = text + "\n" + history;
    if (history.size() > 4096) {
        auto end = history.rfind('\n', 4096);
        history.resize(end == string::npos ? 0 : end);
    }
    set("history", history);
    if (!transient)
        store.log(text);
}
void Workspace::details() {
    const auto* d = catalog.device(selected);
    set("headline", d ? d->name + "   /   " + d->type : "Select a device to see details");
    set("endpoint", d ? d->protocol + "     " + d->address + " : " + d->port : "");
    set("notes", d ? d->notes : "");
    set("location", d ? (d->group.empty() ? "Ungrouped" : catalog.path(d->group)) : "");
    get<device::StatusIndicator>("indicator").setVisible(d != nullptr);
    set("state", d ? state(*d, tick, d->alarmLimit(prefs.threshold)) : "offline");
    set("load", d ? std::to_string(load(*d, tick)) : "0");
    set("sample",
        d ? "Simulated load   /   alarm at " + std::to_string(d->alarmLimit(prefs.threshold)) + (d->threshold ? "% (device)" : "% (default)") : "Select a device");
    int online = 0, alarm = 0;
    for (auto& v : catalog.devices) {
        auto status = state(v, tick, v.alarmLimit(prefs.threshold));
        online += status == "online";
        alarm += status == "alarm";
    }
    const auto selection = table().selectionModel();
    const auto hidden = selection->hiddenKeys().size();
    set("summary", std::format("{} shown / {} total   |   {} selected ({} hidden)   |   {} online   {} alarms",
                               table().model()->rowCount(), catalog.devices.size(),
                               hidden + selection->selectedRows().size(), hidden, online, alarm));
    commands->invalidate();
}
void Workspace::refresh(bool rebuild) {
    if (syncing)
        return;
    Guard guard(syncing);
    if (rebuild)
        nav().replaceNodes(hierarchy(catalog)).value();
    model->filter(catalog, group, *fields, tick, prefs.threshold);
    for (auto key : {"name", "address"})
        table().setColumnFilter(key, fields->value("filterBy") == key ? fields->value("search") : "").value();
    int row = selected.empty() ? -1 : table().itemModel()->rowForKey(selected);
    if (row < 0)
        selected.clear();
    table().setCurrentRow(row);
    if (selected.empty()) {
        if (group.empty()) nav().setCurrentNode(&nav().root());
        else nav().selectKey("g:" + group);
    }
    details();
}
void Workspace::resetFilters() {
    Guard guard(syncing);
    set("type", "all");
    set("search", "");
    set("filterBy", "all");
    set("stateFilter", "all");
}
std::optional<std::uint64_t> Workspace::version(std::string_view key) const {
    const auto* d = catalog.device(string(key));
    if (!d || !d->enabled) return {};
    const auto it = versions.find(key);
    return it == versions.end() ? 0 : it->second;
}

void Workspace::commit(Catalog next, string focus, string scope, bool keepFilters) {
    next.validate();
    auto stamps = versions;
    std::erase_if(stamps, [&](const auto& entry) { return !next.device(entry.first); });
    for (const auto& d : next.devices) {
        auto* old = catalog.device(d.id);
        if (!old || *old != d) stamps[d.id] = revision + 1;
    }
    if (!transient) {
        // The writer replaces the whole catalog, including unselected rows.
        const auto disk = store.load();
        require(savedCatalog == fs::exists(store.folder / "devices.json") &&
                    disk.devices == catalog.devices && disk.groups == catalog.groups,
                "Catalog changed on disk. Reopen the application and refresh the preview.");
        store.save(next);
        savedCatalog = true;
    }
    ++revision;
    versions.swap(stamps);
    catalog = std::move(next);
    selected = std::move(focus);
    group = std::move(scope);
    if (!keepFilters && !selected.empty())
        resetFilters();
    refresh(true);
    message("Saved");
}
void Workspace::configureTimer() {
    clock.stop();
    if (prefs.automatic)
        clock.start(std::chrono::seconds(prefs.seconds));
}
void Workspace::connect() {
    auto action = [this](
                      string id, std::function<void()> run, std::function<bool()> enabled = [] { return true; }) {
        commands->add(
            id,
            [this, run] {
                try {
                    run();
                    return true;
                } catch (const std::exception& e) {
                    message(e.what());
                    return false;
                }
            },
            enabled);
    };
    auto device = [this] { return catalog.device(selected) != nullptr; };
    auto folder = [this] { return selected.empty() && catalog.group(group) != nullptr; };
    action("filter", [this] { refresh(); });
    action("clear", [this] {
        resetFilters();
        refresh();
    });
    action("navigate", [this] {
        if (syncing || nav().followingSelection())
            return;
        auto* node = nav().currentNode();
        auto key = node ? node->key() : "";
        selected.clear();
        group.clear();
        if (key.starts_with("d:")) {
            selected = key.substr(2);
            group = catalog.device(selected)->group;
            resetFilters();
        } else if (key.starts_with("g:"))
            group = key.substr(2);
        refresh();
    });
    action("selection", [this] {
        if (syncing)
            return;
        selected = table().model()->rowKey(table().currentRow()).value_or("");
        Guard guard(syncing);
        details();
    });
    action("activate", [this] {
        if (!selected.empty())
            dialog("device", false);
    });
    action("device.new", [this] { dialog("device", true); });
    action("device.edit", [this] { dialog("device", false); }, device);
    action("device.delete", [this] { remove(false); }, device);
    action("group.new", [this] { dialog("group", true); });
    action("group.edit", [this] { dialog("group", false); }, folder);
    action("group.delete", [this] { remove(true); }, folder);
    action("settings", [this] { dialog("settings", false); });
    auto hasHidden = [this] { return !table().selectionModel()->hiddenKeys().empty(); };
    action("discardHidden", [this] { table().selectionModel()->discardHidden(); }, hasHidden);
    action("batch", [this] { dialog("batch", false); }, [this, hasHidden] {
        return table().model()->rowCount() > 0 || hasHidden();
    });
    action("about", [this] { dialog("about", false); });
    action("refresh", [this] {
        ++tick;
        refresh();
    });
    action("resetLayout", [this] {
        table().resetColumnOrder();
        for (const auto& spec : table().columnSpecs()) {
            table().setColumnWidth(model->column(spec.key), spec.width);
        }
        window.setSize({1120, 740});
        get<ui::DockContainer>("workspace").placeDock("navigation", ui::DockSide::Left, 236);
        get<ui::DockContainer>("right").placeDock("details", ui::DockSide::Bottom, 212);
        window.centerOnScreen();
    });
    clock.timeout.connect([this] { router->execute("refresh"); });
}
void Workspace::restore() {
    try {
        auto l = store.layout();
        if (!l.columns.empty()) require(bool(table().restoreColumnState(l.columns)), "Invalid saved columns");
        int width = number(l.left, 174, 1200), height = number(l.bottom, 204, 1200);
        require(l.w >= 1000 && l.w <= 16384 && l.h >= 660 && l.h <= 16384, "Invalid window size");
        window.setSize({float(l.w), float(l.h)});
        window.setPosition({float(l.x), float(l.y)});
        window.ensureOnScreen();
        get<ui::DockContainer>("workspace").placeDock("navigation", ui::DockSide::Left, float(width));
        get<ui::DockContainer>("right").placeDock("details", ui::DockSide::Bottom, float(height));
    } catch (...) {
        message("Layout invalid. Using defaults.");
    }
}
void Workspace::saveLayout() {
    if (!prefs.restore || transient)
        return;
    auto size = window.size();
    auto p = window.position();
    if (size.width < 1000 || size.height < 660)
        return;
    try {
        store.save(Layout{int(p.x), int(p.y), int(size.width), int(size.height),
                          std::to_string(int(nav().geometry().width)),
                          std::to_string(int(get<ui::TabView>("details").geometry().height)), table().saveColumnState()});
    } catch (...) {
        store.log("Layout save failed");
    }
}
void Workspace::remove(bool folder) {
    auto next = catalog;
    auto id = selected;
    auto scope = group;
    string name;
    if (folder) {
        auto* g = catalog.group(group);
        name = g->name;
        scope = g->parent;
        next.eraseGroup(group);
    } else {
        name = catalog.device(id)->name;
        next.eraseDevice(id);
    }
    if (ui::MessageDialog::show(&window, "Confirm deletion", "Delete " + name + "?",
                                ui::MessageBoxButtons::OkCancel) == ui::DialogResult::Accepted)
        commit(std::move(next), "", scope);
}
} // namespace manager
