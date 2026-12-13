// Exercise the device panel through real, independently released loopback replies.
// Deadlines catch hangs. Only observed server/UI events advance the test.
template<class Ready>
void pumpUntil(Ready ready) {
    const auto deadline = Clock::now() + 8s;
    while (!ready()) {
        require(Clock::now() < deadline, "UI progress deadline");
        (void)ui::Application::instance()->processEvents();
        if (!ready()) std::this_thread::sleep_for(1ms);
    }
}

struct Held {
    std::atomic<bool> received = false;
    std::latch reply{1};
    bool released = false;
    LoopbackHttpServer server;
    explicit Held(std::string body, int status = 200) : server([this] {
        received.store(true);
        reply.wait();
    }, std::move(body), status) {}
    void allow() {
        if (!std::exchange(released, true)) reply.count_down();
    }
    ~Held() { allow(); }
};

struct Wire {
    std::vector<std::unique_ptr<Held>> requests;
    std::string next;
    LoadJob start(std::string_view id) {
        auto& item = requests.emplace_back(std::make_unique<Held>(next));
        require(item->server.valid(), "failed loopback server");
        return fetchLoad(localRequest(item->server.port(), id));
    }
    void wait(std::size_t index) {
        pumpUntil([&] { return requests.size() > index && requests[index]->received.load(); });
    }
    void release(std::size_t index) { requests.at(index)->allow(); }
    void launch(DevicePanel& v, std::string value) {
        next = std::move(value);
        const auto index = requests.size();
        press(v.reload);
        wait(index);
    }
    void drain(DevicePanel& v) {
        pumpUntil([&] { return !v.refresh.inFlight(); });
        require(!v.refresh.loading() && !v.refresh.pending(), "work not drained");
        requests.clear();
    }
};

void wireScenario(DevicePanel& v, Wire& wire, std::string_view mode) {
    const auto fields = v.fleet->at(0).fields;
    wire.launch(v, "31");
    if (mode == "http-reverse") {
        wire.launch(v, "72");
        wire.release(1);
        pumpUntil([&] { return !v.refresh.loading(); });
        verifyLoad(v, "72");
        wire.release(0);
        wire.drain(v);
        verifyLoad(v, "72");
        require(v.refresh.stats().applied == 1 && v.refresh.stats().stale == 1, "reverse writes");
    } else if (mode == "http-cancel") {
        press(v.cancel);
        require(v.refresh.inFlight() == 1 && !v.refresh.loading(), "cancel returned capacity too soon");
        wire.release(0);
        wire.drain(v);
        verifyLoad(v, "64");
        require(v.refresh.stats().cancelled == 1 && v.status.rightText() == "Cancelled", "cancel lost");
    } else if (mode == "http-close" || mode == "http-rebuild") {
        v.window.close();
        pumpUntil([&] { return !v.window.nativeHandle(); });
        require(!fields->bindingCount() && !v.refresh.loading(), "retained page");
        const auto finish = [&] {
            wire.release(0);
            wire.drain(v);
            require(fields->value("load") == "64", "stale result after close");
        };
        if (mode == "http-rebuild") {
            withPanel([&](std::string_view id) { return wire.start(id); }, [&](DevicePanel& replacement) {
                finish();
                verifyLoad(replacement, "64");
                require(replacement.status.rightText().empty(), "old state on new window");
                return 0;
            });
        } else finish();
    } else if (mode == "http-capacity") {
        wire.launch(v, "32");
        press(v.cancel);
        wire.next = "73";
        for (int i = 0; i < 100; ++i) press(v.reload);
        int posts = 0, ticks = 0;
        ui::Timer signal;
        signal.timeout.connect([&] { ++ticks; });
        signal.start(10ms);
        ui::Application::instance()->post([&] { ++posts; });
        pumpUntil([&] { return ticks >= 2 && posts == 1; });
        signal.stop();
        require(wire.requests.size() == 2 && v.refresh.pending() && v.refresh.inFlight() == 2,
                "unbounded transport");
        std::println("blocked=2 pending=1 ticks={} posts={}", ticks, posts);
        wire.release(1);
        wire.wait(2);
        require(v.refresh.inFlight() == 2 && !v.refresh.pending(), "blocked slot not reclaimed");
        wire.release(2);
        wire.release(0);
        wire.drain(v);
        require(v.refresh.stats().started == 3 && v.refresh.stats().replaced == 99, "burst count");
        verifyLoad(v, "73");
    } else {
        require(mode == "http-ok", "unknown HTTP test");
        wire.release(0);
        wire.drain(v);
        verifyLoad(v, "31");
        require(v.refresh.stats().applied == 1 && !v.fleet->at(0).commands->canExecute("undo"), "HTTP result");
    }
    snapshot(v, mode);
}

