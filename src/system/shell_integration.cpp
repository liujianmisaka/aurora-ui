// Aurora UI: Windows shell integration helpers.
module;

#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shobjidl.h>

module aurora;

import std;
import :internal;

namespace aurora {

bool ShellIntegration::setAppUserModelId(std::string_view id) {
    if (id.empty()) {
        return false;
    }
    const std::wstring wide = utf8ToWide(id);
    return ::SetCurrentProcessExplicitAppUserModelID(wide.c_str()) == S_OK;
}

bool ShellIntegration::addRecentDocument(const std::filesystem::path& path) {
    if (path.empty()) {
        return false;
    }
    ::SHAddToRecentDocs(SHARD_PATHW, path.c_str());
    return true;
}

namespace {

ITaskbarList3* createTaskbarList() {
    ITaskbarList3* taskbar = nullptr;
    if (FAILED(::CoCreateInstance(CLSID_TaskbarList, nullptr, CLSCTX_INPROC_SERVER,
                                  IID_PPV_ARGS(&taskbar))) ||
        taskbar == nullptr) {
        return nullptr;
    }
    if (FAILED(taskbar->HrInit())) {
        taskbar->Release();
        return nullptr;
    }
    return taskbar;
}

}  // namespace

bool ShellIntegration::setTaskbarProgress(void* window_handle, float progress) {
    if (window_handle == nullptr) {
        return false;
    }
    ITaskbarList3* taskbar = createTaskbarList();
    if (taskbar == nullptr) {
        return false;
    }
    const float clamped = std::clamp(progress, 0.0f, 1.0f);
    const ULONGLONG completed = static_cast<ULONGLONG>(clamped * 1000.0f);
    const HRESULT result = taskbar->SetProgressValue(static_cast<HWND>(window_handle), completed,
                                                     1000);
    taskbar->Release();
    return SUCCEEDED(result);
}

bool ShellIntegration::clearTaskbarProgress(void* window_handle) {
    if (window_handle == nullptr) {
        return false;
    }
    ITaskbarList3* taskbar = createTaskbarList();
    if (taskbar == nullptr) {
        return false;
    }
    const HRESULT result = taskbar->SetProgressState(static_cast<HWND>(window_handle),
                                                     TBPF_NOPROGRESS);
    taskbar->Release();
    return SUCCEEDED(result);
}

}  // namespace aurora
