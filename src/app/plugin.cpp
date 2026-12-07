// Aurora UI: native plugin loading boundary.
module;

#include <windows.h>

module aurora;

import std;
import :internal;

namespace aurora {

Plugin::~Plugin() {
    if (handle_ != nullptr) {
        ::FreeLibrary(static_cast<HMODULE>(handle_));
    }
}

Plugin::Plugin(Plugin&& other) noexcept
    : handle_(std::exchange(other.handle_, nullptr)), path_(std::move(other.path_)) {}

Plugin& Plugin::operator=(Plugin&& other) noexcept {
    if (this != &other) {
        if (handle_ != nullptr) {
            ::FreeLibrary(static_cast<HMODULE>(handle_));
        }
        handle_ = std::exchange(other.handle_, nullptr);
        path_ = std::move(other.path_);
    }
    return *this;
}

Result<Plugin> Plugin::load(const std::filesystem::path& file) {
    if (file.empty()) {
        return std::unexpected(Error::make(ErrorCode::InvalidArgument, "plugin: empty path"));
    }
    HMODULE handle = ::LoadLibraryW(file.c_str());
    if (handle == nullptr) {
        return std::unexpected(Error::fromWin32("LoadLibrary"));
    }
    Plugin plugin;
    plugin.handle_ = handle;
    plugin.path_ = file;
    return plugin;
}

Result<PluginDescriptor> Plugin::initialize(std::uint32_t host_abi_version) const {
    const auto init = reinterpret_cast<PluginInitFunction>(symbol("aurora_plugin_init"));
    if (init == nullptr) {
        return std::unexpected(
            Error::make(ErrorCode::NotFound, "plugin: missing aurora_plugin_init"));
    }
    const PluginDescriptor* descriptor = init(host_abi_version);
    if (descriptor == nullptr || descriptor->abi_version != host_abi_version) {
        return std::unexpected(
            Error::make(ErrorCode::InvalidFormat, "plugin: ABI version mismatch"));
    }
    return *descriptor;
}

void* Plugin::symbol(std::string_view name) const {
    if (handle_ == nullptr || name.empty()) {
        return nullptr;
    }
    return reinterpret_cast<void*>(
        ::GetProcAddress(static_cast<HMODULE>(handle_), std::string(name).c_str()));
}

}  // namespace aurora

