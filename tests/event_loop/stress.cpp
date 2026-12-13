#include <windows.h>
#include <psapi.h>
#include <cstdio>
import std;
import aurora;

namespace {
namespace ui = aurora;
using namespace std::chrono_literals;

// Count starts at the public post interface. No test-only queue hooks.
struct Delivery {
    const DWORD owner = ::GetCurrentThreadId();
    std::vector<unsigned> starts;
    unsigned completed = 0;
    unsigned peak = 0;
    bool ordered = true;

    void enqueue(ui::Application& app) {
        const auto id = static_cast<unsigned>(starts.size());
        starts.push_back(0);
        peak = std::max(peak, id + 1 - completed);
        app.post([this, id] {
            if (::GetCurrentThreadId() != owner || id != completed) ordered = false;
            ++starts[id];
            ++completed;
        });
    }

    bool complete() const {
        return ordered && starts.size() == completed &&
               std::ranges::all_of(starts, [](unsigned n) { return n == 1; });
    }
};

struct Counts {
    int writes = 0;
    int editors = 0;
    int buttons = 0;
    int modals = 0;
    bool ok = true;

    bool sample(unsigned seed, int step, const Delivery& tasks) const {
        PROCESS_MEMORY_COUNTERS_EX m{};
        const HANDLE self = ::GetCurrentProcess();
        if (!::K32GetProcessMemoryInfo(self, reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&m), sizeof(m))) return false;
        std::println("{},{},{},{},{},{},{},{},{},{},{},{},{}", seed, step, writes, editors, buttons,
                     modals, tasks.starts.size(), tasks.completed, tasks.peak, tasks.starts.size() - tasks.completed,
                     ::GetGuiResources(self, GR_GDIOBJECTS), ::GetGuiResources(self, GR_USEROBJECTS), m.PrivateUsage);
        std::fflush(stdout);
        return true;
    }
};
}  // namespace

int stressEvents(unsigned seed) {
    ui::Application app("Event stress");
    std::mt19937 random(seed);
    Counts counts;
    Delivery tasks;
    ui::Window window(ui::WindowOptions{});
    auto& grid = window.content().emplaceChild<ui::PropertyGrid>();
    grid.setGeometry({0, 0, 340, 160});
    grid.setProperties({{"", "Value", "start", "value"}});
    auto& left = window.content().emplaceChild<ui::Panel>();
    auto& right = window.content().emplaceChild<ui::Panel>();
    grid.valueChanged.connect([&](const std::string& key, const std::string& value) {
        counts.ok &= key == "value" && value == grid.value("value");
        ++counts.writes;
    });

    std::puts("seed,step,writes,editors,buttons,modals,posted,completed,peak,pending,gdi,user,private_bytes");
    if (!counts.sample(seed, 0, tasks)) return 2;
    for (int step = 1; step <= 1000; ++step) {
        const auto value = std::format("item-{}-{}", step, random());
        grid.beginEdit(0);
        auto* edit = dynamic_cast<ui::TextBox*>(window.focusWidget());
        if (!edit) return 3;
        edit->destroyed.connect([&] { ++counts.editors; });
        edit->setText(value);
        auto& child = left.emplaceChild<ui::Button>("Move");
        child.destroyed.connect([&] { ++counts.buttons; });
        child.deleteLater();
        auto moved = left.takeChild(child);
        if (!moved) return 4;
        auto& parent = (random() % 2) ? left : right;
        parent.addChild(std::move(moved));

        const auto batch = 1u + random() % 12;
        for (unsigned n = 0; n < batch; ++n) tasks.enqueue(app);
        ui::Signal<void()> dispatch;
        dispatch.connect([&] {
            window.dispatchKeyPress(ui::Key::Enter);
            if (step % 10 == 0) {
                ui::Dialog dialog("Event stress", {260, 140});
                ui::Timer close;
                close.setSingleShot(true);
                close.timeout.connect([&] {
                    counts.ok &= dialog.isModal() && dialog.isVisible();
                    ++counts.modals;
                    dialog.accept();
                });
                close.start(10ms);
                counts.ok &= dialog.exec(&window) == ui::DialogResult::Accepted;
            }
            (void)app.processEvents();
            counts.ok &= counts.editors == step - 1 && counts.buttons == step - 1 &&
                         tasks.completed == tasks.starts.size() && grid.value("value") == value;
        });
        dispatch.emit();
        if (!counts.ok || parent.childCount() != 1) {
            (void)counts.sample(seed, step, tasks);
            return 5;
        }
        child.deleteLater();
        child.deleteLater();
        (void)app.processEvents();
        if (counts.writes != step || counts.editors != step || counts.buttons != step ||
            parent.childCount() || grid.childCount() || !tasks.ordered) {
            (void)counts.sample(seed, step, tasks);
            return 6;
        }
        if (step % 10 == 0 && !counts.sample(seed, step, tasks)) return 7;
    }
    return counts.modals == 100 && tasks.complete() ? 0 : 8;
}
