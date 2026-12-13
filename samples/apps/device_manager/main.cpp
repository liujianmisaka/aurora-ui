// A small two-page application with independent history for each device.
#include <windows.h>
#include <psapi.h>
#include <cstdio>

import std;
import aurora;
import device_fleet;
import device_dynamic;
import device_panel;
import device_refresh;

namespace ui = aurora;

namespace {
using devices::Fleet;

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
    unsigned port = 0;
    if (argc > 1 && std::string_view(argv[1]) == "--port") {
        if (argc != 3) return 8;
        const std::string_view text(argv[2]);
        const auto end = text.data() + text.size();
        const auto parsed = std::from_chars(text.data(), end, port);
        if (parsed.ec != std::errc{} || parsed.ptr != end || !port || port > 65535) return 8;
    }
    const auto start = [port, sequence = 0u](std::string_view id) mutable -> devices::LoadJob {
        if (port) return devices::fetchLoad(devices::localRequest(static_cast<int>(port), id));
        // Offline demo: a simulated reading becomes available without blocking input.
        using Clock = std::chrono::steady_clock;
        const auto ready = Clock::now() + std::chrono::milliseconds(350);
        const auto value = std::to_string((++sequence * 17) % 101);
        return {[ready, value]() -> std::optional<std::string> {
            if (Clock::now() < ready) return {};
            return value;
        }, {}};
    };
    devices::ReadQueue queue;
    return devices::withPanel(queue, start, [port](const devices::AlertQuery& q) {
        return devices::readAlerts(static_cast<int>(port), q);
    }, [&](devices::DevicePanel& panel) {
        if (argc > 1 && std::string_view(argv[1]) == "--self-test") {
            if (argc >= 3 && std::string_view(argv[2]) == "--dynamic")
                return devices::verifyDynamic(panel.window, panel.table, panel.pages, panel.status, panel.menu,
                                              panel.redo, panel.proxy, argc, argv);
            const auto result = verify(panel.window, panel.pages, panel.table, panel.proxy, *panel.fleet);
            if (result || argc == 2) return result;
            if (argc != 4 || std::string_view(argv[2]) != "--soak-seconds") return 8;
            int seconds{};
            const std::string_view arg(argv[3]);
            const auto parsed = std::from_chars(arg.data(), arg.data() + arg.size(), seconds);
            if (parsed.ec != std::errc{} || *parsed.ptr || seconds < 1 || seconds > 86400) return 9;
            return soak(application, panel.window, panel.pages, panel.table, *panel.proxy, *panel.fleet, seconds);
        }
        panel.window.show();
        return application.run();
    });
}
