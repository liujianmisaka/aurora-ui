// Aurora UI: optional UI-thread task dispatcher.
module aurora.core;

import std;

#include "../detail/ui_dispatch.inc"

namespace aurora {

namespace {

std::mutex g_dispatcher_mutex;
std::function<void(UiTask)> g_dispatcher;

}  // namespace

void setUiTaskDispatcher(std::function<void(UiTask)> dispatcher) {
    const std::lock_guard lock(g_dispatcher_mutex);
    g_dispatcher = std::move(dispatcher);
}

std::function<void(UiTask)> detail::captureUiDispatcher() {
    const std::lock_guard lock(g_dispatcher_mutex);
    return g_dispatcher;
}

bool postToUiThread(UiTask task) {
    if (!task) {
        return true;
    }
    auto dispatcher = detail::captureUiDispatcher();
    if (!dispatcher) {
        return false;
    }
    dispatcher(std::move(task));
    return true;
}

}  // namespace aurora