struct Handles {
    unsigned threads = 0;
    DWORD handles{}, gdi{}, user{};
    SIZE_T bytes{};
    Handles() {
        auto process = ::GetCurrentProcess();
        PROCESS_MEMORY_COUNTERS_EX m{};
        require(::K32GetProcessMemoryInfo(process, reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&m), sizeof(m)) &&
                ::GetProcessHandleCount(process, &handles), "resources");
        bytes = m.PrivateUsage;
        gdi = ::GetGuiResources(process, GR_GDIOBJECTS);
        user = ::GetGuiResources(process, GR_USEROBJECTS);
        auto snapshotHandle = ::CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
        require(snapshotHandle != INVALID_HANDLE_VALUE, "thread snapshot");
        THREADENTRY32 entry{};
        entry.dwSize = sizeof(entry);
        if (::Thread32First(snapshotHandle, &entry)) {
            do {
                if (entry.th32OwnerProcessID == ::GetCurrentProcessId()) ++threads;
            } while (::Thread32Next(snapshotHandle, &entry));
        }
        ::CloseHandle(snapshotHandle);
        require(threads > 0, "thread count");
    }
};

std::size_t subscriptions(const DevicePanel& v) {
    std::size_t count = 0;
    for (int i = 0; i < v.fleet->rowCount(); ++i) {
        const auto& fields = *v.fleet->at(i).fields;
        require(!fields.changed.empty(), "model listener missing");
        count += fields.bindingCount() + fields.changed.size() - 1 + fields.validationFailed.size();
    }
    return count;
}

void counters() {
    std::puts("step,requested,applied,failed,cancelled,replaced,stale,started,finished,peak_flight,peak_pending,flight,pending,threads,handles,gdi,user,private_bytes,subscriptions");
}

void sample(const DevicePanel& v, int step) {
    const auto& s = v.refresh.stats();
    const Handles h;
    const auto links = subscriptions(v);
    require(!links && s.requested == s.applied + s.failed + s.cancelled + s.replaced + s.stale &&
            s.started == s.finished && !v.refresh.loading() && !v.refresh.pending() && !v.refresh.inFlight(),
            "drain or terminal counts");
    std::println("{},{},{},{},{},{},{},{},{},{},{},{},{},{},{},{},{},{},{}", step, s.requested, s.applied,
                 s.failed, s.cancelled, s.replaced, s.stale, s.started, s.finished, s.peakFlight, s.peakPending,
                 v.refresh.inFlight(), int(v.refresh.pending()), h.threads, h.handles, h.gdi, h.user, h.bytes, links);
    std::fflush(stdout);
}

void wireSoak(DevicePanel& v, Wire& wire, int seconds) {
    const auto begin = Clock::now();
    v.table.setCurrentRow(-1);
    counters();
    sample(v, 0);
    for (int i = 1; i <= seconds; ++i) {
        v.table.setCurrentRow(0);
        const auto original = v.fleet->at(0).fields->value("load");
        wire.launch(v, "31");
        wire.launch(v, "32");
        press(v.cancel);
        wire.next = "33";
        press(v.reload);
        auto expected = std::to_string((i * 17) % 101);
        wire.next = expected;
        press(v.reload);
        require(wire.requests.size() == 2 && v.refresh.pending(), "soak limit");
        wire.release(1);
        wire.wait(2);
        if (i % 5 == 0) {
            v.table.setCurrentRow(1);
            v.table.setCurrentRow(0);
            expected = original;
        }
        wire.release(2);
        pumpUntil([&] { return v.refresh.inFlight() == 1; });
        wire.release(0);
        wire.drain(v);
        verifyLoad(v, expected);
        require(!v.fleet->at(0).commands->canExecute("undo") && !v.window.renderToImage().isNull(), "soak rendering");
        v.table.setCurrentRow(-1);
        (void)ui::Application::instance()->processEvents();
        const auto& s = v.refresh.stats();
        require(s.requested == 4ull*i && s.started == 3ull*i && s.applied == static_cast<unsigned>(i-i/5) &&
                s.cancelled == static_cast<unsigned>(i) && s.replaced == static_cast<unsigned>(i) &&
                s.stale == static_cast<unsigned>(i+i/5) && !s.failed && !subscriptions(v), "soak totals");
        const auto next = begin + std::chrono::seconds(i);
        while (Clock::now() < next) {
            (void)ui::Application::instance()->processEvents();
            std::this_thread::sleep_for(10ms);
        }
        if (i % 60 == 0 || i == seconds) sample(v, i);
    }
    std::puts("refresh soak verified");
}
