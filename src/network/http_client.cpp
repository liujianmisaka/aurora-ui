// Aurora UI: WinHTTP-backed HttpClient implementation.
module;

#include <windows.h>
#include <winhttp.h>

module aurora.network;

import std;
import aurora.core;

namespace aurora {

namespace {

struct InternetHandleCloser {
    void operator()(HINTERNET handle) const noexcept {
        if (handle != nullptr) {
            ::WinHttpCloseHandle(handle);
        }
    }
};

using InternetHandle = std::unique_ptr<void, InternetHandleCloser>;

std::wstring methodVerb(HttpMethod method) {
    switch (method) {
        case HttpMethod::Post:
            return L"POST";
        case HttpMethod::Put:
            return L"PUT";
        case HttpMethod::Delete:
            return L"DELETE";
        case HttpMethod::Get:
        default:
            return L"GET";
    }
}

}  // namespace

Result<HttpResponse> HttpClient::send(const HttpRequest& request) {
    if (request.url.empty()) {
        return std::unexpected(Error::make(ErrorCode::InvalidArgument, "HTTP URL is empty"));
    }
    const std::wstring wide_url = utf8ToWide(request.url);
    URL_COMPONENTS components{};
    components.dwStructSize = sizeof(components);
    components.dwHostNameLength = static_cast<DWORD>(-1);
    components.dwUrlPathLength = static_cast<DWORD>(-1);
    components.dwExtraInfoLength = static_cast<DWORD>(-1);
    if (::WinHttpCrackUrl(wide_url.c_str(), static_cast<DWORD>(wide_url.size()), 0,
                          &components) == FALSE) {
        return std::unexpected(Error::fromWin32("WinHttpCrackUrl"));
    }
    if (components.dwHostNameLength == 0 || components.dwHostNameLength == static_cast<DWORD>(-1)) {
        return std::unexpected(Error::make(ErrorCode::InvalidArgument, "HTTP URL has no host"));
    }
    InternetHandle session(::WinHttpOpen(L"Aurora UI HttpClient/0.6",
                                         WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                                         WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0));
    if (session == nullptr) {
        return std::unexpected(Error::fromWin32("WinHttpOpen"));
    }
    if (!request.proxy.empty()) {
        WINHTTP_PROXY_INFO proxy{};
        proxy.dwAccessType = request.proxy == "direct" ? WINHTTP_ACCESS_TYPE_NO_PROXY
                                                       : WINHTTP_ACCESS_TYPE_NAMED_PROXY;
        std::wstring proxy_wide;
        if (request.proxy != "direct") {
            proxy_wide = utf8ToWide(request.proxy);
            proxy.lpszProxy = proxy_wide.data();
        }
        if (::WinHttpSetOption(session.get(), WINHTTP_OPTION_PROXY, &proxy,
                               sizeof(proxy)) == FALSE) {
            return std::unexpected(Error::fromWin32("WinHttpSetOption(proxy)"));
        }
        if (request.proxy != "direct" &&
            (!request.proxy_username.empty() || !request.proxy_password.empty())) {
            const std::wstring user = utf8ToWide(request.proxy_username);
            const std::wstring password = utf8ToWide(request.proxy_password);
            (void)::WinHttpSetCredentials(session.get(), WINHTTP_AUTH_TARGET_PROXY,
                                          WINHTTP_AUTH_SCHEME_BASIC, user.c_str(),
                                          password.c_str(), nullptr);
        }
    }
    const int timeout = std::max(100, request.timeout_ms);
    (void)::WinHttpSetTimeouts(session.get(), timeout, timeout, timeout, timeout);
    const std::wstring host(components.lpszHostName, components.dwHostNameLength);
    InternetHandle connection(
        ::WinHttpConnect(session.get(), host.c_str(), components.nPort, 0));
    if (connection == nullptr) {
        return std::unexpected(Error::fromWin32("WinHttpConnect"));
    }
    const bool secure = components.nScheme == INTERNET_SCHEME_HTTPS;
    std::wstring path;
    if (components.lpszUrlPath != nullptr) {
        path.assign(components.lpszUrlPath, components.dwUrlPathLength);
        if (path.empty()) {
            path = L"/";
        }
        if (components.lpszExtraInfo != nullptr && components.dwExtraInfoLength > 0) {
            path.append(components.lpszExtraInfo, components.dwExtraInfoLength);
        }
    } else {
        path = L"/";
    }
    const std::wstring verb = methodVerb(request.method);
    InternetHandle http_request(::WinHttpOpenRequest(
        connection.get(), verb.c_str(), path.c_str(), nullptr, WINHTTP_NO_REFERER,
        WINHTTP_DEFAULT_ACCEPT_TYPES, secure ? WINHTTP_FLAG_SECURE : 0));
    if (http_request == nullptr) {
        return std::unexpected(Error::fromWin32("WinHttpOpenRequest"));
    }
    if (request.http2 && secure) {
        DWORD protocols = WINHTTP_PROTOCOL_FLAG_HTTP2;
        (void)::WinHttpSetOption(http_request.get(), WINHTTP_OPTION_ENABLE_HTTP_PROTOCOL,
                                 &protocols, sizeof(protocols));
    }
    if (request.ignore_certificate_errors && secure) {
        DWORD security_flags = SECURITY_FLAG_IGNORE_UNKNOWN_CA |
                               SECURITY_FLAG_IGNORE_CERT_CN_INVALID |
                               SECURITY_FLAG_IGNORE_CERT_DATE_INVALID |
                               SECURITY_FLAG_IGNORE_CERT_WRONG_USAGE;
        (void)::WinHttpSetOption(http_request.get(), WINHTTP_OPTION_SECURITY_FLAGS,
                                 &security_flags, sizeof(security_flags));
    }
    if (!request.follow_redirects) {
        DWORD disabled = WINHTTP_DISABLE_REDIRECTS;
        (void)::WinHttpSetOption(http_request.get(), WINHTTP_OPTION_DISABLE_FEATURE,
                                 &disabled, sizeof(disabled));
    }
    for (const HttpHeader& header : request.headers) {
        const std::wstring line = utf8ToWide(header.name + ": " + header.value);
        (void)::WinHttpAddRequestHeaders(http_request.get(), line.c_str(),
                                         static_cast<DWORD>(line.size()),
                                         WINHTTP_ADDREQ_FLAG_ADD | WINHTTP_ADDREQ_FLAG_REPLACE);
    }
    const DWORD body_size = static_cast<DWORD>(request.body.size());
    if (::WinHttpSendRequest(http_request.get(), WINHTTP_NO_ADDITIONAL_HEADERS, 0,
                             body_size == 0 ? WINHTTP_NO_REQUEST_DATA
                                            : const_cast<char*>(request.body.data()),
                             body_size, body_size, 0) == FALSE) {
        return std::unexpected(Error::fromWin32("WinHttpSendRequest"));
    }
    if (::WinHttpReceiveResponse(http_request.get(), nullptr) == FALSE) {
        return std::unexpected(Error::fromWin32("WinHttpReceiveResponse"));
    }
    HttpResponse response;
    DWORD status_code = 0;
    DWORD status_size = sizeof(status_code);
    if (::WinHttpQueryHeaders(http_request.get(),
                              WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                              WINHTTP_HEADER_NAME_BY_INDEX, &status_code, &status_size,
                              WINHTTP_NO_HEADER_INDEX) != FALSE) {
        response.status_code = static_cast<int>(status_code);
    }
    wchar_t version_buffer[64]{};
    DWORD version_size = sizeof(version_buffer);
    if (::WinHttpQueryHeaders(http_request.get(), WINHTTP_QUERY_VERSION,
                              WINHTTP_HEADER_NAME_BY_INDEX, version_buffer, &version_size,
                              WINHTTP_NO_HEADER_INDEX) != FALSE) {
        response.http_version = wideToUtf8(version_buffer);
    }
    while (true) {
        DWORD available = 0;
        if (::WinHttpQueryDataAvailable(http_request.get(), &available) == FALSE) {
            return std::unexpected(Error::fromWin32("WinHttpQueryDataAvailable"));
        }
        if (available == 0) {
            break;
        }
        std::string chunk(available, '\0');
        DWORD read = 0;
        if (::WinHttpReadData(http_request.get(), chunk.data(), available, &read) == FALSE) {
            return std::unexpected(Error::fromWin32("WinHttpReadData"));
        }
        chunk.resize(read);
        response.body += chunk;
    }
    return response;
}

Result<HttpResponse> HttpClient::get(std::string url, int timeout_ms) {
    HttpRequest request;
    request.url = std::move(url);
    request.method = HttpMethod::Get;
    request.timeout_ms = timeout_ms;
    return send(request);
}

Result<HttpResponse> HttpClient::post(std::string url, std::string body,
                                      std::string content_type, int timeout_ms) {
    HttpRequest request;
    request.url = std::move(url);
    request.method = HttpMethod::Post;
    request.body = std::move(body);
    request.headers.push_back(HttpHeader{"Content-Type", std::move(content_type)});
    request.timeout_ms = timeout_ms;
    return send(request);
}

}  // namespace aurora
