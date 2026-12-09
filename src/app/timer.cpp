// Aurora module implementation unit: defines exported entities of module aurora.
module;

#include <windows.h>
#include <objidl.h>
#include <gdiplus.h>
#include <dwmapi.h>
#include <windowsx.h>
#include <shellapi.h>
#include <uxtheme.h>
#include <imm.h>
#include <objbase.h>

module aurora.ui;

import std;
import :internal;

namespace aurora {

namespace {

// Thread timers are identified by the SetTimer return value. UI code is single
// threaded, so a plain map is sufficient.
std::unordered_map<std::uintptr_t, Timer*>& timerRegistry() {
    // Intentionally leaked: a static Timer may be destroyed after function-local
    // statics during process teardown, and stop() must still reach the map.
    static auto* registry = new std::unordered_map<std::uintptr_t, Timer*>();
    return *registry;
}

void CALLBACK timerProc(HWND /*window*/, UINT /*message*/, UINT_PTR timer_id, DWORD /*system_time*/) {
    auto& registry = timerRegistry();
    const auto iterator = registry.find(static_cast<std::uintptr_t>(timer_id));
    if (iterator == registry.end()) {
        return;
    }
    Timer* timer = iterator->second;
    if (timer->isSingleShot()) {
        timer->stop();
    }
    timer->timeout.emit();
}

}  // namespace

Timer::Timer() = default;

Timer::~Timer() {
    stop();
}

void Timer::start(std::chrono::milliseconds interval) {
    stop();
    if (interval.count() <= 0) {
        return;
    }
    interval_ = interval;
    const UINT_PTR timer_id = ::SetTimer(nullptr, 0, static_cast<UINT>(interval.count()), &timerProc);
    if (timer_id != 0) {
        id_ = static_cast<std::uintptr_t>(timer_id);
        timerRegistry()[id_] = this;
    }
}

void Timer::stop() {
    if (id_ == 0) {
        return;
    }
    ::KillTimer(nullptr, static_cast<UINT_PTR>(id_));
    timerRegistry().erase(id_);
    id_ = 0;
}

}  // namespace aurora
