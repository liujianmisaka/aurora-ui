// UI-side race tests. Replies remain deliverable even after cancellation.
template<class Body>
int manualPanel(ReadQueue& queue, Manual& source, Body body) {
    return withPanel(queue, [&](auto id) { return source.start(id); },
                     [&](const AlertQuery& q) { return source.start(q.device); }, body);
}

void queries(DevicePanel& v, Manual& source, ReadQueue& queue, std::string_view mode) {
    auto& a = v.alerts;
    auto rows = a.table.itemModel();
    const std::string good = "3\nfresh,high,New";
    auto finish = [&](std::size_t n, std::string text) {
        source.calls.at(n)->body = std::move(text);
        queue.collect();
    };
    press(a.open);
    if (mode == "query-reentry") {
        bool switched = false;
        ui::ScopedConnection link = rows->reset.connect([&] {
            if (rows->rowCount() && !std::exchange(switched, true)) press(a.next);
        });
        finish(0, good);
        require(switched && a.loading() && !rows->rowCount() && a.status.text().contains("Page 2/3") &&
                a.status.text().contains("Loading"), "nested page lost");
        finish(1, good);
    } else if (mode == "query-error") {
        finish(0, good);
        a.table.setCurrentRow(0);
        std::string many = "3\n";
        for (int i = 0; i < 21; ++i) many += std::format("{},high,Overflow\n", i);
        for (const std::string& bad : std::vector<std::string>{
                "", "x", "0", "9999999999999", "1a", "1\n,low,Fan", "2\nz,medium,Heat",
                "2\nz,low,", "2\nsame,low,x\nsame,high,y", many}) {
            press(a.reload);
            finish(source.calls.size()-1, bad);
            require(!a.loading() && rows->rowKey(0) == "fresh" && a.table.currentRow() == 0 &&
                    a.status.text().contains("Refresh failed"), "failure overwrote successful data");
        }
        press(a.reload);
        finish(source.calls.size()-1, "2\nnext,high,Retry");
        require(rows->rowKey(0) == "next" && a.table.currentRow() < 0, "missing key selected");
        press(a.filter);
        finish(source.calls.size()-1, "1\nignored,low,Wrong filter");
        require(!rows->rowCount() && a.status.text().contains("Refresh failed"), "wrong severity");
        press(a.reload);
        finish(source.calls.size()-1, good);
    } else if (mode == "query-start") {
        press(v.reload);
        press(a.reload);
        press(v.reload);
        source.failNext = true;
        finish(0, good);
        require(!a.loading() && a.status.text().contains("Refresh failed") && queue.inFlight() == 2 &&
                !queue.pending(), "start error lost capacity");
        finish(1, "40");
        finish(2, "73");
        verifyLoad(v, "73");
        press(a.reload);
        finish(3, good);
    } else if (mode == "query-modal") {
        ui::Dialog dialog("Alerts", {280, 140});
        ui::Timer timer;
        timer.timeout.connect([&] {
            require(dialog.isModal(), "modal not entered");
            if (a.loading()) source.calls.at(0)->body = good;
            else dialog.accept();
        });
        timer.start(10ms);
        require(dialog.exec(&v.window) == ui::DialogResult::Accepted, "modal progress");
    } else {
        if (mode == "query-reopen") {
            press(a.close);
            press(a.open);
        } else if (mode == "query-filter") {
            press(a.filter);
            press(a.filter);
        } else if (mode == "query-device") {
            v.table.setCurrentRow(1);
            v.table.setCurrentRow(0);
        } else if (mode == "query-source") {
            v.proxy->setSource(std::make_shared<Fleet>());
            v.table.setCurrentRow(0);
        } else {
            require(mode == "query-control", "unknown query");
            press(a.reload);
            require(!source.calls.at(0)->cancelled, "old success must reach receiver");
        }
        require(a.loading() && a.table.currentRow() < 0 && !rows->rowCount(), "old selection");
        if (queue.pending()) {
            finish(1, "bad");
            require(a.loading() && a.status.text().contains("Loading"), "stale error");
        }
        finish(source.calls.size()-1, good);
        a.table.setCurrentRow(0);
        auto state = a.status.text();
        finish(0, "3\nold,high,Stale");
        require(a.status.text() == state && a.table.currentRow() == 0 && rows->rowKey(0) == "fresh",
                "late reply changed screen");
        if (mode == "query-control") {
            // Negative control: replay identical arrival order with the query generation removed.
            std::string value;
            for (int i : {1, 0}) {
                const std::string device = "ac-1";
                if (v.proxy->rowKey(0) == device)
                    value = AlertPage::parse(*source.calls.at(i)->body, {device})->rows.front().id;
            }
            require(value == "old", "weak control missed stale write");
            std::println("device-only={} current={}", value, rows->text({0,0}).value_or("-"));
        }
    }
    require(!a.loading() && a.status.text().contains("Updated") && rows->rowKey(0) == "fresh", "recovery");
}

