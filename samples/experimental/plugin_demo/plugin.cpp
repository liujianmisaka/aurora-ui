// Aurora UI P8 sample plugin DLL.
//
// Builds without importing the C++ module ABI: the plugin only returns a
// POD descriptor through the stable C entry point.
#include <cstdint>

#if defined(_WIN32)
#define AURORA_PLUGIN_EXPORT __declspec(dllexport)
#else
#define AURORA_PLUGIN_EXPORT
#endif

namespace {

struct PluginDescriptor {
    std::uint32_t abi_version;
    const char* name;
    const char* version;
};

PluginDescriptor descriptor{1, "aurora-sample-plugin", "1.0.0"};

}  // namespace

extern "C" AURORA_PLUGIN_EXPORT const PluginDescriptor* aurora_plugin_init(
    std::uint32_t host_abi_version) {
    if (host_abi_version < 1) {
        return nullptr;
    }
    return &descriptor;
}

// Optional lifecycle entry points. The host can supply counters to verify order.
namespace {
int* trace = nullptr;
}

extern "C" AURORA_PLUGIN_EXPORT void aurora_sample_trace(int* destination) noexcept {
    trace = destination;
}
extern "C" AURORA_PLUGIN_EXPORT void aurora_plugin_stop() noexcept {
    if (trace) *trace = *trace * 10 + 1;
}
extern "C" AURORA_PLUGIN_EXPORT void aurora_plugin_shutdown() noexcept {
    if (trace) *trace = *trace * 10 + 3;
    trace = nullptr;
}
