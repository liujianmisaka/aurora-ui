// Deterministic application test. Expected records and histories contain no UI
// objects. Recompute their visible order from scratch after each operation.
module;
#include <windows.h>

export module device_dynamic;

import std;
import aurora;
import device_fleet;

namespace devices {
namespace ui = aurora;

struct Edit {
    bool site;
    std::string before, after;
};
struct Expected {
    std::string id, site, load;
    std::vector<Edit> past{}, future{};
    std::string& field(bool is_site) { return is_site ? site : load; }
};
using Records = std::vector<Expected>;

struct Scenario {
    ui::Window& window;
    ui::TableView& table;
    ui::TabView& pages;
    ui::StatusBar& status;
    ui::Menu& menu;
    ui::Button& redo;
    std::shared_ptr<ui::SortFilterProxyModel> proxy;
    std::array<std::shared_ptr<Fleet>, 2> fleets;
    std::array<Records, 2> expected;
    std::mt19937 random;
    int active = 0;
    int step = 0;
    int serial = 0;
    int writes = 0;
    int switches = 0;
    int retired = 0;
    bool ascending = true;
    std::string selected = "ac-1";
    std::string hidden;
    std::vector<ui::ItemChange> sourceEvents, viewEvents;
    std::vector<ui::ScopedConnection> links;

    Scenario(ui::Window& w, ui::TableView& t, ui::TabView& p, ui::StatusBar& s, ui::Menu& m,
             ui::Button& button, std::shared_ptr<ui::SortFilterProxyModel> model, unsigned seed)
        : window(w), table(t), pages(p), status(s), menu(m), redo(button), proxy(std::move(model)),
          fleets{std::static_pointer_cast<Fleet>(proxy->source()), std::make_shared<Fleet>()}, random(seed) {
        for (auto& list : expected) list = {{"ac-1", "West", "64"}, {"ac-2", "East", "42"}, {"ac-3", "South", "18"}};
        for (const auto& source : fleets) {
            links.emplace_back(source->changed.connect([this, ptr = source.get()] {
                require(ptr == fleets[active].get(), "inactive dataset wrote");
                sourceEvents.push_back(ptr->activeChange());
            }));
        }
        links.emplace_back(proxy->changed.connect([this] { viewEvents.push_back(proxy->activeChange()); }));
        proxy->setSort(1, true);
    }

    static void require(bool ok, std::string_view reason) {
        if (!ok) throw std::runtime_error(std::string(reason));
    }

    Records& list() { return expected[active]; }
    Fleet& fleet() { return *fleets[active]; }

    // The oracle sorts a copy of the source indices. Ties preserve input order.
    std::vector<int> visible() {
        std::vector<int> order;
        for (int i = 0; i < static_cast<int>(list().size()); ++i)
            if (list()[i].id != hidden) order.push_back(i);
        std::stable_sort(order.begin(), order.end(), [&](int i, int j) {
            return ascending ? list()[i].site < list()[j].site : list()[i].site > list()[j].site;
        });
        return order;
    }

    int index() {
        for (int i = 0; i < static_cast<int>(list().size()); ++i)
            if (list()[i].id == selected) return i;
        return -1;
    }

    std::string snapshot() {
        std::string text = std::format("set={} selected={} actual={} status={} data=", active, selected,
                                       table.currentRow(), status.text());
        for (int i = 0; i < fleet().rowCount(); ++i) {
            const auto& d = fleet().at(i);
            text += std::format("[{},{},{}]", d.id, d.fields->value("site"), d.fields->value("load"));
        }
        return text;
    }

    template<class T>
    T& widget(std::string_view name) {
        auto* found = dynamic_cast<T*>(pages.findByName(name));
        require(found != nullptr, name);
        return *found;
    }

