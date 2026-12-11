// Aurora UI: HTTP client tests against a loopback TCP server.
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>

import std;
import aurora;

#include "aurora_test.inc"

namespace ui = aurora;

namespace {

struct WsaInit {
    WsaInit() {
        WSADATA data{};
        (void)::WSAStartup(MAKEWORD(2, 2), &data);
    }
    ~WsaInit() { ::WSACleanup(); }
};

class LoopbackHttpServer {
public:
    LoopbackHttpServer() {
        listen_ = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        if (listen_ == INVALID_SOCKET) {
            return;
        }
        sockaddr_in address{};
        address.sin_family = AF_INET;
        address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        address.sin_port = 0;
        if (::bind(listen_, reinterpret_cast<const sockaddr*>(&address),
                   sizeof(address)) == SOCKET_ERROR) {
            ::closesocket(listen_);
            listen_ = INVALID_SOCKET;
            return;
        }
        int length = sizeof(address);
        if (::getsockname(listen_, reinterpret_cast<sockaddr*>(&address), &length) ==
            SOCKET_ERROR) {
            ::closesocket(listen_);
            listen_ = INVALID_SOCKET;
            return;
        }
        port_ = ntohs(address.sin_port);
        (void)::listen(listen_, 1);
        thread_ = std::jthread([this] { serveOne(); });
    }

    ~LoopbackHttpServer() {
        if (listen_ != INVALID_SOCKET) {
            ::closesocket(listen_);
        }
        thread_.request_stop();
        if (thread_.joinable()) {
            thread_.join();
        }
    }

    [[nodiscard]] bool valid() const noexcept { return listen_ != INVALID_SOCKET; }
    [[nodiscard]] int port() const noexcept { return port_; }

private:
    void serveOne() {
        SOCKET client = ::accept(listen_, nullptr, nullptr);
        if (client == INVALID_SOCKET) {
            return;
        }
        char buffer[1024]{};
        (void)::recv(client, buffer, sizeof(buffer), 0);
        const char response[] =
            "HTTP/1.1 200 OK\r\nContent-Type: text/plain\r\nContent-Length: 2\r\n"
            "Connection: close\r\n\r\nok";
        (void)::send(client, response, static_cast<int>(sizeof(response) - 1), 0);
        ::shutdown(client, SD_SEND);
        ::closesocket(client);
    }

    SOCKET listen_ = INVALID_SOCKET;
    int port_ = 0;
    std::jthread thread_;
};

}  // namespace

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
    bool completion_emitted = false;
    const ui::Connection completion_connection =
        handle->completed.connect(
            [&completion_emitted](const ui::Result<ui::HttpResponse>&) {
                completion_emitted = true;
            });
    const ui::Result<ui::HttpResponse> response = handle->wait();
    REQUIRE(response.has_value());
    CHECK_EQ(response->status_code, 200);
    CHECK_EQ(response->body, std::string("ok"));
    CHECK(!response->http_version.empty());
    CHECK(handle->isFinished());
    CHECK(!handle->isCancelled());
    if (ui::Application* application = ui::Application::instance(); application != nullptr) {
        (void)application->processEvents();
        CHECK(completion_emitted);
    }
    (void)completion_connection;
}

TEST_CASE("network.http_async_cancel") {
    ui::HttpRequest request;
    request.url = "http://127.0.0.1:1/";
    request.timeout_ms = 50;
    const std::shared_ptr<ui::HttpRequestHandle> handle = ui::HttpClient::sendAsync(request);
    bool emitted = false;
    const ui::Connection connection = handle->completed.connect(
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
