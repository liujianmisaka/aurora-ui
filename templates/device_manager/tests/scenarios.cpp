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
        require(!box.isEnabled() && box.text().empty(), "Override not cleared");
        w.dispatchKeyPress(ui::Key::Enter);
    });
    verifyBatch({});
    if (save) {
        auto dir = app.store.folder;
        app.store.folder /= "devices.json";
        modal("batch", [](ui::Window& w) {
            auto& box = child<ui::TextBox>(w.content(), "limit");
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
    if (save) {
        app.get<ui::DockContainer>("workspace").placeDock("navigation", ui::DockSide::Left, 254);
        app.get<ui::DockContainer>("right").placeDock("details", ui::DockSide::Bottom, 228);
        app.saveLayout();
        Workspace reopened(app.store, false);
        (void)reopened.window.renderToImage();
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
    std::puts("PASS tree, table, dialogs, endpoint validation, alarm, save, movement and deletion");
    return 0;
}
} // namespace manager
