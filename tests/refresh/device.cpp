#include "../../tools/test_windows.inc"
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <psapi.h>
#include <tlhelp32.h>
#include <cstdio>

import std;
import aurora;
import device_fleet;
import device_refresh;
import device_panel;
import device_alerts;

#include "../http_loopback.inc"

namespace {
namespace ui = aurora;
using namespace devices;
using namespace std::chrono_literals;
using Clock = std::chrono::steady_clock;

void require(bool ok, std::string_view what) {
    if (!ok) throw std::runtime_error(std::string(what));
}

struct Reply {
    bool cancelled = false;
    std::optional<std::string> body;
};

struct Manual {
    bool failNext = false;
    std::vector<std::shared_ptr<Reply>> calls;
    LoadJob start(std::string_view) {
        if (std::exchange(failNext, false))
            throw std::system_error(std::make_error_code(std::errc::resource_unavailable_try_again));
        auto response = std::make_shared<Reply>();
        calls.push_back(response);
        return {[response] { return response->body; }, [response] { response->cancelled = true; }};
    }
};

void press(ui::Button& button) {
    button.clicked.emit();
}

void snapshot(const DevicePanel& v, std::string_view event) {
    const auto id = v.proxy->rowKey(v.table.currentRow()).value_or("-");
    const auto fleet = std::static_pointer_cast<Fleet>(v.proxy->source());
    const int row = fleet->rowForKey(id);
    const auto* d = row < 0 ? nullptr : &fleet->at(row);
    const auto& s = v.refresh.stats();
    std::println("thread={} event={} id={} row={} load={} page={} status=[{}] state=[{}] undo={} redo={} "
                 "requested={} applied={} failed={} cancelled={} replaced={} stale={} started={} finished={}",
                 ::GetCurrentThreadId(), event, id, row, d ? d->fields->value("load") : "-",
                 v.pages.currentIndex(), v.status.text(), v.status.rightText(),
                 d && d->commands->canExecute("undo"), d && d->commands->canExecute("redo"),
                 s.requested, s.applied, s.failed, s.cancelled, s.replaced, s.stale, s.started, s.finished);
    std::fflush(stdout);
}

void verifyLoad(DevicePanel& v, const std::string& expected) {
    auto* display = dynamic_cast<ui::Label*>(v.pages.findByName("reading"));
    require(display && display->text() == expected, "wrong detail");
    const auto row = v.table.currentRow();
    require(row >= 0 && v.proxy->text({row, 2}) == expected, "wrong table");
}

void manualScenario(DevicePanel& v, Manual& source, std::string_view mode) {
    const auto original = v.fleet->at(0).fields;
    const auto request = [&] { press(v.reload); require(v.refresh.loading(), "not loading"); };
    const auto finish = [&](std::size_t index, std::string reply) {
        source.calls.at(index)->body = std::move(reply);
        v.refresh.collect();
        snapshot(v, std::format("reply.{}", index+1));
    };
    request();
    if (mode == "latest") {
        request();
        finish(1, "72");
        finish(0, "31");
        require(!source.calls[0]->cancelled, "old completion must reach the receiver");
        verifyLoad(v, "72");
        require(v.refresh.stats().applied == 1 && v.refresh.stats().stale == 1, "unexpected writes");
        require(!v.fleet->at(0).commands->canExecute("undo"), "polluted history");
    } else if (mode == "error" || mode == "stale-error") {
        request();
        const bool failed = mode == "error";
        finish(1, failed ? "101" : "72");
        finish(0, failed ? "31" : "bad");
        verifyLoad(v, failed ? "64" : "72");
        require(v.status.rightText() == (failed ? "Refresh failed" : "Updated") &&
                v.refresh.stats().failed == static_cast<unsigned>(failed), "wrong error");
        request();
        finish(2, "20");
        verifyLoad(v, "20");
        require(v.status.rightText() == "Updated", "retry status");
    } else if (mode == "switch" || mode == "return") {
        const auto other = std::make_shared<Fleet>();
        v.proxy->setSource(other);
        v.table.setCurrentRow(0);
        if (mode == "return") {
            v.proxy->setSource(v.fleet);
            v.table.setCurrentRow(0);
        }
        request();
        finish(0, "31");
        require(v.refresh.loading() && v.status.rightText() == "Loading...", "stale status");
        verifyLoad(v, "64");
        finish(1, "72");
        verifyLoad(v, "72");
        require(original->value("load") == (mode == "return" ? "72" : "64") &&
                other->at(0).fields->value("load") == (mode == "return" ? "64" : "72"), "wrong dataset");
    } else if (mode == "edit" || mode == "undo") {
        v.pages.setCurrentIndex(1);
        auto* slider = dynamic_cast<ui::Slider*>(v.pages.findByName("load"));
        require(slider != nullptr, "slider");
        slider->setValue(81);
        require(!v.refresh.loading() && v.status.rightText().empty(), "edit kept spinner");
        if (mode == "undo") require(v.window.commandRouter()->execute("undo"), "undo edit");
        v.pages.setCurrentIndex(0);
        finish(0, "31");
        verifyLoad(v, mode == "undo" ? "64" : "81");
        const auto commands = v.fleet->at(0).commands;
        require(commands->canExecute("undo") == (mode == "edit") &&
                commands->canExecute("redo") == (mode == "undo"), "history changed");
        if (mode == "undo") {
            require(commands->execute("redo") && !commands->canExecute("redo"), "redo branch lost");
            verifyLoad(v, "81");
        }
        require(commands->execute("undo") && !commands->canExecute("undo"), "extra undo step");
        verifyLoad(v, "64");
    } else if (mode == "relocate") {
        v.fleet->insert(0, "added", "North", "99");
        v.proxy->setSort(1, true);
        require(v.table.currentRow() != 0 && v.refresh.loading(), "lost identity on sort");
        finish(0, "72");
        require(original->value("load") == "72" && v.fleet->at(0).fields->value("load") == "99",
                "updated previous row");
        verifyLoad(v, "72");
    } else if (mode == "hide" || mode == "remove" || mode == "reset" || mode == "close") {
        if (mode == "hide") v.proxy->setFilter([](ui::ItemIndex i) { return i.row != 0; });
        if (mode == "remove") v.fleet->remove(0);
        if (mode == "reset") v.fleet->notifyReset();
        if (mode == "close") {
            v.window.close();
            (void)ui::Application::instance()->processEvents();
            require(!v.window.nativeHandle(), "close did not reach WM_DESTROY");
        }
        require(!v.refresh.loading() && v.table.currentRow() < 0 && !original->bindingCount(), "still bound");
        finish(0, "31");
        require(original->value("load") == "64" && v.status.text() == "Select a device" &&
                v.status.rightText().empty(), "removed receiver modified");
    } else if (mode == "cancel") {
        source.calls[0]->body = "31";
        press(v.cancel);
        press(v.cancel);
        require(!v.refresh.loading() && v.status.rightText() == "Cancelled", "cancel status");
        v.refresh.collect();
        require(v.refresh.stats().cancelled == 1 && v.refresh.stats().applied == 0, "cancel count");
        verifyLoad(v, "64");
    } else if (mode == "rebind") {
        ui::ScopedConnection change = original->changed.connect([&](const auto&, const auto&) {
            v.table.setCurrentRow(1);
            request();
        });
        finish(0, "72");
        require(v.refresh.loading() && v.status.text() == "ac-2" && v.status.rightText() == "Loading...",
                "post-commit status overwrote replacement");
        finish(1, "31");
        verifyLoad(v, "31");
        require(original->value("load") == "72", "wrong initial write");
    } else if (mode == "start-error") {
        source.failNext = true;
        press(v.reload);
        require(!v.refresh.loading() && v.status.rightText() == "Refresh failed", "startup error");
        finish(0, "31");
        verifyLoad(v, "64");
        request();
        finish(1, "73");
        verifyLoad(v, "73");
        require(v.refresh.stats().started == 2 && v.refresh.stats().failed == 1, "startup counted as work");
    } else if (mode == "capacity") {
        request();
        press(v.cancel);
        for (int i = 0; i < 10; ++i) request();
        require(source.calls.size() == 2 && source.calls[1]->cancelled && v.refresh.pending(), "limit");
        finish(1, "32");
        require(source.calls.size() == 3 && !v.refresh.pending() && v.refresh.inFlight() == 2,
                "cancelled work did not return capacity");
        finish(2, "73");
        finish(0, "31");
        verifyLoad(v, "73");
        const auto& s = v.refresh.stats();
        require(s.applied == 1 && s.cancelled == 1 && s.stale == 1 && s.replaced == 9, "intent accounting");
    } else if (mode == "modal") {
        ui::Dialog dialog("Refresh", {280, 140});
        ui::Timer timer;
        bool entered = false;
        timer.timeout.connect([&] {
            if (!entered) {
                entered = dialog.isModal();
                source.calls[0]->body = "71";
            }
            if (!v.refresh.loading()) dialog.accept();
        });
        timer.start(10ms);
        require(dialog.exec(&v.window) == ui::DialogResult::Accepted && entered, "nested delivery");
        verifyLoad(v, "71");
    } else throw std::runtime_error("unknown case");
    snapshot(v, "done");
    require(!v.refresh.loading() && !v.refresh.inFlight() && !v.refresh.pending(), "not drained");
}

#include "wire.inc"
#include "dual.inc"
#include "queries.inc"
#include "faults.inc"

// Ten refresh intents per round. The transport is deliberately willing to
// return a value even when cancelled, and never completes until released.
void stress(DevicePanel& v, Manual& source) {
    std::mt19937 random(2901);
    const auto click = [&] { press(v.reload); };
    const auto finish = [&](std::size_t index, std::string body) {
        source.calls.at(index)->body = std::move(body);
        v.refresh.collect();
    };
    const auto reading = [&] { return std::to_string(random() % 101); };
    v.table.setCurrentRow(-1);
    counters();
    sample(v, 0);
    for (unsigned i = 1; i <= 100; ++i) {
        v.table.setCurrentRow(0);
        click();
        press(v.cancel);
        click();
        click();
        click();
        require(source.calls.size() == 2 && v.refresh.pending(), "burst exceeded two slots");
        finish(0, "97");
        require(source.calls.size() == 3 && v.refresh.loading(), "latest pending not started");
        const auto value = reading();
        finish(2, value);
        finish(1, "bad");
        verifyLoad(v, value);
        require(v.status.rightText() == "Updated", "late error");

        click();
        v.table.setCurrentRow(1);
        v.table.setCurrentRow(0);
        finish(3, "96");
        verifyLoad(v, value);
        click();
        finish(4, "invalid");
        require(!v.refresh.loading() && v.status.rightText() == "Refresh failed", "loading after error");

        click();
        click();
        press(v.cancel);
        const bool reverse = random() % 2 != 0;
        finish(reverse ? 6 : 5, reading());
        finish(reverse ? 5 : 6, reading());
        verifyLoad(v, value);
        for (std::size_t k : {7u, 8u}) {
            click();
            const auto retry = reading();
            finish(k, retry);
            verifyLoad(v, retry);
        }
        require(!v.fleet->at(0).commands->canExecute("undo"), "stress history");
        v.table.setCurrentRow(-1);
        const auto& s = v.refresh.stats();
        require(s.requested == i * 10 && s.applied == i * 3 && s.failed == i && s.cancelled == i * 2 &&
                s.replaced == i && s.stale == i * 3 && s.started == i * 9 && source.calls.size() == 9 &&
                s.peakFlight == 2 && s.peakPending == 1, "intent totals");
        source.calls.clear();
        (void)ui::Application::instance()->processEvents();
        sample(v, static_cast<int>(s.requested));
    }
    std::puts("refresh stress verified seed=2901 switches=200");
}

void browse(DevicePanel& v, Manual& source) {
    auto& a = v.alerts;
    auto reply = [&](int i, std::string text){
        source.calls.at(i)->body = std::move(text);
        v.refresh.collect();
    };
    press(a.open);
    reply(0, "3\nx,high,Heat\ny,low,Fan");
    a.table.setCurrentRow(1);
    press(a.reload);
    reply(1, "3\ny,low,Ready\nx,high,Heat");
    require(a.table.currentRow()==0 && a.table.itemModel()->text({0,2})=="Ready","selection by id");
    press(a.next);
    require(a.table.itemModel()->rowCount()==0,"old page retained");
    press(a.previous);
    reply(3, "3\nz,high,Newest");
    reply(2, "3\nk,high,Other page");
    require(a.table.itemModel()->rowKey(0)=="z" && a.status.text().contains("Page 1/3"),"page race");
    press(a.filter);
    reply(4,"1\n");
    require(!a.table.itemModel()->rowCount() && a.status.text().contains("No alerts"),"empty filter");
    press(a.close);
    require(!a.visible() && !a.loading(),"retained panel");
}

void competing() {
    Manual source;
    ReadQueue queue;
    ReadChannel detail(queue), alerts(queue);
    std::vector<std::string> started;
    int applied=0;
    auto send=[&](ReadChannel& channel, std::string key) {
        channel.submit([&, key]{
            started.push_back(key);
            return source.start(key);
        }, []{return true;}, [&](std::string_view body){++applied;return body=="72";});
    };
    send(detail,"D1");
    send(detail,"D2");
    detail.cancel();
    for (int i=0;i<100;++i) {
        send(alerts,"A"+std::to_string(i+1));
        send(detail,"D"+std::to_string(i+3));
    }
    require(source.calls.size()==2 && queue.pending()==2 && source.calls[1]->cancelled,"admission");
    for(int i:{1,0,3,2}) {
        source.calls.at(i)->body="72";
        queue.collect();
    }
    require(started==std::vector<std::string>{"D1","D2","A100","D102"},"order");
    require(applied==2 && !queue.pending() && !queue.inFlight(),"drain");
}

}  // namespace

