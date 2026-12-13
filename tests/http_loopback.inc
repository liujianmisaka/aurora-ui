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
    explicit LoopbackHttpServer(std::function<void()> before_reply = {}, std::string body = "ok",
                                int status = 200)
        : before_reply_(std::move(before_reply)), body_(std::move(body)), status_(status) {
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
        if (before_reply_) {
            before_reply_();
        }
        if (status_ == 0) {
            ::closesocket(client);
            return;
        }
        const auto response = std::format(
            "HTTP/1.1 {} {}\r\nContent-Type: text/plain\r\nContent-Length: {}\r\n"
            "Connection: close\r\n\r\n{}", status_, status_ == 200 ? "OK" : "Unavailable", body_.size(), body_);
        (void)::send(client, response.data(), static_cast<int>(response.size()), 0);
        ::shutdown(client, SD_SEND);
        ::closesocket(client);
    }

    SOCKET listen_ = INVALID_SOCKET;
    int port_ = 0;
    std::function<void()> before_reply_;
    std::string body_;
    int status_;
    std::jthread thread_;
};

}  // namespace