void fourChannels(ReadQueue& queue, Manual& source, bool close) {
    manualPanel(queue, source, [&](DevicePanel& first) {
        press(first.reload);
        press(first.reload);
        manualPanel(queue, source, [&](DevicePanel& second) {
            press(first.alerts.open);
            press(second.reload);
            press(second.alerts.open);
            press(first.reload);
            for (int i = 0; i < 100; ++i) {
                press(first.alerts.filter);
                press(first.reload);
            }
            require(queue.inFlight() == 2 && queue.pending() == 4 && source.calls.size() == 2, "four channels");
            if (close) {
                second.window.close();
                pumpUntil([&] { return !second.window.nativeHandle(); });
                require(queue.pending() == 2 && !subscriptions(second), "closed page kept position");
                return 0;
            }
            source.calls.at(1)->body = "32";
            queue.collect();
            require(first.alerts.stats().started == 1, "rank 1");
            press(first.alerts.reload);
            source.calls.at(0)->body = "31";
            queue.collect();
            require(second.refresh.stats().started == 1, "rank 2");
            source.calls.at(2)->body = "1\nz,high,Heat";
            queue.collect();
            require(second.alerts.stats().started == 1, "rank 3");
            source.calls.at(3)->body = "76";
            queue.collect();
            require(first.refresh.stats().started == 3, "rank 4");
            source.calls.at(4)->body = "1\ny,high,Fan";
            queue.collect();
            require(first.alerts.stats().started == 2, "requeue to tail");
            verifyLoad(second, "76");
            require(second.alerts.table.itemModel()->rowKey(0) == "y", "second panel");
            return 0;
        });
        if (close) {
            source.calls.at(0)->body = "31";
            source.calls.at(1)->body = "32";
            queue.collect();
            require(source.calls.size() == 4 && !queue.pending(), "dead panel started");
            source.calls.at(2)->body = "1\nz,high,Heat";
            source.calls.at(3)->body = "75";
        } else {
            source.calls.at(5)->body = "75";
            source.calls.at(6)->body = "1\nz,high,Heat";
        }
        queue.collect();
        verifyLoad(first, "75");
        require(first.alerts.table.itemModel()->rowKey(0) == "z", "first panel");
        return 0;
    });
}

void replay(ReadQueue& queue, Manual& source, Audit& audit) {
    std::mt19937 random(3001);
    for (int window = 0; window < 100; ++window) {
        std::weak_ptr<ui::ItemModel> old;
        manualPanel(queue, source, [&](DevicePanel& v) {
            auto& a = v.alerts;
            old = a.table.itemModel();
            for (int i = 0; i < 10; ++i) {
                auto release = [&](int index, std::string text) {
                    source.calls.at(index)->body = std::move(text);
                    queue.collect();
                };
                press(v.reload);
                press(v.reload);
                press(v.cancel);
                press(a.open);
                press(v.reload);
                press(a.reload);
                press(v.reload);
                require(queue.inFlight() == 2 && queue.pending() == 2, "stress peak");
                const int first = random()%2;
                release(first, "55");
                release(1-first, "13");
                auto expected = std::to_string(random()%101);
                const auto alert = std::format("3\nx,high,{}", i);
                if (random()%2) release(2, alert);
                release(3, expected);
                if (queue.inFlight()) release(2, alert);
                verifyLoad(v, expected);
                press(a.filter);
                press(a.filter);
                press(v.reload);
                press(v.cancel);
                press(a.reload);
                release(4, "bad");
                release(6, alert);
                release(5, random()%2 ? "" : "1\nold,high,Stale");
                require(a.table.itemModel()->text({0,2}) == std::to_string(i) &&
                        !a.loading() && a.status.text().contains("Updated"), "stress stale");
                verifyLoad(v, expected);
                press(a.close);
                audit.drained(queue);
                source.calls.clear();
            }
            v.window.close();
            pumpUntil([&] { return !v.window.nativeHandle(); });
            require(!subscriptions(v), "closed subscriptions");
            return 0;
        });
        require(old.expired(), "old page still alive");
    }
    require(audit.requests == 10000 && audit.cancelled == 2000 && audit.applied == 3000 &&
            audit.starts == 7000 && audit.replaced == 2000 && audit.stale == 3000 &&
            !audit.failed && audit.peak == 2 && audit.backlog == 2, "stress tally");
    std::println("seed=3001 intents={} applied={} cancelled={} replaced={} stale={} work={} ended={} "
                 "filter=2000 windows=100 live=0", audit.requests, audit.applied, audit.cancelled,
                 audit.replaced, audit.stale, audit.starts, audit.ends);
}