    void check() {
        for (int set = 0; set < 2; ++set) {
            const auto& data = *fleets[set];
            require(data.rowCount() == static_cast<int>(expected[set].size()), "source count");
            for (int i = 0; i < data.rowCount(); ++i) {
                const auto& d = data.at(i);
                const auto& ref = expected[set][i];
                require(d.id == ref.id && d.fields->value("site") == ref.site &&
                        d.fields->value("load") == ref.load, "source contents");
                const bool bound = set == active && selected == ref.id;
                require(d.fields->bindingCount() == (bound ? 6u : 0u), "wrong or stale bindings");
                // One observer belongs to Fleet and one to the active status bar.
                require(d.fields->changed.size() == (bound ? 2u : 1u), "surviving listener");
            }
        }
        const auto rows = visible();
        require(proxy->source() == fleets[active] && proxy->rowCount() == static_cast<int>(rows.size()), "projection");
        int current = -1;
        for (int i = 0; i < proxy->rowCount(); ++i) {
            const auto& ref = list()[rows[i]];
            require(proxy->sourceRow(i) == rows[i] && proxy->rowKey(i) == ref.id &&
                    proxy->text({i, 1}) == ref.site && proxy->text({i, 2}) == ref.load, "visible values");
            if (ref.id == selected) current = i;
        }
        require(table.currentRow() == current && table.selectionModel()->currentRow() == current, "selection");
        require(table.selectionModel()->selectedRows().empty(), "unexpected multi-selection");
        require((current == -1) == selected.empty(), "hidden row selected");
        require(status.text() == (selected.empty() ? "Select a device" : selected), "status");
        const bool canUndo = current >= 0 && !list()[rows[current]].past.empty();
        const bool canRedo = current >= 0 && !list()[rows[current]].future.empty();
        require(window.commandRouter()->canExecute("undo") == canUndo && menu.isItemEnabled(0) == canUndo &&
                window.commandRouter()->canExecute("redo") == canRedo && redo.isEnabled() == canRedo, "commands");
        if (current < 0) {
            require(pages.tabCount() == 0 && !window.commandRouter()->execute("undo") &&
                    !window.commandRouter()->execute("redo"), "inactive commands");
            return;
        }
        const auto& record = list()[rows[current]];
        require(pages.tabCount() == 2 && widget<ui::Label>("device").text() == selected &&
                widget<ui::Label>("location").text() == record.site &&
                widget<ui::Label>("reading").text() == record.load &&
                widget<ui::TextBox>("site").text() == record.site &&
                std::to_string(static_cast<int>(widget<ui::Slider>("load").value())) == record.load, "details");
    }

    // A field edit can be reported as a move when the sort key changes.
    void changed(int row, bool site, int previous) {
        require(sourceEvents.size() == 1 && viewEvents.size() == 1, "duplicate or missing notification");
        const auto& src = sourceEvents.front();
        const auto& out = viewEvents.front();
        const int column = site ? 1 : 2;
        require(src.kind == ui::ItemChangeKind::Cells && src.firstRow == row && src.count == 1 &&
                src.firstColumn == column && src.lastColumn == column, "wrong source cell");
        const auto order = visible();
        const int now = static_cast<int>(std::find(order.begin(), order.end(), row) - order.begin());
        require(out.count == 1 && out.firstColumn == column && out.lastColumn == column &&
                out.firstRow == previous && (now == previous ? out.kind == ui::ItemChangeKind::Cells :
                out.kind == ui::ItemChangeKind::Move && out.destination == now), "wrong proxy row");
        ++writes;
    }

    void field(bool site, std::string next, bool external = false) {
        const int row = index();
        auto& ref = list().at(row);
        auto& value = ref.field(site);
        const auto previous = table.currentRow();
        if (value == next) next = site ? "South" : (value == "10" ? "11" : "10");
        if (external) {
            require(fleet().at(row).fields->set("load", next).has_value(), "external refresh");
        } else {
            pages.setCurrentIndex(1);
            if (site) widget<ui::TextBox>("site").setText(next);
            else widget<ui::Slider>("load").setValue(static_cast<float>(std::stoi(next)));
            pages.setCurrentIndex(0);
            ref.past.push_back({site, value, next});
            if (ref.past.size() > 256) ref.past.erase(ref.past.begin());
            ref.future.clear();
        }
        value = std::move(next);
        changed(row, site, previous);
    }

