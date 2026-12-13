// Shared construction for the interactive sample and its external SDK checks.
export module device_panel;

import std;
import aurora;
import device_fleet;
import device_refresh;
export import device_alerts;

namespace ui = aurora;
namespace {
constexpr auto monitor = R"(panel
  label text="Device" x=18 y=18 width=90
  label name=device text=@{id} x=124 y=18 width=160
  label text="Site" x=18 y=58 width=90
  label name=location text=@{site} x=124 y=58 width=160
  label text="Load %" x=18 y=98 width=90
  label name=reading text=@{load} x=124 y=98 width=160
end)";

constexpr auto settings = R"(panel
  label text="Device" x=18 y=18 width=90
  label text=@{id} x=124 y=18 width=160
  label text="Site" x=18 y=58 width=90
  textbox name=site text=@{site} x=124 y=58 width=160
  label text="Load %" x=18 y=98 width=90
  slider name=load value=@{load} x=124 y=98 width=160
end)";

}  // namespace

export namespace devices {
struct DevicePanel {
    ui::Window& window;
    ui::TableView& table;
    ui::TabView& pages;
    ui::StatusBar& status;
    ui::Menu& menu;
    ui::Button& redo;
    ui::Button& reload;
    ui::Button& cancel;
    std::shared_ptr<Fleet> fleet;
    std::shared_ptr<ui::SortFilterProxyModel> proxy;
    DeviceRefresh& refresh;
    AlertPane& alerts;
};

int withPanel(ReadQueue& queue, LoadSource start, AlertSource alerts,
              const std::function<int(DevicePanel&)>& run) {
    auto fleet = std::make_shared<Fleet>();
    auto proxy = std::make_shared<ui::SortFilterProxyModel>(fleet);
    auto router = std::make_shared<ui::CommandRouter>();
    router->setShortcut(ui::Key::Z, ui::Modifier::Control, "undo");
    router->setShortcut(ui::Key::Y, ui::Modifier::Control, "redo");
    ui::Window window({.title = "Device manager", .size = {840, 432}, .minimumSize = {720, 360}});
    window.setCommandRouter(router);
    auto& root = window.content();
    root.setLayout<ui::BoxLayout>(ui::Orientation::Vertical, 6.0f);
    auto& menu = root.emplaceChild<ui::MenuBar>().addMenu("Edit");
    menu.addCommand("Undo", router, "undo", "Ctrl+Z");
    menu.addCommand("Redo", router, "redo", "Ctrl+Y");
    auto& tools = root.emplaceChild<ui::ToolBar>();
    ui::bindCommand(tools.addButton("Undo"), router, "undo");
    auto& redo = tools.addButton("Redo");
    ui::bindCommand(redo, router, "redo");
    tools.addSeparator();
    auto& reload = tools.addButton("Refresh");
    auto& cancel = tools.addButton("Cancel");
    tools.addSeparator();
    auto& showAlerts = tools.addButton("Alerts");
    auto& body = root.emplaceChild<ui::Panel>();
    body.setLayoutStretch(1);
    body.setPadding(ui::Insets::all(12));
    body.setLayout<ui::BoxLayout>(ui::Orientation::Horizontal, 16.0f);
    auto& table = body.emplaceChild<ui::TableView>();
    table.setLayoutStretch(1);
    table.setModel(proxy);
    table.setSortingEnabled(true);
    auto& pages = body.emplaceChild<ui::TabView>();
    pages.setMinimumSize({320, 200});
    auto& area = root.emplaceChild<ui::Panel>();
    area.setLayoutStretch(1);
    area.setLayout<ui::BoxLayout>(ui::Orientation::Vertical, 4.0f);
    area.setPadding(ui::Insets::all(10));
    auto& actions = area.emplaceChild<ui::ToolBar>();
    auto& filter = actions.addButton("All levels");
    auto& back = actions.addButton("Previous");
    auto& next = actions.addButton("Next");
    auto& retry = actions.addButton("Refresh alerts");
    auto& stop = actions.addButton("Cancel");
    actions.addSpacer();
    auto& close = actions.addButton("Close alerts");
    auto& list = area.emplaceChild<ui::TableView>();
    list.setLayoutStretch(1);
    auto& info = area.emplaceChild<ui::Label>();
    AlertPane history(queue, std::move(alerts),
                      {area, showAlerts, filter, back, next, retry, stop, close, list, info});
    const auto minimum = window.minimumSize();
    ui::ScopedConnection expand = showAlerts.clicked.connect([&] {
        window.setMinimumSize({800, 600});
        auto size = window.size();
        if (size.height < 660) window.setSize({std::max(size.width, 840.0f), 660});
    });
    ui::ScopedConnection collapse = close.clicked.connect([&] { window.setMinimumSize(minimum); });
    auto& status = root.emplaceChild<ui::StatusBar>();
    DeviceRefresh refresh(queue, table, *proxy, status, std::move(start));
    ui::ScopedConnection loadClick = reload.clicked.connect([&] { refresh.request(); });
    ui::ScopedConnection cancelClick = cancel.clicked.connect([&] { refresh.cancel(); });
    ui::ScopedConnection closed = window.closed.connect([&] { history.dismiss(); table.setCurrentRow(-1); });
    std::string current;
    std::weak_ptr<ui::UiBindingContext> active;
    ui::ScopedConnection validation, update;
    ui::ScopedConnection selection = table.currentChanged.connect([&](int row) {
        auto id = proxy->rowKey(row).value_or("");
        auto source = std::static_pointer_cast<Fleet>(proxy->source());
        const auto* device = id.empty() ? nullptr : &source->at(proxy->sourceRow(row));
        const auto context = device ? device->fields : nullptr;
        const auto commands = device ? device->commands : nullptr;
        if (context && active.lock() == context) return;
        refresh.rebind();
        active.reset();
        current = id;
        validation.disconnect();
        update.disconnect();
        const int tab = pages.currentIndex();
        pages.clearTabs();
        router->setActive(nullptr);
        if (!context) {
            status.setText("Select a device");
            history.bind({});
            return;
        }
        active = context;
        router->setActive(commands);
        const auto build = [&](std::string_view text) {
            auto resource = ui::UiResource::parse(text).value();
            return ui::UiRegistry::defaults().buildLive(resource.root(), context).value();
        };
        pages.addTab("Monitor", build(monitor));
        pages.addTab("Settings", build(settings));
        pages.setCurrentIndex(std::max(tab, 0));
        status.setText(id);
        validation = context->validationFailed.connect([&](const auto&, const auto& error) {
            status.setText(error);
        });
        update = context->changed.connect([&](const auto& key, const auto&) {
            if (key == "load") refresh.edited();
            status.setText(current);
        });
        history.bind(id);
    });
    table.setCurrentRow(0);
    DevicePanel panel{window, table, pages, status, menu, redo, reload, cancel, fleet, proxy, refresh, history};
    return run(panel);
}

int withPanel(LoadSource start, const std::function<int(DevicePanel&)>& run) {
    ReadQueue queue;
    return withPanel(queue, std::move(start), [](const AlertQuery& q){ return readAlerts(0, q); }, run);
}
}  // namespace devices
