// A small two-page application with independent history for each device.
#include <windows.h>
#include <psapi.h>
#include <cstdio>

import std;
import aurora;
import device_fleet;
import device_dynamic;

namespace ui = aurora;

namespace {
using devices::Fleet;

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

int verify(ui::Window& window, ui::TabView& pages, ui::TableView& view,
           const std::shared_ptr<ui::SortFilterProxyModel>& proxy, Fleet& fleet) {
    if (window.renderToImage().isNull()) return 1;
    proxy->setSort(1, true);
    if (view.currentRow() != 2 || proxy->rowKey(view.currentRow()) != "ac-1") return 2;
    pages.setCurrentIndex(1);
    auto* slider = dynamic_cast<ui::Slider*>(pages.findByName("load"));
    if (!slider) return 3;
    slider->setValue(77);
    pages.setCurrentIndex(0);
    auto* reading = dynamic_cast<ui::Label*>(pages.findByName("reading"));
    if (!reading || reading->text() != "77") return 4;
    view.setCurrentRow(0);
    if (window.commandRouter()->execute("undo") || fleet.at(0).fields->bindingCount() != 0) return 5;
    view.setCurrentRow(2);
    window.dispatchKeyPress(ui::Key::Z, ui::Modifier::Control);
    if (fleet.at(0).fields->value("load") != "64") return 6;
    return window.renderToImage().isNull() ? 7 : 0;
}

bool cycleToolWindow(ui::Window& window) {
    auto& owner = window.content();
    auto& dock = owner.emplaceChild<ui::DockContainer>();
    if (!dock.dockNamed("detail", std::make_unique<ui::Label>("Detail"), ui::DockSide::Left) ||
        !dock.setDockMode("detail", ui::DockMode::Floating)) return false;
    auto* tool = dock.floatingWindow("detail");
    return tool && !tool->renderToImage().isNull() &&
           dock.setDockMode("detail", ui::DockMode::Docked) && owner.removeChild(dock);
}

int soak(ui::Application& app, ui::Window& window, ui::TabView& pages, ui::TableView& table,
         const ui::SortFilterProxyModel& proxy, Fleet& fleet, int seconds) {
    using Clock = std::chrono::steady_clock;
    app.setQuitOnLastWindowClosed(false);
    table.setCurrentRow(-1);
    int iterations = 0;
    auto initial = [&](int i) { return fleet.at(i).fields->value("load"); };
    const std::array original{initial(0), initial(1), initial(2)};
    auto start = Clock::now();
    int next = 0;
    std::puts("seconds,iterations,private_bytes,gdi,user,page_subscriptions");
    for (;;) {
        const int row = iterations++ % fleet.rowCount();
        table.setCurrentRow(row);
        pages.setCurrentIndex(1);
        auto* edit = dynamic_cast<ui::Slider*>(pages.findByName("load"));
        if (!edit) return 10;
        edit->setValue(77);
        pages.setCurrentIndex(0);
        auto* reading = dynamic_cast<ui::Label*>(pages.findByName("reading"));
        if (!reading || reading->text() != "77" || initial(proxy.sourceRow(row)) != "77" ||
            window.renderToImage().isNull() || !window.commandRouter()->execute("undo")) return 11;
        table.setCurrentRow(-1);
        std::size_t subscriptions = 0;
        for (int i = 0; i < fleet.rowCount(); ++i) {
            const auto& fields = *fleet.at(i).fields;
            if (initial(i) != original[i] || fields.changed.empty()) return 12;
            // Fleet retains one model listener per device throughout its lifetime.
            subscriptions += fields.bindingCount() + fields.changed.size() - 1 + fields.validationFailed.size();
        }
        if (subscriptions != 0) return 13;
        (void)app.processEvents();
        if (iterations >= 12 && Clock::now() >= start + std::chrono::seconds(next)) {
            if (!cycleToolWindow(window)) return 14;
            (void)app.processEvents();
            if (next == 0) start = Clock::now();
            PROCESS_MEMORY_COUNTERS_EX usage{};
            const auto self = ::GetCurrentProcess();
            if (!::K32GetProcessMemoryInfo(self, reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&usage),
                                            sizeof(usage))) return 15;
            std::printf("%d,%d,%zu,%lu,%lu,%zu\n", next, iterations, usage.PrivateUsage,
                          ::GetGuiResources(self, GR_GDIOBJECTS), ::GetGuiResources(self, GR_USEROBJECTS),
                          subscriptions);
            std::fflush(stdout);
            if (next == seconds) break;
            next = std::min(seconds, next + 60);
        }
        if (iterations >= 12) std::this_thread::sleep_for(std::chrono::milliseconds(200));
    }
    std::puts("device soak verified");
    return 0;
}
}  // namespace

int main(int argc, char** argv) {
    ui::Application application("Device manager");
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
    auto& status = root.emplaceChild<ui::StatusBar>();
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
        active.reset();
        current = id;
        validation.disconnect();
        update.disconnect();
        const int tab = pages.currentIndex();
        pages.clearTabs();
        router->setActive(nullptr);
        if (!context) {
            status.setText("Select a device");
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
        update = context->changed.connect([&](const auto&, const auto&) { status.setText(current); });
    });
    table.setCurrentRow(0);
    if (argc > 1 && std::string_view(argv[1]) == "--self-test") {
        if (argc >= 3 && std::string_view(argv[2]) == "--dynamic")
            return devices::verifyDynamic(window, table, pages, status, menu, redo, proxy, argc, argv);
        const auto result = verify(window, pages, table, proxy, *fleet);
        if (result || argc == 2) return result;
        if (argc != 4 || std::string_view(argv[2]) != "--soak-seconds") return 8;
        int seconds{};
        const std::string_view arg(argv[3]);
        const auto parsed = std::from_chars(arg.data(), arg.data() + arg.size(), seconds);
        if (parsed.ec != std::errc{} || *parsed.ptr || seconds < 1 || seconds > 86400) return 9;
        return soak(application, window, pages, table, *proxy, *fleet, seconds);
    }
    window.show();
    return application.run();
}
