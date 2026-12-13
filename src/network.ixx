// Aurora UI module partition: HTTP client (WinHTTP).
export module aurora.network;

import std;
import aurora.core;

export {
namespace aurora {

enum class HttpMethod : std::uint8_t { Get, Post, Put, Delete };

struct HttpHeader {
    std::string name;
    std::string value;
};

struct HttpRequest {
    std::string url;
    HttpMethod method = HttpMethod::Get;
    std::vector<HttpHeader> headers;
    std::string body;
    int timeout_ms = 10000;

    // Opt-in HTTP/2 ALPN on HTTPS; WinHTTP falls back to HTTP/1.1 if the server
    // does not negotiate it. Proxy is empty for WinHTTP defaults, "direct" to
    // bypass configured proxies, or an explicit "host:port" proxy.
    bool http2 = false;
    std::string proxy;
    bool follow_redirects = true;

    // Development-only opt-in. When true, TLS certificate validation failures
    // are ignored. Never enable this for production traffic.
    bool ignore_certificate_errors = false;

    // Optional proxy credentials; only used when proxy is an explicit host:port.
    std::string proxy_username;
    std::string proxy_password;
};

struct HttpResponse {
    int status_code = 0;
    std::string http_version;
    std::string body;
    std::vector<HttpHeader> headers;

    [[nodiscard]] bool ok() const noexcept { return status_code >= 200 && status_code < 300; }
};

// Synchronous HTTP client backed by WinHTTP. TLS is verified by the system
// certificate store; proxy configuration follows the WinHTTP defaults.
class HttpClient {
public:
    static Result<HttpResponse> send(const HttpRequest& request);

    static Result<HttpResponse> get(std::string url, int timeout_ms = 10000);

    static Result<HttpResponse> post(std::string url, std::string body,
                                     std::string content_type = "application/json",
                                     int timeout_ms = 10000);

    // Captures the current dispatcher. With Application, connect on the UI
    // thread before pumping. Without a dispatcher, use wait()/result() only:
    // the worker can emit before sendAsync returns. Signal is single-threaded.
    static std::shared_ptr<class HttpRequestHandle> sendAsync(HttpRequest request);
};

class HttpRequestHandle {
public:
    HttpRequestHandle(const HttpRequestHandle&) = delete;
    HttpRequestHandle& operator=(const HttpRequestHandle&) = delete;

    // Suppress delivery if cancellation wins the final check before emit.
    // This does not interrupt WinHTTP, retract a slot or erase a saved result.
    void cancel();
    [[nodiscard]] bool isCancelled() const noexcept;
    [[nodiscard]] bool isFinished() const;
    // Wait for a saved result only. Notification may not be enqueued yet.
    // Do not block the UI thread waiting for I/O.
    [[nodiscard]] Result<HttpResponse> wait();
    [[nodiscard]] std::optional<Result<HttpResponse>> result() const;

    Signal<void(Result<HttpResponse>)> completed;

private:
    friend class HttpClient;
    HttpRequestHandle() = default;
    struct State;
    std::shared_ptr<State> state_ = std::make_shared<State>();
};

// Synchronous WinHTTP WebSocket client. connect() performs the HTTP upgrade;
// sendText()/receiveText() exchange UTF-8 messages.
class WebSocketClient {
public:
    WebSocketClient();
    ~WebSocketClient();

    WebSocketClient(const WebSocketClient&) = delete;
    WebSocketClient& operator=(const WebSocketClient&) = delete;

    bool connect(std::string url, int timeout_ms = 10000);
    bool sendText(std::string_view text);
    [[nodiscard]] Result<std::string> receiveText(int timeout_ms = 10000);
    void close();
    [[nodiscard]] bool isOpen() const noexcept;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace aurora
}

