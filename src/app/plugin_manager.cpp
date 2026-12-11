// Aurora UI: plugin ownership and hot-reload manager.
module aurora.ui;

import std;
import :internal;

namespace aurora {

Result<Plugin*> PluginManager::load(const std::filesystem::path& file) {
    const auto existing = std::find_if(plugins_.begin(), plugins_.end(),
                                       [&](const Plugin& plugin) { return plugin.path() == file; });
    if (existing != plugins_.end()) {
        return &*existing;
    }
    Result<Plugin> plugin = Plugin::load(file);
    if (!plugin) {
        return std::unexpected(plugin.error());
    }
    plugins_.push_back(std::move(*plugin));
    return &plugins_.back();
}

bool PluginManager::unload(const std::filesystem::path& file) {
    const auto iterator = std::remove_if(plugins_.begin(), plugins_.end(),
                                         [&](const Plugin& plugin) { return plugin.path() == file; });
    if (iterator == plugins_.end()) {
        return false;
    }
    plugins_.erase(iterator, plugins_.end());
    return true;
}

Result<Plugin*> PluginManager::reload(const std::filesystem::path& file) {
    (void)unload(file);
    return load(file);
}

void PluginManager::clear() {
    plugins_.clear();
}

PluginHost::PluginHost(std::filesystem::path directory) : directory_(std::move(directory)) {}

Result<std::vector<std::string>> PluginHost::loadAll() {
    manager_.clear();
    std::vector<std::pair<PluginManifest, std::filesystem::path>> packages;
    PluginResolver resolver;
    std::error_code error;
    std::filesystem::directory_iterator iterator(directory_, error);
    if (error) {
        return std::unexpected(Error::make(ErrorCode::Io, "cannot scan plugin directory"));
    }
    for (const std::filesystem::directory_entry& entry : iterator) {
        if (!entry.is_regular_file() || entry.path().extension() != ".json") {
            continue;
        }
        const std::string filename = entry.path().filename().string();
        if (filename.size() < std::string_view("plugin.json").size() ||
            filename.rfind("plugin.json") != filename.size() - std::string_view("plugin.json").size()) {
            continue;
        }
        Result<PluginManifest> manifest = loadPluginManifest(entry.path());
        if (!manifest.has_value()) {
            return std::unexpected(manifest.error());
        }
        std::filesystem::path dll = entry.path();
        const std::string suffix = "plugin.json";
        const std::string stem = filename.substr(0, filename.size() - suffix.size());
        dll = entry.path().parent_path() / (stem + "dll");
        resolver.add(*manifest);
        packages.emplace_back(std::move(*manifest), std::move(dll));
    }
    if (packages.empty()) {
        return std::vector<std::string>{};
    }
    Result<std::vector<std::string>> order = resolver.resolve();
    if (!order.has_value()) {
        return std::unexpected(order.error());
    }
    for (const std::string& name : *order) {
        const auto found = std::find_if(packages.begin(), packages.end(),
                                        [&](const auto& package) {
                                            return package.first.name == name;
                                        });
        if (found == packages.end()) {
            return std::unexpected(Error::make(ErrorCode::NotFound, "plugin package missing"));
        }
        Result<Plugin*> plugin = manager_.load(found->second);
        if (!plugin.has_value()) {
            return std::unexpected(plugin.error());
        }
    }
    return order;
}

Result<std::vector<std::string>> PluginHost::reloadAll() {
    return loadAll();
}

Result<std::vector<std::string>> PluginHost::resolveAll() const {
    PluginResolver resolver;
    std::error_code error;
    std::filesystem::directory_iterator iterator(directory_, error);
    if (error) {
        return std::unexpected(Error::make(ErrorCode::Io, "cannot scan plugin directory"));
    }
    for (const std::filesystem::directory_entry& entry : iterator) {
        if (!entry.is_regular_file() || entry.path().extension() != ".json") {
            continue;
        }
        const std::string filename = entry.path().filename().string();
        if (filename.size() < std::string_view("plugin.json").size() ||
            filename.rfind("plugin.json") !=
                filename.size() - std::string_view("plugin.json").size()) {
            continue;
        }
        Result<PluginManifest> manifest = loadPluginManifest(entry.path());
        if (!manifest.has_value()) {
            return std::unexpected(manifest.error());
        }
        resolver.add(std::move(*manifest));
    }
    return resolver.resolve();
}

Plugin* PluginManager::at(std::size_t index) noexcept {
    return index < plugins_.size() ? &plugins_[index] : nullptr;
}

const Plugin* PluginManager::at(std::size_t index) const noexcept {
    return index < plugins_.size() ? &plugins_[index] : nullptr;
}

}  // namespace aurora


