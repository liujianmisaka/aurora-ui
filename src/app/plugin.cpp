// Aurora UI: native plugin loading boundary.
module;

#include <windows.h>

module aurora.ui;

import std;
import :internal;

namespace aurora {

Result<PluginManifest> loadPluginManifest(const std::filesystem::path& file) {
    std::ifstream stream(file, std::ios::binary);
    if (!stream) {
        return std::unexpected(Error::make(ErrorCode::Io, "plugin manifest: cannot open file"));
    }
    PluginManifest manifest;
    std::string line;
    while (std::getline(stream, line)) {
        while (!line.empty() && (line.back() == '\r' || line.back() == '\n')) {
            line.pop_back();
        }
        const std::size_t separator = line.find('=');
        if (separator == std::string::npos) {
            continue;
        }
        const std::string key = line.substr(0, separator);
        const std::string value = line.substr(separator + 1);
        if (key == "name") {
            manifest.name = value;
        } else if (key == "version") {
            manifest.version = value;
        } else if (key == "entry") {
            manifest.entry = value;
        } else if (key == "abi") {
            try {
                manifest.abi_version = static_cast<std::uint32_t>(std::stoul(value));
            } catch (...) {
                return std::unexpected(
                    Error::make(ErrorCode::InvalidFormat, "plugin manifest: invalid abi"));
            }
        } else if (key == "dependencies") {
            std::size_t start = 0;
            while (start <= value.size()) {
                const std::size_t end = value.find(',', start);
                const std::string dependency =
                    value.substr(start, end == std::string::npos ? std::string::npos : end - start);
                if (!dependency.empty()) {
                    manifest.dependencies.push_back(dependency);
                }
                if (end == std::string::npos) {
                    break;
                }
                start = end + 1;
            }
        }
    }
    if (manifest.name.empty()) {
        return std::unexpected(
            Error::make(ErrorCode::InvalidFormat, "plugin manifest: missing name"));
    }
    return manifest;
}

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

Result<PluginDescriptor> Plugin::initialize(std::uint32_t host_abi_version,
                                           std::string_view entry) const {
    const auto init = reinterpret_cast<PluginInitFunction>(symbol(entry));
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


