#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>

import std;
import aurora;

#include "../http_loopback.inc"
#include "../../src/detail/ui_dispatch.inc"

// Hold the HTTP response until the original dispatcher has gone away.
static bool shutdownDuringRequest(bool recreate) {
    std::latch received{1}, reply{1};
    LoopbackHttpServer server([&] {
        received.count_down();
        reply.wait();
    });
    if (!server.valid()) {
        return false;
    }
    auto app = std::make_unique<aurora::Application>("Original");
    aurora::HttpRequest request;
    request.url = "http://127.0.0.1:" + std::to_string(server.port()) + "/";
    request.timeout_ms = 5000;
    request.proxy = "direct";
    auto handle = aurora::HttpClient::sendAsync(request);
    received.wait();
    std::atomic<int> calls{0};
    aurora::ScopedConnection connection = handle->completed.connect(
        [&](const aurora::Result<aurora::HttpResponse>&) { ++calls; });
    // Exercise the gap between acquiring the dispatcher and actually posting.
    std::latch captured{1}, resume{1};
    std::jthread worker([&] {
        auto dispatch = aurora::detail::captureUiDispatcher();
        captured.count_down();
        resume.wait();
        if (!dispatch) {
            ++calls;
            return;
        }
        dispatch([&] { ++calls; });
    });
    captured.wait();
    app.reset();
    if (recreate) {
        app = std::make_unique<aurora::Application>("Replacement");
    }
    resume.count_down();
    worker.join();
    reply.count_down();
    auto response = handle->wait();
    if (app) {
        (void)app->processEvents();
    }
    std::cout << "recreate=" << recreate << " late callbacks=" << calls.load() << '\n';
    return response && response->body == "ok" && calls == 0;
}

int main() {
    const WsaInit wsa;
    (void)wsa;
    const bool closed = shutdownDuringRequest(false);
    const bool replaced = shutdownDuringRequest(true);
    return closed && replaced ? 0 : 1;
}
