// Aurora UI: WinHTTP WebSocket client.
module;

#include <windows.h>
#include <winhttp.h>

module aurora.network;

import std;
import aurora.core;

namespace aurora {

struct WebSocketClient::Impl {
    HINTERNET session = nullptr;
    HINTERNET connection = nullptr;
    HINTERNET request = nullptr;
    HINTERNET websocket = nullptr;

    void close() {
        if (websocket != nullptr) {
            (void)::WinHttpWebSocketClose(websocket, WINHTTP_WEB_SOCKET_SUCCESS_CLOSE_STATUS,
                                          nullptr, 0);
            ::WinHttpCloseHandle(websocket);
            websocket = nullptr;
        }
        if (request != nullptr) {
            ::WinHttpCloseHandle(request);
            request = nullptr;
        }
        if (connection != nullptr) {
            ::WinHttpCloseHandle(connection);
            connection = nullptr;
        }
        if (session != nullptr) {
            ::WinHttpCloseHandle(session);
            session = nullptr;
        }
    }
};

WebSocketClient::WebSocketClient() : impl_(std::make_unique<Impl>()) {}

WebSocketClient::~WebSocketClient() {
    close();
}

bool WebSocketClient::connect(std::string url, int timeout_ms) {
    close();
    if (url.empty()) {
        return false;
    }
    const std::wstring wide_url = utf8ToWide(url);
    URL_COMPONENTS components{};
    components.dwStructSize = sizeof(components);
    components.dwHostNameLength = static_cast<DWORD>(-1);
    components.dwUrlPathLength = static_cast<DWORD>(-1);
    components.dwExtraInfoLength = static_cast<DWORD>(-1);
    if (::WinHttpCrackUrl(wide_url.c_str(), static_cast<DWORD>(wide_url.size()), 0,
                          &components) == FALSE) {
        return false;
    }
    if (components.dwHostNameLength == 0 ||
        components.dwHostNameLength == static_cast<DWORD>(-1)) {
        return false;
    }
    impl_->session = ::WinHttpOpen(L"Aurora UI WebSocket/0.5", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                                   WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (impl_->session == nullptr) {
        close();
        return false;
    }
    (void)::WinHttpSetTimeouts(impl_->session, timeout_ms, timeout_ms, timeout_ms, timeout_ms);
    const std::wstring host(components.lpszHostName, components.dwHostNameLength);
    impl_->connection =
        ::WinHttpConnect(impl_->session, host.c_str(), components.nPort, 0);
    if (impl_->connection == nullptr) {
        close();
        return false;
    }
    std::wstring path = components.lpszUrlPath != nullptr
                            ? std::wstring(components.lpszUrlPath, components.dwUrlPathLength)
                            : std::wstring(L"/");
    if (components.lpszExtraInfo != nullptr && components.dwExtraInfoLength > 0) {
        path.append(components.lpszExtraInfo, components.dwExtraInfoLength);
    }
    impl_->request = ::WinHttpOpenRequest(impl_->connection, L"GET", path.c_str(), nullptr,
                                          WINHTTP_NO_REFERER,
                                          WINHTTP_DEFAULT_ACCEPT_TYPES,
                                          components.nScheme == INTERNET_SCHEME_HTTPS
                                              ? WINHTTP_FLAG_SECURE
                                              : 0);
    if (impl_->request == nullptr) {
        close();
        return false;
    }
    BOOL upgrade = TRUE;
    if (::WinHttpSetOption(impl_->request, WINHTTP_OPTION_UPGRADE_TO_WEB_SOCKET, &upgrade,
                           sizeof(upgrade)) == FALSE ||
        ::WinHttpSendRequest(impl_->request, WINHTTP_NO_ADDITIONAL_HEADERS, 0,
                             WINHTTP_NO_REQUEST_DATA, 0, 0, 0) == FALSE ||
        ::WinHttpReceiveResponse(impl_->request, nullptr) == FALSE) {
        close();
        return false;
    }
    impl_->websocket = ::WinHttpWebSocketCompleteUpgrade(impl_->request, 0);
    if (impl_->websocket == nullptr) {
        close();
        return false;
    }
    ::WinHttpCloseHandle(impl_->request);
    impl_->request = nullptr;
    return true;
}

bool WebSocketClient::sendText(std::string_view text) {
    if (impl_->websocket == nullptr) {
        return false;
    }
    return ::WinHttpWebSocketSend(impl_->websocket, WINHTTP_WEB_SOCKET_UTF8_MESSAGE_BUFFER_TYPE,
                                  const_cast<char*>(text.data()),
                                  static_cast<DWORD>(text.size())) == ERROR_SUCCESS;
}

Result<std::string> WebSocketClient::receiveText(int timeout_ms) {
    if (impl_->websocket == nullptr) {
        return std::unexpected(Error::make(ErrorCode::InvalidArgument, "websocket is not open"));
    }
    if (timeout_ms > 0) {
        (void)::WinHttpSetTimeouts(impl_->session, timeout_ms, timeout_ms, timeout_ms, timeout_ms);
    }
    std::string message;
    char buffer[4096];
    for (;;) {
        DWORD received = 0;
        WINHTTP_WEB_SOCKET_BUFFER_TYPE type{};
        const DWORD result = ::WinHttpWebSocketReceive(impl_->websocket, buffer, sizeof(buffer),
                                                       &received, &type);
        if (result != ERROR_SUCCESS) {
            return std::unexpected(Error::make(ErrorCode::Io, "WebSocket receive failed"));
        }
        if (type == WINHTTP_WEB_SOCKET_CLOSE_BUFFER_TYPE) {
            return std::unexpected(Error::make(ErrorCode::Io, "WebSocket closed"));
        }
        message.append(buffer, received);
        if (type == WINHTTP_WEB_SOCKET_UTF8_MESSAGE_BUFFER_TYPE) {
            return message;
        }
    }
}

void WebSocketClient::close() {
    if (impl_ != nullptr) {
        impl_->close();
    }
}

bool WebSocketClient::isOpen() const noexcept {
    return impl_ != nullptr && impl_->websocket != nullptr;
}

}  // namespace aurora