    void history(bool forward, std::string_view route) {
        const int row = index();
        auto& ref = list().at(row);
        auto& from = forward ? ref.future : ref.past;
        auto& to = forward ? ref.past : ref.future;
        const int previous = table.currentRow();
        const bool allowed = !from.empty() && ref.field(from.back().site) ==
                             (forward ? from.back().before : from.back().after);
        if (route == "menu") require(menu.trigger(0), "menu");
        else if (route == "toolbar") redo.clicked.emit();
        else if (route == "key") window.dispatchKeyPress(ui::Key::Z, ui::Modifier::Control);
        else require(window.commandRouter()->execute(forward ? "redo" : "undo") == allowed, "history conflict");
        if (!allowed) {
            require(sourceEvents.empty() && viewEvents.empty(), "rejected command wrote");
            return;
        }
        const auto edit = from.back();
        from.pop_back();
        to.push_back(edit);
        ref.field(edit.site) = forward ? edit.after : edit.before;
        changed(row, edit.site, previous);
    }

    void apply(std::string_view op, unsigned arg) {
        auto& data = list();
        const auto rows = visible();
        if (op == "select") {
            const auto at = arg % rows.size();
            selected = data[rows[at]].id;
            table.setCurrentRow(static_cast<int>(at));
        } else if (op == "insert") {
            const int row = static_cast<int>(arg % (data.size() + 1));
            Expected next{std::format("new-{}", ++serial), std::format("Site{}", arg % 6), "5"};
            fleet().insert(row, next.id, next.site, next.load);
            data.insert(data.begin() + row, next);
            require(sourceEvents.size() == 1 && sourceEvents.front().kind == ui::ItemChangeKind::Insert &&
                    sourceEvents.front().firstRow == row, "insert");
        } else if (op == "remove" || op == "delete-active") {
            const int row = op == "remove" ? static_cast<int>(arg % data.size()) : index();
            if (data[row].id == selected) selected.clear();
            auto old = fleet().at(row).fields;
            fleet().remove(row);
            data.erase(data.begin() + row);
            require(sourceEvents.size() == 1 && sourceEvents.front().kind == ui::ItemChangeKind::Remove &&
                    sourceEvents.front().firstRow == row, "remove");
            require(!old->bindingCount() && old->changed.empty(), "deleted device retained");
            ++retired;
        } else if (op == "clear") {
            fleet().clear();
            data.clear();
            selected.clear();
            require(sourceEvents.size() == 1 && sourceEvents.front().kind == ui::ItemChangeKind::Reset, "clear");
        } else if (op == "switch") {
            active = 1 - active;
            proxy->setSource(fleets[active]);
            selected.clear();
            ++switches;
            require(viewEvents.size() == 1 && viewEvents.front().kind == ui::ItemChangeKind::Reset, "switch");
        } else if (op == "hide") {
            hidden = std::exchange(selected, {});
            proxy->setFilter([proxyRef = std::weak_ptr(proxy), id = hidden](auto i) {
                auto owner = proxyRef.lock();
                return owner && owner->source()->rowKey(i.row) != id;
            });
        } else if (op == "show") {
            hidden.clear();
            proxy->clearFilter();
        } else if (op == "sort") {
            ascending = !ascending;
            proxy->setSort(1, ascending);
        } else if (op == "site") field(true, std::format("Name{}", arg % 9));
        else if (op == "load") field(false, std::to_string(arg % 101));
        else if (op == "external") field(false, std::to_string(arg % 101), true);
        else if (op == "redo" || op == "toolbar") history(true, op);
        else if (op == "undo" || op == "menu" || op == "key") history(false, op);
        else throw std::runtime_error("unknown operation");
    }

