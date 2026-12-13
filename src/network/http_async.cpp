// Aurora UI: async HTTP handle.
module;

#include <windows.h>
#include <winhttp.h>

module aurora.network;

import std;
import aurora.core;

#include "../detail/ui_dispatch.inc"

namespace aurora {

struct HttpRequestHandle::State {
    mutable std::mutex mutex;
    std::condition_variable ready;
    std::optional<Result<HttpResponse>> value;
    bool done = false;
    std::atomic<bool> cancelled{false};
};

void HttpRequestHandle::cancel() {
    state_->cancelled.store(true);
}

bool HttpRequestHandle::isCancelled() const noexcept {
    return state_->cancelled.load();
}

bool HttpRequestHandle::isFinished() const {
    std::lock_guard lock(state_->mutex);
    return state_->done;
}

Result<HttpResponse> HttpRequestHandle::wait() {
    std::unique_lock lock(state_->mutex);
    state_->ready.wait(lock, [this] { return state_->done; });
    if (!state_->value.has_value()) {
        return std::unexpected(Error::make(ErrorCode::Unknown, "request produced no result"));
    }
    return *state_->value;
}

std::optional<Result<HttpResponse>> HttpRequestHandle::result() const {
    std::lock_guard lock(state_->mutex);
    return state_->value;
}

std::shared_ptr<HttpRequestHandle> HttpClient::sendAsync(HttpRequest request) {
    auto handle = std::shared_ptr<HttpRequestHandle>(new HttpRequestHandle());
    const std::shared_ptr<HttpRequestHandle::State> state = handle->state_;
    std::thread([state, request = std::move(request), handle,
                 dispatch = detail::captureUiDispatcher()]() mutable {
        Result<HttpResponse> response = [&]() -> Result<HttpResponse> {
            if (state->cancelled.load()) {
                return std::unexpected(Error::make(ErrorCode::InvalidArgument, "request cancelled"));
            }
            auto sent = HttpClient::send(request);
            if (state->cancelled.load()) {
                return std::unexpected(Error::make(ErrorCode::InvalidArgument, "request cancelled"));
            }
            return sent;
        }();
        {
            std::lock_guard lock(state->mutex);
            state->value = response;
            state->done = true;
        }
        // Completion publishes the result independently of the dispatcher.
        // A queued task can be delayed, discarded, or invoke a blocking slot.
        state->ready.notify_all();
        const auto deliver = [state, handle, response] {
            if (!state->cancelled.load()) {
                handle->completed.emit(response);
            }
        };
        if (dispatch) {
            dispatch(deliver);
        } else {
            deliver();
        }
    }).detach();
    return handle;
}

}  // namespace aurora
