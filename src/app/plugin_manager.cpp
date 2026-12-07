// Aurora UI: plugin ownership and hot-reload manager.
module aurora;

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

Plugin* PluginManager::at(std::size_t index) noexcept {
    return index < plugins_.size() ? &plugins_[index] : nullptr;
}

const Plugin* PluginManager::at(std::size_t index) const noexcept {
    return index < plugins_.size() ? &plugins_[index] : nullptr;
}

}  // namespace aurora