    void run(std::string_view op, unsigned arg = 0) {
        ++step;
        const auto operation = std::format("{}({})", op, arg);
        const auto before = snapshot();
        const auto previous = index() < 0 ? nullptr : fleet().at(index()).fields;
        sourceEvents.clear();
        viewEvents.clear();
        try {
            apply(op, arg);
            if (op == "select")
                require(sourceEvents.empty() && viewEvents.empty(), "selection wrote data");
            if (op == "hide" || op == "show" || op == "sort" || op == "switch")
                require(sourceEvents.empty() && viewEvents.size() == 1, "projection notification");
            if (op == "insert" || op == "remove" || op == "delete-active" || op == "clear")
                require(viewEvents.size() == 1, "structure notification");
            check();
            if (previous && (index() < 0 || previous != fleet().at(index()).fields))
                require(!previous->bindingCount(), "page failed to detach");
            if (step < 30 || step % 50 == 0) require(!window.renderToImage().isNull(), "render");
            const auto self = ::GetCurrentProcess();
            std::println("{},{},{},{},{},{},{},{},{},{},{},{}", step, op, arg, active, selected, table.currentRow(),
                         sourceEvents.size(), viewEvents.size(), writes, fleet().rowCount(),
                         ::GetGuiResources(self, GR_GDIOBJECTS), ::GetGuiResources(self, GR_USEROBJECTS));
        } catch (const std::exception& ex) {
            std::println("FAIL step={} op={} error={}\nbefore {}\nafter  {}", step, operation, ex.what(), before, snapshot());
            throw;
        }
    }

    void script() {
        check();
        run("site", 1);       // West -> Name1, sorted row 2 -> 1.
        run("menu");
        run("toolbar");
        run("key");
        run("insert");
        run("load", 71);
        run("remove");
        run("load", 77);
        run("external", 89);
        run("undo");          // Reject stale 77 -> 71 without changing the stack.
        run("hide");
        run("show");
        run("select", 2);
        run("switch");
        run("select", 2);     // Same ID in the other fleet.
        run("load", 75);
        run("switch");
        run("select", 2);
        run("undo");          // The original conflicting edit is still blocked.
        run("delete-active");
        run("clear");
        run("switch");
        run("select", 2);
        run("undo");
        run("redo");
    }

    void mix(int steps) {
        constexpr std::array actions{"select", "sort", "insert", "remove", "site", "load", "undo", "redo",
                                     "external", "hide", "show", "switch", "delete-active", "load", "site"};
        for (int i = 0; i < steps; ++i) {
            std::string_view op = actions[random() % actions.size()];
            if (list().empty()) op = "insert";
            else if (visible().empty()) op = "show";
            else if (selected.empty()) op = "select";
            else if (op == "insert" && list().size() >= 24) op = "remove";
            run(op, random());
        }
    }
};

export int verifyDynamic(ui::Window& window, ui::TableView& table, ui::TabView& pages, ui::StatusBar& status,
                         ui::Menu& menu, ui::Button& redo, const std::shared_ptr<ui::SortFilterProxyModel>& proxy,
                         int argc, char** argv) {
    unsigned seed = 2701;
    int steps = 1000;
    const auto parse = [](std::string_view text, auto& value) {
        const char* end = text.data() + text.size();
        const auto result = std::from_chars(text.data(), end, value);
        return result.ec == std::errc{} && result.ptr == end;
    };
    if (argc > 5 || (argc >= 4 && !parse(argv[3], seed)) || (argc == 5 && !parse(argv[4], steps)) ||
        steps < 0 || steps > 100000) return 8;
    std::println("seed={} mixed={}", seed, steps);
    std::println("step,operation,arg,dataset,selected,row,source_events,view_events,writes,records,gdi,user");
    try {
        Scenario scenario(window, table, pages, status, menu, redo, proxy, seed);
        scenario.script();
        scenario.mix(steps);
        std::println("dynamic verified seed={} mixed={} total={} writes={} switches={} removed={}", seed,
                     steps, scenario.step, scenario.writes, scenario.switches, scenario.retired);
        return 0;
    } catch (const std::exception& error) {
        std::println("replay --self-test --dynamic {} {} ({})", seed, steps, error.what());
        return 16;
    }
}
}  // namespace devices
