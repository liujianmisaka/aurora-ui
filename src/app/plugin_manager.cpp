// Aurora UI: plugin ownership and hot-reload manager.
module aurora.ui;

import std;

namespace aurora {

Result<Plugin*> PluginManager::load(const std::filesystem::path& file) {
    const auto existing = std::find_if(plugins_.begin(), plugins_.end(),
                                       [&](const auto& plugin) { return plugin->path() == file; });
    if (existing != plugins_.end()) {
        return existing->get();
    }
    Result<Plugin> plugin = Plugin::load(file);
    if (!plugin) {
        return std::unexpected(plugin.error());
    }
    plugins_.push_back(std::make_unique<Plugin>(std::move(*plugin)));
    return plugins_.back().get();
}

bool PluginManager::unload(const std::filesystem::path& file) {
    const auto iterator = std::remove_if(plugins_.begin(), plugins_.end(),
                                         [&](const auto& plugin) { return plugin->path() == file; });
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
    while (!plugins_.empty()) plugins_.pop_back();
}

PluginHost::PluginHost(std::filesystem::path directory) : directory_(std::move(directory)) {}

namespace {
struct Package {
    PluginManifest manifest;
    std::filesystem::path dll;
};

struct Catalog {
    std::map<std::string, Package> packages;
    std::vector<std::string> order;
};

Result<Catalog> discover(const std::filesystem::path& directory) {
    Catalog catalog;
    std::error_code ec;
    constexpr std::string_view suffix = ".plugin.json";
    for (std::filesystem::directory_iterator it(directory, ec), end; !ec && it != end; it.increment(ec)) {
        if (!it->is_regular_file(ec)) {
            if (ec) break;
            continue;
        }
        const auto name = it->path().filename().string();
        if (!name.ends_with(suffix)) continue;
        auto manifest = loadPluginManifest(it->path());
        if (!manifest) return std::unexpected(manifest.error());
        const auto dll = directory / (name.substr(0, name.size() - suffix.size()) + ".dll");
        const auto key = manifest->name;
        if (!catalog.packages.emplace(key, Package{std::move(*manifest), dll}).second) {
            return std::unexpected(Error::make(ErrorCode::InvalidArgument, "duplicate plugin: " + key));
        }
    }
    if (ec) return std::unexpected(Error::make(ErrorCode::Io, "cannot scan plugin directory"));
    PluginResolver resolver;
    for (const auto& entry : catalog.packages) resolver.add(entry.second.manifest);
    auto order = resolver.resolve();
    if (!order) return std::unexpected(order.error());
    catalog.order = std::move(*order);
    return catalog;
}
}  // namespace

Result<std::vector<std::string>> PluginHost::loadAll() {
    auto catalog = discover(directory_);
    if (!catalog) return std::unexpected(catalog.error());
    for (const auto& entry : catalog->packages) {
        const auto& manifest = entry.second.manifest;
        if (manifest.abi_version != 1 || manifest.entry.empty()) {
            return std::unexpected(Error::make(ErrorCode::InvalidFormat, "incompatible plugin: " + manifest.name));
        }
    }
    // Release the old image before reloading the same DLL path. On failure
    // pending destroys the activated prefix in reverse dependency order.
    manager_.clear();
    PluginManager pending;
    for (const auto& name : catalog->order) {
        const auto& package = catalog->packages.at(name);
        auto plugin = pending.load(package.dll);
        if (!plugin) return std::unexpected(plugin.error());
        if (auto active = (*plugin)->activate(package.manifest); !active) {
            return std::unexpected(active.error());
        }
    }
    manager_ = std::move(pending);
    return std::move(catalog->order);
}

Result<std::vector<std::string>> PluginHost::reloadAll() { return loadAll(); }

Result<std::vector<std::string>> PluginHost::resolveAll() const {
    auto catalog = discover(directory_);
    if (!catalog) return std::unexpected(catalog.error());
    return std::move(catalog->order);
}

Plugin* PluginManager::at(std::size_t index) noexcept {
    return index < plugins_.size() ? plugins_[index].get() : nullptr;
}

const Plugin* PluginManager::at(std::size_t index) const noexcept {
    return index < plugins_.size() ? plugins_[index].get() : nullptr;
}

}  // namespace aurora


