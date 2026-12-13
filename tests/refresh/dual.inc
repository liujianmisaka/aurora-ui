// One terminal decision per intent, one release per actual start.
// Trace is optional; bound the live bookkeeping even in the half-hour run.
struct Audit {
    using Id = std::pair<std::uint64_t, std::uint64_t>;
    using Time = Clock::time_point;
    std::map<Id, Time> issued;
    std::map<std::uint64_t, Id> working;
    std::map<Id, Time> committing;
    std::vector<double> waits, commits;
    std::ofstream log;
    std::size_t seq{}, requests{}, applied{}, failed{}, cancelled{}, stale{}, replaced{}, starts{}, ends{};
    std::size_t peak{}, backlog{};
    DWORD thread = ::GetCurrentThreadId();
    DWORD handles{};
    unsigned threads{};
    SIZE_T bytes{};
    bool resources = false;

    explicit Audit(const char* path = nullptr) {
        if (path) {
            log.open(path);
            require(log.is_open(), "trace file");
            log << "seq,thread,window,channel,query,intent,work,event,active,pending,us\n";
        }
    }

    void attach(ReadQueue& queue) {
        queue.trace = [&, this](ReadEvent e) {
            require(thread == ::GetCurrentThreadId(), "off-thread event");
            auto now = Clock::now();
            auto name = e.action;
            Id id{e.channel, e.intent};
            if (name == "requested") {
                ++requests;
                require(issued.emplace(id, now).second, "duplicate intent");
            } else if (name == "started") {
                ++starts;
                require(working.emplace(e.work, id).second && working.size() <= 2, "overflow");
                waits.push_back(std::chrono::duration<double, std::milli>(now - issued.at(id)).count());
            } else if (name == "finished") {
                ++ends;
                require(working.at(e.work) == id && working.erase(e.work), "wrong release");
            } else {
                if (name == "applied") ++applied;
                else if (name == "failed") ++failed;
                else if (name == "cancelled") ++cancelled;
                else if (name == "stale") ++stale;
                else if (name == "replaced") ++replaced;
                else require(false, "unknown event");
                if (name == "applied" || (name == "failed" && e.work)) {
                    commits.push_back(std::chrono::duration<double, std::milli>(now - committing.at(id)).count());
                    committing.erase(id);
                }
                require(issued.erase(id) == 1, "duplicate terminal");
            }
            peak = std::max(peak, working.size());
            backlog = std::max(backlog, queue.pending());
            require(working.size() == queue.inFlight(), "slot count");
            if (log.is_open()) {
                log << std::format("{},{},{},{},{},{},{},{},{},{},{}\n", ++seq, thread, (e.channel+1)/2,
                    e.channel, e.intent, e.intent, e.work, name, working.size(), queue.pending(),
                    std::chrono::duration_cast<std::chrono::microseconds>(now.time_since_epoch()).count());
            }
            if (resources && (name == "started" || name == "finished")) {
                Handles h;
                handles = std::max(handles, h.handles);
                threads = std::max(threads, h.threads);
                bytes = std::max(bytes, h.bytes);
            }
            if (name == "finished" && issued.contains(id)) committing.emplace(id, Clock::now());
        };
    }

    void drained(const ReadQueue& queue) const {
        require(issued.empty() && working.empty() && committing.empty() && !queue.inFlight() &&
                !queue.pending() && requests == applied + failed + cancelled + stale + replaced &&
                starts == ends, "terminal equation");
    }
};

struct DualWire : Wire {
    std::vector<std::weak_ptr<ui::HttpRequestHandle>> handles;
    std::vector<char> order;
    int status = 200;
    int timeout = 5000;
    int delivered = 0;
    DWORD owner = ::GetCurrentThreadId();

    LoadJob send(std::string_view id, const AlertQuery* query = nullptr) {
        order.push_back(query ? 'A' : 'D');
        auto& item = requests.emplace_back(std::make_unique<Held>(next, status));
        require(item->server.valid(), "bind");
        const int port = item->server.port();
        auto request = query ? alertRequest(port, *query) : localRequest(port, id);
        request.timeout_ms = timeout;
        auto handle = ui::HttpClient::sendAsync(std::move(request));
        handles.emplace_back(handle);
        handle->completed.connect([this](const auto&) {
            require(owner == ::GetCurrentThreadId(), "wrong completion thread");
            ++delivered;
        });
        return readResult(handle);
    }

    void clear() {
        pumpUntil([&] {
            return std::ranges::all_of(handles, [](auto& handle) { return handle.expired(); });
        });
        handles.clear();
        requests.clear();
        order.clear();
    }
};

void progressWhileBlocked() {
    int posted = 0, ticks = 0;
    ui::Timer timer;
    timer.timeout.connect([&] { ++ticks; });
    timer.start(5ms);
    ui::Application::instance()->post([&] { ++posted; });
    pumpUntil([&] { return posted == 1 && ticks >= 2; });
    timer.stop();
}

