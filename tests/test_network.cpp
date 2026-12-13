// Aurora UI: HTTP client tests against a loopback TCP server.
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>

import std;
import aurora;

#include "aurora_test.inc"

namespace ui = aurora;

#include "http_loopback.inc"

TEST_CASE("network.http_get_loopback") {
    const WsaInit wsa;
    (void)wsa;
    LoopbackHttpServer server;
    REQUIRE(server.valid());
    const std::string url = "http://127.0.0.1:" + std::to_string(server.port()) + "/";
    const ui::Result<ui::HttpResponse> response = ui::HttpClient::get(url, 3000);
    REQUIRE(response.has_value());
    CHECK_EQ(response->status_code, 200);
    CHECK_EQ(response->body, std::string("ok"));
    CHECK(response->ok());
}

TEST_CASE("network.http_invalid_url") {
    const ui::Result<ui::HttpResponse> response = ui::HttpClient::get("", 100);
    CHECK(!response.has_value());
    const ui::Result<ui::HttpResponse> invalid = ui::HttpClient::get("not a url", 100);
    CHECK(!invalid.has_value());
}


TEST_CASE("network.http_defaults") {
    const ui::HttpRequest request;
    CHECK(!request.http2);
    CHECK(request.proxy.empty());
    CHECK(request.follow_redirects);
    CHECK(!request.ignore_certificate_errors);
    CHECK(request.proxy_username.empty());
    CHECK(request.proxy_password.empty());
    CHECK_EQ(request.timeout_ms, 10000);
}

TEST_CASE("network.http_async_loopback") {
    const WsaInit wsa;
    (void)wsa;
    LoopbackHttpServer server;
    REQUIRE(server.valid());
    ui::HttpRequest request;
    request.url = "http://127.0.0.1:" + std::to_string(server.port()) + "/";
    request.method = ui::HttpMethod::Get;
    request.timeout_ms = 3000;
    request.proxy = "direct";
    request.follow_redirects = false;
    const std::shared_ptr<ui::HttpRequestHandle> handle = ui::HttpClient::sendAsync(request);
    REQUIRE(handle != nullptr);
    int completion_count = 0;
    const auto owner = std::this_thread::get_id();
    const ui::ScopedConnection completion_connection =
        handle->completed.connect(
            [&completion_count, owner](const ui::Result<ui::HttpResponse>&) {
                CHECK(std::this_thread::get_id() == owner);
                ++completion_count;
            });
    const ui::Result<ui::HttpResponse> response = handle->wait();
    REQUIRE(response.has_value());
    CHECK_EQ(response->status_code, 200);
    CHECK_EQ(response->body, std::string("ok"));
    CHECK(!response->http_version.empty());
    CHECK(handle->isFinished());
    CHECK(!handle->isCancelled());
    if (ui::Application* application = ui::Application::instance(); application != nullptr) {
        // wait() guarantees a result, not that the dispatcher has already run.
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
        while (!completion_count && std::chrono::steady_clock::now() < deadline) {
            (void)application->processEvents();
            std::this_thread::yield();
        }
        CHECK_EQ(completion_count, 1);
    }
    (void)completion_connection;
}

TEST_CASE("network.http_async_cancel") {
    ui::HttpRequest request;
    request.url = "http://127.0.0.1:1/";
    request.timeout_ms = 50;
    const std::shared_ptr<ui::HttpRequestHandle> handle = ui::HttpClient::sendAsync(request);
    bool emitted = false;
    const ui::ScopedConnection connection = handle->completed.connect(
        [&emitted](const ui::Result<ui::HttpResponse>&) { emitted = true; });
    handle->cancel();
    CHECK(handle->isCancelled());
    (void)handle->wait();
    if (ui::Application* application = ui::Application::instance(); application != nullptr) {
        (void)application->processEvents();
    }
    CHECK(!emitted);
    (void)connection;
}

TEST_CASE("network.websocket_invalid") {
    ui::WebSocketClient websocket;
    CHECK(!websocket.connect("", 100));
    CHECK(!websocket.isOpen());
    CHECK(!websocket.connect("not a url", 100));
    CHECK(!websocket.sendText("hello"));
    const auto received = websocket.receiveText(50);
    CHECK(!received.has_value());
}
