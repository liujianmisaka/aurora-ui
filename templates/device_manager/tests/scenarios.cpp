module;
#include <cstdio>
module manager.workspace;
import std;
import aurora.core;
import aurora.ui;
import device.app;
import manager.domain;
import manager.directory;

namespace manager {
bool verifyRestart(Workspace& app) {
    return app.fields->value("message").starts_with("Layout invalid") && app.prefs.threshold == 1 &&
           app.catalog.devices.size() == 5 &&
           std::ranges::count_if(app.catalog.devices, [](auto& d) {
               return d.name == "P35-Verified" && d.threshold == 1;
           }) == 1;
}
int exercise(Workspace& app, bool save, const fs::path& shot) {
    auto& window = app.window;
    auto& tree = app.nav();
    auto& table = app.table();
    auto run = [&](string cmd) {
        if (!app.router->execute(cmd))
            throw std::runtime_error("Command failed: " + cmd + " " + app.fields->value("message") +
                                     " scope=" + app.group + " selected=" + app.selected);
    };
    auto modal = [&](string cmd, auto interact) {
        ui::Timer watchdog;
        watchdog.setSingleShot(true);
        watchdog.timeout.connect([&] {
            for (auto* w : ui::Application::instance()->windows())
                if (w->isModal())
                    w->reject();
        });
        watchdog.start(std::chrono::milliseconds(1800));
        bool visited = false;
        string error;
        ui::Timer timer;
        timer.setSingleShot(true);
        timer.timeout.connect([&] {
            for (auto* w : ui::Application::instance()->windows()) {
                if (!w->isModal())
                    continue;
                try {
                    interact(*w);
                    visited = true;
                } catch (const std::exception& e) {
                    error = e.what();
                    w->reject();
                }
                return;
            }
        });
        timer.start(std::chrono::milliseconds(35));
        if (cmd == "batch")
            window.dispatchKeyPress(ui::Key::B, ui::Modifier::Control);
        else
            run(cmd);
        require(visited, "Modal failed: " + cmd + " " + error);
    };
    (void)window.renderToImage();
    require(table.geometry().width > 600 && table.geometry().height > 120, "Table did not fill workspace");
    auto selection = table.selectionModel();
    auto view = table.itemModel();
    ui::ModelCheck directory(view, selection);
    table.setCurrentRow(0);
    require(app.selected == "1" && tree.currentNode()->key() == "d:1", "Table selection failed");
    if (!shot.empty())
        window.saveScreenshot(shot).value();
    app.model->sort(3, true);
    require(app.model->rowKey(table.currentRow()) == "1", "Sort lost identity");
    app.get<ui::TextBox>("search").setText("Robot");
    require(app.selected.empty() && app.model->rowCount() == 1 && !app.router->execute("device.edit"),
            "Hidden selection");
    run("clear");
    require(tree.selectKey("g:a") && app.model->rowCount() == 2, "Group filter");
    require(!app.router->execute("group.delete") && app.catalog.group("a"), "Nonempty group deleted");
    tree.setCurrentNode(&tree.root());
    table.selectRow(app.model->rowForKey("1"));
    table.selectRow(app.model->rowForKey("3"), ui::Modifier::Control);
    modal("batch", [&](ui::Window& w) {
        auto& choices = child<ui::TreeView>(w.content(), "choices");
        auto ids = choices.checkedKeys();
        require(ids.size() == 2 && std::ranges::find(ids, "d:1") != ids.end() &&
                std::ranges::find(ids, "d:3") != ids.end(), "Table multi-selection not reflected");
        choices.setFocus();
        w.dispatchKeyPress(ui::Key::Home);
        w.dispatchKeyPress(ui::Key::Space);
        w.dispatchKeyPress(ui::Key::Space);
        require(choices.checkedKeys().empty() && !child<ui::Button>(w.content(), "preview").isEnabled(),
                "Empty selection enabled preview");
        child<ui::TextBox>(w.content(), "limit").setFocus();
        w.dispatchKeyPress(ui::Key::Enter);
        require(w.isModal() && w.focusWidget() == &choices, "Accepted empty batch");
        w.dispatchKeyPress(ui::Key::Escape);
    });
    auto& filter = app.get<ui::TextBox>("search");
    auto& mode = app.get<ui::ComboBox>("filterBy");
    mode.setCurrentIndex(1);
    filter.setText("Robot");
    require(table.selectionModel() == selection && selection->hiddenKeys() == std::set<string>{"1"} &&
            selection->selectedRows().size() == 1 && app.fields->value("summary").contains("1 hidden"),
            "Filtered selection lost");
    auto links = view->changed.size();
    modal("batch", [&](ui::Window& w) {
        auto& targets = child<ui::TextArea>(w.content(), "targets");
        auto& scope = child<ui::Label>(w.content(), "scope");
        require(targets.text().contains("PLC-001 [1] (hidden)") && scope.text().contains("2 selected (1 hidden)"),
                "Hidden device missing");
        child<ui::Button>(w.content(), "dropHidden").clicked.emit();
        require(!targets.text().contains("PLC") && targets.text().contains("Robot") &&
                scope.text().contains("1 selected (0 hidden)"), "Hidden removal failed");
        w.dispatchKeyPress(ui::Key::Escape);
    });
    require(view->changed.size() == links && selection->hiddenKeys().size() == 1, "Cancelled draft leaked");
    filter.setText("absent");
    require(selection->hiddenKeys().size() == 2 && app.selected.empty(), "Empty projection");
    modal("batch", [&](ui::Window& w) {
        require(child<ui::Label>(w.content(), "scope").text().contains("2 hidden"), "All hidden blocked");
        w.dispatchKeyPress(ui::Key::Escape);
    });
    filter.setText("PLC");
    require(selection->hiddenKeys() == std::set<string>{"3"} && selection->selectedRows().size() == 1,
            "Selection did not return by key");
    run("discardHidden");
    run("clear");
    require(selection->hiddenKeys().empty() && selection->selectedRows().size() == 1, "Discard failed");
    modal("batch", [](ui::Window& w) {
        auto ids = child<ui::TreeView>(w.content(), "choices").checkedKeys();
        require(ids == std::vector<string>{"d:1"}, "Dropping hidden targets widened the batch");
        w.dispatchKeyPress(ui::Key::Escape);
    });
    selection->clear();
    require(tree.selectKey("d:3"), "Cannot select device node");
    require(app.selected == "3" && view->rowKey(table.currentRow()) == "3" &&
            app.fields->value("headline").starts_with("Robot-001"), std::format("Mismatch: selected={} group={} node={} row={} id={} title={} count={}", app.selected, app.group,
                tree.currentNode() ? tree.currentNode()->key() : "-", table.currentRow(),
                view->rowKey(table.currentRow()).value_or("-"), app.fields->value("headline"), view->rowCount()));
    tree.setCurrentNode(&tree.root());
    std::puts("PASS shared current key, visible rows, hidden selection and removal");
    modal("batch", [&](ui::Window& w) {
        auto& search = child<ui::ComboBox>(w.content(), "groupSearch");
        auto& choices = child<ui::TreeView>(w.content(), "choices");
        auto& targets = child<ui::TextArea>(w.content(), "targets");
        require(w.focusWidget() == &search && choices.checkedKeys().size() == 3 &&
                !targets.text().contains("HMI-001"), "Disabled device in initial scope");
        w.dispatchKeyPress(ui::Key::Space);
        ui::Window* popup = nullptr;
        for (auto* candidate : ui::Application::instance()->windows())
            if (candidate->content().findByName("Search choices")) popup = candidate;
        require(popup != nullptr, "Missing keyboard search");
        popup->dispatchTextInput("warehouse");
        popup->dispatchKeyPress(ui::Key::Enter);
        require(w.focusWidget() == &choices && choices.currentNode()->key() == "g:b", "Group search");
        w.dispatchKeyPress(ui::Key::Space);
        require(choices.root().checkState() == ui::TreeCheckState::Partial &&
                choices.checkedKeys().size() == 2 && !targets.text().contains("Robot-001"), "Partial group");
        w.dispatchKeyPress(ui::Key::Tab);
        require(w.focusWidget() == &child<ui::TextBox>(w.content(), "limit"), "Tab to limit");
        w.dispatchKeyPress(ui::Key::A, ui::Modifier::Control);
        w.dispatchTextInput("44");
        w.dispatchKeyPress(ui::Key::Tab);
        w.dispatchKeyPress(ui::Key::Tab);
        require(w.focusWidget() == &child<ui::Button>(w.content(), "preview"), "Tab to preview");
        w.dispatchKeyPress(ui::Key::Space);
        w.dispatchKeyRelease(ui::Key::Space);
        require(child<ui::Label>(w.content(), "result").text().contains("of 2 devices") &&
                targets.text().contains("PLC-001") && targets.text().contains("PLC-002"), "Wrong targets");
        app.model->sort(0, false);
        require(targets.text().contains("PLC-001") && targets.text().contains("PLC-002") &&
                child<ui::Label>(w.content(), "result").text().contains("of 2 devices"), "Sort invalidated preview");
        w.dispatchKeyPress(ui::Key::Tab, ui::Modifier::Shift);
        w.dispatchKeyPress(ui::Key::Tab, ui::Modifier::Shift);
        w.dispatchKeyPress(ui::Key::Enter);
    });
    require(app.catalog.device("1")->threshold == 44 && app.catalog.device("4")->threshold == 44 &&
            !app.catalog.device("2")->threshold && !app.catalog.device("3")->threshold, "Preview differed from save");
    modal("batch", [](ui::Window& w) {
        auto& inherit = child<ui::CheckBox>(w.content(), "inherit");
        inherit.setChecked(true);
        inherit.setFocus();
        w.dispatchKeyPress(ui::Key::Enter);
    });
    std::puts("PASS keyboard search, group checks, preview and exact target IDs");
    const auto original = app.catalog;
    for (int fault = 0; fault < 3; ++fault) {
        modal("batch", [&](ui::Window& w) {
            auto& box = child<ui::TextBox>(w.content(), "limit");
            box.setText("69");
            child<ui::Button>(w.content(), "preview").clicked.emit();
            require(child<ui::Label>(w.content(), "result").text().contains("69%"), "No valid preview");
            if (fault == 2) {
                app.model->notifyReset();
            } else {
                auto next = app.catalog;
                if (fault == 0) next.eraseDevice("1");
                else next.devices.front().notes = "Updated after preview";
                app.commit(std::move(next), "", "", true);
            }
            box.setFocus();
            w.dispatchKeyPress(ui::Key::Enter);
            require(w.isModal() && child<ui::Label>(w.content(), "error").text().contains("refresh the preview") &&
                    child<ui::Label>(w.content(), "result").text().empty(), "Stale submission not rejected");
            require(std::ranges::none_of(app.catalog.devices, [](auto& d) { return d.threshold.has_value(); }),
                    "Stale batch changed records");
            if (save) require(app.store.load().devices == app.catalog.devices, "Stale batch changed disk");
            w.dispatchKeyPress(ui::Key::Escape);
        });
        require(view->changed.size() == links, "Dialog subscription leaked");
        app.commit(original, "", "", true);
    }
    if (save) {
        modal("batch", [&](ui::Window& w) {
            child<ui::Button>(w.content(), "preview").clicked.emit();
            auto external = app.catalog;
            external.devices.front().notes = "Written by a second instance";
            app.store.save(external);
            child<ui::TextBox>(w.content(), "limit").setFocus();
            w.dispatchKeyPress(ui::Key::Enter);
            require(w.isModal() && child<ui::Label>(w.content(), "error").text().contains("changed on disk") &&
                    app.store.load().devices == external.devices && app.catalog.devices == original.devices,
                    "External changes overwritten");
            w.dispatchKeyPress(ui::Key::Escape);
        });
        app.store.save(original);
        std::puts("PASS competing catalog writer blocked");
    }
    require(directory.ok(), directory.error());
    std::puts("PASS sort after preview, deletion, revision change, same-ID reset and subscription cleanup");
    modal("group.new", [](ui::Window& w) {
        child<ui::TextBox>(w.content(), "editor").setText("Production");
        w.dispatchKeyPress(ui::Key::Enter);
    });
    require(app.catalog.groups.size() == 4, "Group not created");
    const string group = app.group;
    modal("group.edit", [](ui::Window& w) {
        child<ui::TextBox>(w.content(), "editor").setText("Production East");
        w.dispatchKeyPress(ui::Key::Enter);
    });
    require(app.catalog.group(group)->name == "Production East", "Group rename failed");
    for (int i = 0; i < 3; ++i) {
        modal("device.new", [&](ui::Window& w) {
            auto& name = child<ui::TextBox>(w.content(), "editor");
            name.setText("Machine-" + std::to_string(i));
            auto& e = child<device::EndpointEditor>(w.content(), "endpoint");
            e.address().setText("10.0.0." + std::to_string(i + 1));
            e.port().setText("70000");
            w.dispatchKeyPress(ui::Key::Enter);
            require(w.isModal(), "Invalid device accepted");
            e.port().setText("502");
            run("refresh");
            require(name.text() == "Machine-" + std::to_string(i), "Draft overwritten");
            w.dispatchKeyPress(ui::Key::Enter);
        });
        require(app.catalog.devices.size() == 5 + i, "Device not created");
    }
    const auto prior = app.prefs.threshold;
    modal("batch", [](ui::Window& w) {
        require(!child<ui::ImageView>(w.content(), "icon").image().isNull(), "No batch icon");
        child<ui::TextBox>(w.content(), "limit").setText("42");
        child<ui::Button>(w.content(), "preview").clicked.emit();
        require(child<ui::Label>(w.content(), "result").text().ends_with("42%"), "Batch preview");
        w.dispatchKeyPress(ui::Key::Escape);
    });
    require(app.prefs.threshold == prior &&
                std::ranges::none_of(app.catalog.devices, [](auto& d) { return d.threshold.has_value(); }),
            "Preview or cancel wrote settings");
    require(app.model->rowCount() == 3, "Wrong batch scope");
    const auto batchSelection = app.selected;
    auto verifyBatch = [&](std::optional<int> value) {
        for (auto& d : app.catalog.devices)
            require(d.threshold == (d.group == group ? value : std::nullopt), "Partial batch or changed scope");
    };
    modal("batch", [&](ui::Window& w) {
        auto& box = child<ui::TextBox>(w.content(), "limit");
        box.setFocus();
        auto& preview = child<ui::Button>(w.content(), "preview");
        for (auto input : {"", "0", "101", "1.5", "1x"}) {
            box.setText(input);
            require(!preview.isEnabled(), "Preview enabled on invalid draft");
            w.dispatchKeyPress(ui::Key::Enter);
            require(w.isModal() && box.text() == input && w.focusWidget() == &box &&
                        !child<ui::Label>(w.content(), "error").text().empty(),
                    "Lost invalid input, error or focus");
            verifyBatch({});
        }
        box.setText("100");
        require(preview.isEnabled(), "Preview not re-enabled");
        app.get<ui::TextBox>("search").setText("Machine-0");
        require(app.model->rowCount() == 1, "Filter did not change during batch");
        app.model->sort(0, false);
        run("refresh");
        w.dispatchKeyPress(ui::Key::Enter);
    });
    verifyBatch(100);
    require(app.model->rowCount() == 1, "Batch reset filters");
    app.get<ui::TextBox>("search").setText("");
    table.setCurrentRow(app.model->rowForKey(batchSelection));
    require(app.model->rowCount() == 3 && app.selected == batchSelection, "Lost selection after filtering");
    modal("batch", [](ui::Window& w) {
        child<ui::CheckBox>(w.content(), "inherit").setChecked(true);
        auto& box = child<ui::TextBox>(w.content(), "limit");
        child<ui::CheckBox>(w.content(), "inherit").setFocus();
        require(!box.isEnabled() && box.text().empty(), "Override not cleared");
        w.dispatchKeyPress(ui::Key::Enter);
    });
    verifyBatch({});
    if (save) {
        auto dir = app.store.folder;
        app.store.folder /= "devices.json";
        modal("batch", [](ui::Window& w) {
            auto& box = child<ui::TextBox>(w.content(), "limit");
            box.setFocus();
            box.setText("77");
            w.dispatchKeyPress(ui::Key::Enter);
            require(w.isModal() && box.text() == "77" && !child<ui::Label>(w.content(), "error").text().empty(),
                    "Failed write closed dialog or discarded draft");
            w.dispatchKeyPress(ui::Key::Escape);
        });
        app.store.folder = dir;
        verifyBatch({});
        require(std::ranges::none_of(app.store.load().devices, [](auto& d) { return d.threshold.has_value(); }),
                "Failed write changed disk");
    }
    modal("batch", [](ui::Window& w) {
        child<ui::TextBox>(w.content(), "limit").setFocus();
        child<ui::TextBox>(w.content(), "limit").setText("1");
        w.dispatchKeyPress(ui::Key::Enter);
    });
    verifyBatch(1);
    require(app.prefs.threshold == prior, "Changed global default");
    std::puts("PASS fixed batch, boundaries, draft, command, cancel, override and reset");
    auto id = app.selected;
    modal("device.edit", [](ui::Window& w) {
        child<ui::TextBox>(w.content(), "editor").setText("P35-Verified");
        auto& e = child<device::EndpointEditor>(w.content(), "endpoint");
        e.protocol().setCurrentIndex(1);
        e.address().setText("10.10.0.12");
        auto& choices = child<ui::ComboBox>(w.content(), "parent");
        choices.setCurrentIndex(choices.indexOfValue("g:b"));
        w.dispatchKeyPress(ui::Key::Enter);
    });
    require(app.catalog.device(id)->name == "P35-Verified" && app.group == "b" &&
                app.catalog.device(id)->protocol == "udp" && app.catalog.device(id)->threshold == 1,
            "Edit/move failed");
    modal("device.edit", [](ui::Window& w) {
        child<ui::TextBox>(w.content(), "editor").setText("Discard");
        w.dispatchKeyPress(ui::Key::Escape);
    });
    require(app.catalog.device(id)->name == "P35-Verified", "Cancel failed");
    modal("settings", [](ui::Window& w) {
        child<ui::TextBox>(w.content(), "threshold").setText("1");
        w.dispatchKeyPress(ui::Key::Enter);
    });
    run("refresh");
    if (app.fields->value("state") != "alarm")
        run("refresh");
    require(app.prefs.threshold == 1 && app.fields->value("state") == "alarm", "Threshold not applied");
    modal("about", [](ui::Window& w) { w.reject(); });
    modal("device.delete", [](ui::Window& w) { w.reject(); });
    require(app.catalog.device(id) != nullptr, "Cancelled deletion changed catalog");
    tree.selectKey("g:" + group);
    for (int i = 0; i < 2; ++i) {
        table.setCurrentRow(0);
        modal("device.delete", [](ui::Window& w) { w.dispatchKeyPress(ui::Key::Enter); });
        require(app.catalog.devices.size() == 6 - i, "Delete confirmation ignored");
    }
    modal("group.delete", [](ui::Window& w) { w.dispatchKeyPress(ui::Key::Enter); });
    require(!app.catalog.group(group) && app.catalog.devices.size() == 5, "Delete failed");
    tree.setCurrentNode(&tree.root());
    app.get<ui::ComboBox>("filterBy").setCurrentIndex(1);
    app.get<ui::TextBox>("search").setText("P35-Verified");
    require(table.columnFilter("name") == "P35-Verified" && table.model()->rowCount() == 1 &&
            table.model()->rowKey(0) == id, "Name filter returned wrong device");
    table.setCurrentRow(0);
    table.setFocus();
    const auto priorOrder = table.columnOrder();
    window.dispatchKeyPress(ui::Key::Left, ui::Modifier::Control);
    require(table.columnOrder() != priorOrder, "Keyboard column move");
    table.setColumnWidth(6, 91);
    for (auto limit : {83, 1}) {
        table.setFocus();
        window.dispatchKeyPress(ui::Key::F2);
        auto* editor = dynamic_cast<ui::TextBox*>(window.focusWidget());
        require(editor && editor->numericInput(), "Threshold editor missing");
        editor->setText("101");
        window.dispatchKeyPress(ui::Key::Enter);
        require(window.focusWidget() == editor && !editor->inputError().empty(), "Invalid table value accepted");
        editor->setText(std::to_string(limit));
        window.dispatchKeyPress(ui::Key::Enter);
        require(app.catalog.device(id)->threshold == limit && !app.catalog.device("1")->threshold,
                "Edited wrong device");
    }
    run("clear");
    std::puts("PASS column filter, keyboard reorder and ID-based threshold edit");
    if (save) {
        app.get<ui::DockContainer>("workspace").placeDock("navigation", ui::DockSide::Left, 254);
        app.get<ui::DockContainer>("right").placeDock("details", ui::DockSide::Bottom, 228);
        app.saveLayout();
        Workspace reopened(app.store, false);
        (void)reopened.window.renderToImage();
        require(reopened.table().saveColumnState() == table.saveColumnState(), "Column state not restored");
        require(reopened.nav().geometry().width == 254 &&
                    reopened.get<ui::TabView>("details").geometry().height == 228,
                "Layout mismatch");
        auto old = app.store.folder;
        app.store.folder /= "devices.json";
        auto rejected = app.catalog;
        rejected.devices.clear();
        bool failed = false;
        try {
            app.commit(std::move(rejected), "", "");
        } catch (...) {
            failed = true;
        }
        app.store.folder = old;
        require(failed && app.catalog.devices.size() == 5, "Failed write changed model");
        require(app.store.load().device(id)->protocol == "udp" && app.store.load().device(id)->threshold == 1 &&
                    app.store.preferences().threshold == 1,
                "Restart");
    }
    require(directory.ok(), directory.error());
    std::puts("PASS tree, table, dialogs, endpoint validation, alarm, save, movement and deletion");
    return 0;
}
} // namespace manager