// Two held requests. Both waiting channels keep their initial rank even
// when the latest value changes. Each reply is released by server index.
void duel(ReadQueue& queue, DualWire& wire, DevicePanel& v, int count, bool alertsFirst, int round) {
    auto& a = v.alerts;
    v.table.setCurrentRow(0);
    wire.launch(v, "31");
    wire.launch(v, "32");
    press(v.cancel);
    press(v.cancel);
    require(!v.refresh.loading() && queue.inFlight() == 2, "premature release");
    for (int i = 0; i < count; ++i) {
        if (!alertsFirst) press(v.reload);
        press(i ? a.reload : a.open);
        if (alertsFirst) press(v.reload);
        require(queue.pending() == 2 && queue.inFlight() == 2 && wire.requests.size() == 2, "capacity");
    }
    if (count == 100) progressWhileBlocked();
    auto detail = std::to_string((round * 17) % 101);
    auto key = std::format("alarm-{}", round);
    auto alert = "3\n" + key + ",high,Heat";
    wire.next = alertsFirst ? alert : detail;
    wire.release(1);
    wire.wait(2);
    require(wire.order.at(2) == (alertsFirst ? 'A' : 'D') && queue.pending() == 1, "first wait");
    wire.next = alertsFirst ? detail : alert;
    wire.release(0);
    wire.wait(3);
    require(wire.order.at(3) == (alertsFirst ? 'D' : 'A') && !queue.pending(), "second wait");
    wire.release(3);
    pumpUntil([&] { return queue.inFlight() == 1; });
    require(a.loading() == alertsFirst && v.refresh.loading() != alertsFirst, "mixed state");
    wire.release(2);
    pumpUntil([&] { return !queue.inFlight(); });
    verifyLoad(v, detail);
    require(a.table.itemModel()->rowKey(0) == key && a.status.text().contains("Updated") &&
            v.status.rightText() == "Updated" && !a.loading() && !v.refresh.loading(), "stale content");
    require(!v.window.renderToImage().isNull(), "render");
    press(a.close);
    v.table.setCurrentRow(-1);
    wire.clear();
    require(!subscriptions(v) && wire.delivered == 3*round, "delivery count or subscriptions");
}

void dualSoak(ReadQueue& queue, DualWire& wire, DevicePanel& v, Audit& audit, int seconds, bool reverse) {
    const bool soak = seconds > 0;
    const int duration = soak ? seconds : 1;
    const int count = soak ? 2 : 100;
    const auto begin = Clock::now();
    audit.resources = soak;
    v.table.setCurrentRow(-1);
    std::puts("second,requested,applied,failed,cancelled,replaced,stale,started,finished,peak_flight,"
              "peak_pending,flight,pending,threads,handles,gdi,user,private_bytes,subscriptions,"
              "delivered,suppressed,live,event_threads,event_handles,event_bytes");
    auto record = [&](int second) {
        audit.drained(queue);
        const Handles h;
        std::println("{},{},{},{},{},{},{},{},{},{},{},{},{},{},{},{},{},{},{},{},{},{},{},{},{}",
                     second, audit.requests, audit.applied, audit.failed, audit.cancelled, audit.replaced,
                     audit.stale, audit.starts, audit.ends, audit.peak, audit.backlog, queue.inFlight(),
                     queue.pending(), h.threads, h.handles, h.gdi, h.user, h.bytes, subscriptions(v),
                     wire.delivered, audit.cancelled, wire.handles.size(), audit.threads, audit.handles, audit.bytes);
        std::fflush(stdout);
    };
    record(0);
    for (int i = 1; i <= duration; ++i) {
        duel(queue, wire, v, count, soak ? i%2 != 0 : !reverse, i);
        audit.drained(queue);
        require(audit.starts == 4ull*i && audit.requests == (2ull+2*count)*i &&
                audit.cancelled == static_cast<unsigned>(i) && audit.stale == audit.cancelled &&
                !audit.failed && audit.replaced == 2ull*(count-1)*i &&
                v.alerts.stats().applied == audit.cancelled && v.refresh.stats().applied == audit.cancelled &&
                audit.peak == 2 && audit.backlog == 2, "accounting");
        if (soak) {
            while (Clock::now() < begin + std::chrono::seconds(i)) {
                (void)ui::Application::instance()->processEvents();
                std::this_thread::sleep_for(5ms);
            }
        }
        if (i % 60 == 0 || i == duration) record(i);
    }
    if (seconds >= 1800) {
        const auto finish = Clock::now();
        for (int i = 30; i <= 120; i += 30) {
            while (Clock::now() < finish + std::chrono::seconds(i)) {
                (void)ui::Application::instance()->processEvents();
                std::this_thread::sleep_for(10ms);
            }
            record(seconds+i);
        }
    }
    auto percentiles = [](auto& times) {
        std::ranges::sort(times);
        return std::format("n={} p50={:.5f} p95={:.5f}", times.size(), times[times.size()/2], times[times.size()*95/100]);
    };
    std::println("verified wait_ms {} commit_ms {} timeouts=0", percentiles(audit.waits), percentiles(audit.commits));
}
