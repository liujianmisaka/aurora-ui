// Aurora UI: optional UI-thread task dispatcher.
module aurora.core;

import std;

namespace aurora {

namespace {

std::mutex g_dispatcher_mutex;
std::function<void(UiTask)> g_dispatcher;

}  // namespace

void setUiTaskDispatcher(std::function<void(UiTask)> dispatcher) {
    const std::lock_guard lock(g_dispatcher_mutex);
    g_dispatcher = std::move(dispatcher);
}

bool postToUiThread(UiTask task) {
    if (!task) {
        return true;
    }
    std::function<void(UiTask)> dispatcher;
    {
        const std::lock_guard lock(g_dispatcher_mutex);
        dispatcher = g_dispatcher;
    }
    if (!dispatcher) {
        return false;
    }
    dispatcher(std::move(task));
    return true;
}

}  // namespace aurora