int main(int argc, char** argv) {
    aurora_test::backgroundWindows();
    if (argc < 2) return 2;
    const std::string_view mode = argv[1];
    try {
        if (mode == "app-reopen") { reopenApplication(); return 0; }
        ui::Application app("Device refresh tests");
        app.setQuitOnLastWindowClosed(false);
        if (mode == "model-check") {
            auto model = std::make_shared<AlertModel>();
            auto proxy = std::make_shared<ui::SortFilterProxyModel>(model);
            auto selection = std::make_shared<ui::ItemSelectionModel>(proxy);
            auto before = proxy->changed.size();
            {
                ui::ModelCheck alerts(model), sorted(proxy, selection);
                model->replace({{"B","high","motor"}, {"A","low","fan"}});
                selection->selectRow(0);
                proxy->setSort(0, true);
                require(selection->currentRow() == 1 && proxy->rowKey(1) == "B", "Alert identity");
                model->replace({{"B","low","new page"}});
                require(selection->currentRow() == -1 && selection->selectedRows().empty(), "Old alert selection");
                require(alerts.ok() && sorted.ok(), "Alert model contract");
            }
            require(proxy->changed.size() == before, "Model check subscription leaked");
            ReadQueue queue;
            bool current = true;
            int deliveries = 0;
            auto start = [] { return LoadJob{[] { return std::optional<std::string>("late"); }, {}}; };
            auto deliver = [&](std::string_view) { ++deliveries; return true; };
            {
                ReadChannel page(queue);
                page.submit(start, [&] { return current; }, deliver);
                current = false;
                queue.collect();
                queue.collect();
                require(page.stats().stale == 1 && !page.stats().failed && !deliveries, "Stale was delivered");
                current = true;
                page.submit(start, [&] { return current; }, deliver);
                queue.collect();
                queue.collect();
                require(page.stats().applied == 1 && deliveries == 1, "Redelivery");
                page.submit(start, [&] { return current; }, deliver);
            }
            queue.collect();
            require(deliveries == 1 && !queue.inFlight(), "Delivery after close");
            std::puts("PASS alert model, stale, retry and close");
            return 0;
        }
        if (mode.starts_with("query-") || mode.starts_with("four-") || mode == "replay") {
            Manual source;
            Audit audit(argc == 3 ? argv[2] : nullptr);
            ReadQueue queue;
            audit.attach(queue);
            if (mode == "replay") replay(queue, source, audit);
            else if (mode.starts_with("four-")) fourChannels(queue, source, mode == "four-close");
            else manualPanel(queue, source, [&](DevicePanel& v){ queries(v, source, queue, mode); return 0; });
            audit.drained(queue);
            return 0;
        }
        if (mode == "offline") {
            Manual manual;
            return withPanel([&](auto id) { return manual.start(id); },
                             [&](DevicePanel& v){ offlineRead(v); return 0; });
        }
        if (mode.starts_with("dual-")) {
            const WsaInit wsa;
            (void)wsa;
            const int seconds = mode == "dual-soak" && argc >= 3 ? std::stoi(argv[2]) : 0;
            if (mode == "dual-soak" && (seconds < 1 || seconds > 86400)) return 2;
            Audit audit(argc == 4 ? argv[3] : nullptr);
            DualWire wire;
            ReadQueue queue;
            audit.attach(queue);
            return withPanel(queue, [&](auto id){return wire.send(id);},
                [&](const AlertQuery& q){return wire.send(q.device, &q);},
                [&](DevicePanel& v){
                    if (mode == "dual-blocked" || mode == "dual-queued")
                        deliveryBoundary(queue, wire, v, mode == "dual-queued");
                    else if (mode == "dual-fair" || mode == "dual-reverse" || mode == "dual-soak")
                        dualSoak(queue, wire, v, audit, seconds, mode == "dual-reverse");
                    else wireFault(queue, wire, v, mode);
                    audit.drained(queue);
                    return 0;
                });
        }
        if (mode=="browse") {
            Manual manual;
            ReadQueue queue;
            return withPanel(queue,[&](auto id){return manual.start(id);},
                [&](const AlertQuery& q){return manual.start(q.device);},
                [&](DevicePanel& v){browse(v, manual);return 0;});
        }
        if (mode=="competing") { competing(); return 0; }
        if (mode.starts_with("http-") || mode == "soak") {
            const WsaInit wsa;
            (void)wsa;
            Wire wire;
            return withPanel([&](std::string_view id) { return wire.start(id); }, [&](DevicePanel& v) {
                if (mode == "soak") {
                    if (argc != 3) return 2;
                    const std::string_view arg(argv[2]);
                    const auto end = arg.data() + arg.size();
                    int seconds{};
                    auto parsed = std::from_chars(arg.data(), end, seconds);
                    if (parsed.ec != std::errc{} || parsed.ptr != end || seconds < 1 || seconds > 86400) return 2;
                    wireSoak(v, wire, seconds);
                } else wireScenario(v, wire, mode);
                return 0;
            });
        }
        Manual source;
        return withPanel([&](std::string_view id) { return source.start(id); }, [&](DevicePanel& v) {
            if (mode == "stress") stress(v, source);
            else manualScenario(v, source, mode);
            std::println("PASS {}", mode);
            return 0;
        });
    } catch (const std::exception& error) {
        std::println("FAIL {} {}", mode, error.what());
        return 1;
    }
}
