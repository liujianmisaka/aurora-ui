// Aurora UI: DXGI adapter enumeration for multi-GPU diagnostics.
module;

#include <windows.h>
#include <dxgi1_2.h>

module aurora.ui;

import std;
import :internal;

namespace aurora {

std::vector<GpuAdapterInfo> enumerateGpuAdapters() {
    IDXGIFactory1* factory = nullptr;
    if (FAILED(::CreateDXGIFactory1(IID_PPV_ARGS(&factory))) || factory == nullptr) {
        return {};
    }
    std::vector<GpuAdapterInfo> adapters;
    for (UINT index = 0;; ++index) {
        IDXGIAdapter1* adapter = nullptr;
        if (factory->EnumAdapters1(index, &adapter) == DXGI_ERROR_NOT_FOUND) {
            break;
        }
        if (adapter == nullptr) {
            break;
        }
        DXGI_ADAPTER_DESC1 description{};
        if (SUCCEEDED(adapter->GetDesc1(&description))) {
            const std::wstring_view name(description.Description);
            adapters.push_back(GpuAdapterInfo{
                .name = wideToUtf8(name),
                .dedicated_video_memory = description.DedicatedVideoMemory,
                .shared_system_memory = description.SharedSystemMemory,
                .software = (description.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) != 0,
            });
        }
        adapter->Release();
    }
    factory->Release();
    return adapters;
}

}  // namespace aurora
