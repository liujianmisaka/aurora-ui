// Aurora UI module partition: HTTP client (WinHTTP).
export module aurora:network;

import std;
import :core;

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
};

struct HttpResponse {
    int status_code = 0;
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
};

}  // namespace aurora
}
