// Hold the dispatcher at two distinct boundaries. A result can be collected
// while its worker still runs, or while the queued closure owns the handle.
void deliveryBoundary(ReadQueue& queue, DualWire& wire, DevicePanel& v, bool cancel) {
    struct Gate {
        std::latch entered{1}, release{1};
        std::promise<ui::UiTask> queued;
        std::promise<void> exited;
    };
    auto gate = std::make_shared<Gate>();
    auto task = gate->queued.get_future();
    auto exited = gate->exited.get_future();
    ui::setUiTaskDispatcher([gate](ui::UiTask callback) {
        gate->entered.count_down();
        gate->release.wait();
        gate->queued.set_value(std::move(callback));
        gate->exited.set_value_at_thread_exit();
    });
    wire.next = "1\nn,high,Heat";
    press(v.alerts.open);
    wire.wait(0);
    wire.release(0);
    gate->entered.wait();
    bool visible = wire.handles[0].lock()->isFinished();
    if (!cancel) queue.collect();
    bool before = queue.inFlight() == std::size_t(cancel) && !wire.delivered &&
                  exited.wait_for(0s) == std::future_status::timeout;
    gate->release.count_down();
    auto callback = task.get();
    exited.get();
    require(visible && before && !wire.handles[0].expired(), "worker/queued ownership");
    if (cancel) {
        press(v.alerts.cancel);
        press(v.alerts.cancel);
        queue.collect();
    }
    callback();
    callback = {};
    require(!queue.inFlight() && wire.delivered == int(!cancel) &&
            v.alerts.stats().applied == std::size_t(!cancel) &&
            v.alerts.stats().cancelled == std::size_t(cancel) && wire.handles[0].expired(), "callback or leak");
    ui::setUiTaskDispatcher({});
    std::println("readable=1 blocked=1 exited=1 queued=1 delivered={} suppressed={} live=0", wire.delivered, cancel);
}

void reopenApplication() {
    const WsaInit wsa;
    (void)wsa;
    DualWire wire;
    std::weak_ptr<ui::ItemModel> page;
    {
        ui::Application app("Device manager");
        app.setQuitOnLastWindowClosed(false);
        Audit audit;
        ReadQueue queue;
        audit.attach(queue);
        auto posted = std::make_shared<std::promise<void>>();
        auto queued = posted->get_future();
        ui::setUiTaskDispatcher([posted, &app](ui::UiTask task) {
            app.post(std::move(task));
            posted->set_value_at_thread_exit();
        });
        withPanel(queue, [&](auto id) { return wire.send(id); },
            [&](const AlertQuery& q) { return wire.send(q.device, &q); }, [&](DevicePanel& v) {
                page = v.alerts.table.itemModel();
                wire.next = "1\nold,high,Stale";
                press(v.alerts.open);
                wire.wait(0);
                wire.release(0);
                queued.get();
                queue.collect();
                require(!wire.delivered && !wire.handles[0].expired(), "old queue lost task");
                return 0;
            });
        audit.drained(queue);
        require(page.expired(), "orphan page");
    }
    require(wire.handles[0].expired() && !wire.delivered, "old queue retained callback");
    {
        ui::Application app("Device manager");
        ReadQueue queue;
        Manual source;
        manualPanel(queue, source, [&](DevicePanel& v) {
            press(v.alerts.open);
            int fresh = 0;
            app.post([&] { ++fresh; });
            pumpUntil([&] { return fresh == 1; });
            require(!wire.delivered && v.alerts.loading() && !v.alerts.table.itemModel()->rowCount(), "cross-app");
            return 0;
        });
    }
    std::puts("original_queue_dropped=1 old_delivered=0 fresh=1 live=0");
}

void wireFault(ReadQueue& queue, DualWire& wire, DevicePanel& v, std::string_view mode) {
    auto& a = v.alerts;
    if (mode == "dual-cancel" || mode == "dual-stop") {
        wire.launch(v, "31");
        wire.launch(v, "72");
        press(a.open);
        if (mode == "dual-stop") {
            press(v.reload);
            queue.stop();
            queue.stop();
            require(!v.refresh.loading() && !a.loading() && !queue.pending() && queue.inFlight() == 2, "stop");
            press(a.reload);
            require(!a.loading() && wire.requests.size() == 2 && a.stats().failed == 1, "accepted after stop");
        } else {
            press(a.cancel);
            press(a.cancel);
            require(!a.loading() && a.stats().cancelled == 1 && !queue.pending(), "pending cancel");
        }
        wire.release(0);
        wire.release(1);
        pumpUntil([&] { return !queue.inFlight(); });
        require(wire.requests.size() == 2 && !a.stats().started, "cancelled sent");
        wire.clear();
        verifyLoad(v, mode == "dual-stop" ? "64" : "72");
        return;
    }
    wire.next = "2\nn,high,Original";
    press(a.open);
    wire.wait(0);
    wire.release(0);
    pumpUntil([&] { return !a.loading(); });
    a.table.setCurrentRow(0);
    wire.status = mode == "dual-503" ? 503 : mode == "dual-disconnect" ? 0 : 200;
    if (mode == "dual-timeout" || !wire.status) wire.timeout = 300;
    wire.next = mode == "dual-invalid" ? "1\nx,high,Dup\nx,low,Dup" : "1\nbad,high,Wrong";
    press(a.reload);
    wire.wait(1);
    if (mode != "dual-timeout") wire.release(1);
    pumpUntil([&] { return !a.loading(); });
    wire.release(1);
    require(a.status.text().contains("Refresh failed") && a.stats().failed == 1 &&
            a.table.itemModel()->rowKey(0) == "n" && a.table.currentRow() == 0, "lost state on error");
    wire.next = "1\nretry,high,New";
    wire.status = 200;
    wire.timeout = 5000;
    press(a.reload);
    wire.wait(2);
    wire.release(2);
    pumpUntil([&] { return !a.loading(); });
    require(a.table.itemModel()->rowKey(0) == "retry" && a.stats().applied == 2, "retry");
    wire.clear();
}

void offlineRead(DevicePanel& v) {
    auto& a = v.alerts;
    press(a.open);
    for (int page = 1; page <= 3; ++page) {
        if (page > 1) press(a.next);
        pumpUntil([&] { return !a.loading(); });
        require(a.table.itemModel()->rowCount() == 20 &&
                a.table.itemModel()->rowKey(0) == std::format("ac-1-{:03}", 20*(page-1)+1) &&
                !v.window.renderToImage().isNull(), "offline paging");
    }
    v.table.setCurrentRow(2);
    press(a.filter);
    pumpUntil([&] { return !v.refresh.inFlight() && !a.loading(); });
    require(a.status.text().contains("No alerts") && !a.table.itemModel()->rowCount(), "offline empty");
    auto request = alertRequest(1234, {"ac-1", 2, true});
    require(request.url == "http://127.0.0.1:1234/alerts/ac-1?severity=high&page=2" &&
            !request.follow_redirects && request.proxy == "direct", "request contract");
}
