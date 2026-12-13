#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <cstdio>

import std;
import aurora;

#include "../http_loopback.inc"

namespace {
namespace ui = aurora;
using namespace std::chrono_literals;
using Response = ui::Result<ui::HttpResponse>;

void mark(std::string_view name, int value = 0, int id = 1) {
    static std::mutex log;
    static unsigned seq = 0;
    const std::lock_guard lock(log);
    std::println("seq={} thread={} request={} event={} value={}", ++seq, ::GetCurrentThreadId(), id, name, value);
    std::fflush(stdout);
}

ui::HttpRequest local(const LoopbackHttpServer& server) {
    ui::HttpRequest request;
    request.url = "http://127.0.0.1:" + std::to_string(server.port()) + "/";
    request.timeout_ms = 5000;
    request.proxy = "direct";
    return request;
}

// Stop delivery before the dispatcher can enqueue anything. Both a waiter
// started before the response and a new waiter must see the same result.
bool delivery() {
    std::latch received{1}, reply{1}, waiting{1}, dispatching{1}, release{1};
    LoopbackHttpServer server([&] { received.count_down(); reply.wait(); });
    if (!server.valid()) return false;
    auto posted = std::make_shared<std::promise<ui::UiTask>>();
    auto queue = posted->get_future();
    ui::setUiTaskDispatcher([&, posted](ui::UiTask task) {
        mark("dispatcher.enter");
        dispatching.count_down();
        release.wait();
        mark("enqueue");
        posted->set_value(std::move(task));
    });
    const auto handle = ui::HttpClient::sendAsync(local(server));
    received.wait();
    int calls = 0;
    ui::ScopedConnection connection = handle->completed.connect([&](Response result) {
        mark("callback.enter");
        if (result && result->body == "ok") ++calls;
        mark("callback.return");
    });
    auto first = std::async(std::launch::async, [&] {
        mark("wait.early");
        waiting.count_down();
        auto result = handle->wait();
        mark("wait.early.return");
        return result && result->body == "ok";
    });
    waiting.wait();
    const bool pending = first.wait_for(30ms) == std::future_status::timeout && !handle->isFinished();
    reply.count_down();
    dispatching.wait();
    const auto saved = handle->result();
    const bool visible = handle->isFinished() && saved && *saved && (*saved)->body == "ok";
    mark("result.readable", visible);
    auto second = std::async(std::launch::async, [&] {
        mark("wait.late");
        auto result = handle->wait();
        mark("wait.late.return");
        return result && result->body == "ok";
    });
    const bool late = second.wait_for(2s) == std::future_status::ready;
    const bool early = first.wait_for(2s) == std::future_status::ready;
    mark("early.before.enqueue", early);
    mark("late.before.enqueue", late);
    release.count_down();
    queue.get()();
    ui::setUiTaskDispatcher({});
    const bool results = first.get() && second.get();
    if (!early) std::puts("FAIL waiting for a result depends on dispatcher return");
    return pending && visible && early && late && results && calls == 1;
}

// Use a timeout only as a failure bound. Progress depends on observed events.
template<class Predicate>
bool until(Predicate ready, ui::Application* pump = nullptr) {
    const auto deadline = std::chrono::steady_clock::now() + 7s;
    while (!ready()) {
        if (std::chrono::steady_clock::now() >= deadline) return false;
        if (pump) (void)pump->processEvents();
        std::this_thread::yield();
    }
    return true;
}

bool headless(bool empty) {
    std::shared_ptr<ui::HttpRequestHandle> handle;
    std::unique_ptr<LoopbackHttpServer> server;
    if (empty) handle = ui::HttpClient::sendAsync({});
    else {
        server = std::make_unique<LoopbackHttpServer>();
        if (!server->valid()) return false;
        handle = ui::HttpClient::sendAsync(local(*server));
    }
    // There is no UI dispatcher. Never subscribe from the caller while a
    // worker could be emitting. Only the handle's result API is shared.
    const auto response = handle->wait();
    const auto saved = handle->result();
    mark("headless.result", response ? response->status_code : -1);
    const bool good = handle->isFinished() && saved &&
        (empty ? (!response && !*saved && response.error().code == ui::ErrorCode::InvalidArgument) :
                 (response && *saved && (*saved)->body == "ok" && response->body == "ok"));
    std::weak_ptr weak = handle;
    handle.reset();
    return good && until([&] { return weak.expired(); });
}

bool cancellation(std::string_view mode) {
    std::latch received{1}, reply{1};
    LoopbackHttpServer server([&] { received.count_down(); reply.wait(); });
    if (!server.valid()) return false;
    auto posted = std::make_shared<std::promise<ui::UiTask>>();
    auto queue = posted->get_future();
    ui::setUiTaskDispatcher([posted](ui::UiTask task) {
        mark("enqueue");
        posted->set_value(std::move(task));
    });
    auto handle = ui::HttpClient::sendAsync(local(server));
    received.wait();
    mark("received");
    const auto cancel = [&] {
        mark("cancel");
        handle->cancel();
        handle->cancel();
    };
    int calls = 0;
    bool valid = true;
    ui::ScopedConnection link = handle->completed.connect([&](Response result) {
        mark("callback.enter", ++calls);
        if (mode == "inside") cancel();
        valid = result && result->body == "ok";
        mark("callback.return");
    });
    if (mode == "pending") cancel();
    reply.count_down();
    auto task = queue.get();
    ui::setUiTaskDispatcher({});
    const auto result = handle->result();
    if (mode == "queued") cancel();
    task();
    task = {};
    if (mode == "after") cancel();
    auto final = handle->result();
    const bool early = mode == "pending";
    const bool suppressed = early || mode == "queued";
    const bool stable = result && final && (early ? (!*result && !*final) :
        (*result && *final && (*result)->body == "ok" && (*final)->body == "ok"));
    mark("saved", stable);
    mark("calls", calls);
    const bool cancelled = handle->isCancelled();
    std::weak_ptr weak = handle;
    link.disconnect();
    handle.reset();
    const bool released = until([&] { return weak.expired(); });
    mark("released", released);
    return valid && cancelled && stable && released && calls == (suppressed ? 0 : 1);
}

bool closeQueued(bool rebuild) {
    auto app = std::make_unique<ui::Application>("First");
    auto posted = std::make_shared<std::promise<void>>();
    auto queued = posted->get_future();
    // Acknowledge only after the task has actually entered the original
    // public application queue. That application stays alive through get().
    ui::setUiTaskDispatcher([posted, owner = app.get()](ui::UiTask task) {
        owner->post(std::move(task));
        mark("posted.original");
        posted->set_value();
    });
    LoopbackHttpServer server;
    if (!server.valid()) return false;
    auto handle = ui::HttpClient::sendAsync(local(server));
    int calls = 0;
    ui::ScopedConnection link = handle->completed.connect([&](Response) { ++calls; });
    queued.get();
    const auto value = handle->result();
    app.reset();
    mark("closed");
    int fresh = 0;
    if (rebuild) {
        app = std::make_unique<ui::Application>("Next");
        app->post([&] { ++fresh; });
        (void)app->processEvents();
    }
    link.disconnect();
    std::weak_ptr weak = handle;
    handle.reset();
    mark("stale.calls", calls);
    return value && *value && (*value)->body == "ok" && !calls && fresh == int(rebuild) &&
           until([&] { return weak.expired(); });
}

bool reverse(bool wrongControl) {
    ui::Application app("Delivery");
    std::latch received{2}, first{1}, second{1};
    LoopbackHttpServer one([&] { received.count_down(); first.wait(); }, "31");
    LoopbackHttpServer two([&] { received.count_down(); second.wait(); }, "72");
    if (!one.valid() || !two.valid()) return false;
    auto a = ui::HttpClient::sendAsync(local(one));
    auto b = ui::HttpClient::sendAsync(local(two));
    const auto owner = ::GetCurrentThreadId();
    std::string order, value = "64";
    int writes = 0;
    bool valid = true;
    const auto arrive = [&](int id, Response response) {
        mark("callback.enter", 0, id);
        valid &= ::GetCurrentThreadId() == owner && response && response->ok();
        order += id == 2 ? '2' : '1';
        if (valid && (wrongControl || id == 2)) {
            value = response->body;
            ++writes;
        }
        mark("callback.return", writes, id);
    };
    ui::ScopedConnection x = a->completed.connect([&](Response result) { arrive(1, std::move(result)); });
    ui::ScopedConnection y = b->completed.connect([&](Response result) { arrive(2, std::move(result)); });
    received.wait();
    second.count_down();
    const bool gotSecond = until([&] { return !order.empty(); }, &app);
    first.count_down();
    const bool both = until([&] { return order.size() >= 2; }, &app);
    (void)app.processEvents();
    const bool stale = value == "31" && writes == 2;
    mark("detected.stale", stale);
    return valid && gotSecond && both && order == "21" &&
           (wrongControl ? stale : value == "72" && writes == 1);
}
}  // namespace

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    const WsaInit wsa;
    (void)wsa;
    const std::string_view mode(argv[1]);
    mark(mode);
    bool ok = false;
    if (mode == "delivery") ok = delivery();
    else if (mode == "headless" || mode == "empty") ok = headless(mode == "empty");
    else if (mode == "pending" || mode == "queued" || mode == "inside" || mode == "after") ok = cancellation(mode);
    else if (mode == "close" || mode == "rebuild") ok = closeQueued(mode == "rebuild");
    else if (mode == "reverse" || mode == "control") ok = reverse(mode == "control");
    mark("exit", ok ? 0 : 1);
    return ok ? 0 : 1;
}
