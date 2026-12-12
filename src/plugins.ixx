// Plugin contracts do not require a window or a concrete widget type.
module;
#include <cstddef>
export module aurora.ui:plugins;

import std;
import aurora.core;

export namespace aurora {

// Text plugin manifest:
//   name=my-plugin
//   version=1.2.0
//   entry=aurora_plugin_init
//   abi=1
//   dependencies=a,b
struct PluginManifest {
    std::string name;
    std::string version;
    std::string entry = "aurora_plugin_init";
    std::uint32_t abi_version = 1;
    std::vector<std::string> dependencies;
};

[[nodiscard]] Result<PluginManifest> loadPluginManifest(const std::filesystem::path& file);

struct SemanticVersion {
    int major = 0;
    int minor = 0;
    int patch = 0;

    [[nodiscard]] static Result<SemanticVersion> parse(std::string_view text);
    [[nodiscard]] std::string toString() const;
    [[nodiscard]] bool satisfies(std::string_view range) const;

    auto operator<=>(const SemanticVersion&) const = default;
};

// Dependency string syntax: "name", "name>=1.2.0", "name<2.0.0", "name=1.2.3".
struct PluginDependency {
    std::string name;
    std::string version_range;

    [[nodiscard]] static Result<PluginDependency> parse(std::string_view text);
};

// Resolves plugin manifests into a dependency-first load order, validating
// duplicates, missing dependencies, version ranges and cycles.
class PluginResolver {
public:
    void add(PluginManifest manifest);
    void clear();
    [[nodiscard]] std::size_t count() const noexcept { return manifests_.size(); }

    Result<std::vector<std::string>> resolve() const;

private:
    std::vector<PluginManifest> manifests_;
};

// Minimal native plugin boundary: loads a DLL and resolves C symbols through
// the stable aurora.abi-style entry points. The handle is owned.
struct PluginDescriptor {
    std::uint32_t abi_version = 0;
    const char* name = nullptr;
    const char* version = nullptr;
};

static_assert(std::is_standard_layout_v<PluginDescriptor>);
static_assert(std::is_trivially_copyable_v<PluginDescriptor>);
static_assert(offsetof(PluginDescriptor, abi_version) == 0);
static_assert(offsetof(PluginDescriptor, name) == 8);
static_assert(offsetof(PluginDescriptor, version) == 16);

// C entry point a plugin DLL may export:
//   extern "C" AURORA_PLUGIN_API const PluginDescriptor*
//   aurora_plugin_init(uint32_t host_abi_version);
using PluginInitFunction = const PluginDescriptor* (*)(std::uint32_t host_abi_version);

// In-process services. Factories own or borrow the service; callers receive
// a borrow valid at most until replacement, clear or plugin unload.
class ServiceRegistry {
public:
    using Factory = std::move_only_function<void*()>;
    void registerService(std::string name, Factory factory);
    [[nodiscard]] void* resolve(std::string_view name) const;
    [[nodiscard]] bool contains(std::string_view name) const;
    void clear();
    [[nodiscard]] std::size_t size() const noexcept { return services_.size(); }

    template<class T>
    void registerService(std::string name, std::move_only_function<T*()> factory) {
        if (!factory || name.empty()) return;
        put(std::move(name), [fn = std::move(factory)]() mutable -> void* { return fn(); }, &typeid(T));
    }

    template<class T>
    [[nodiscard]] T* resolve(std::string_view name) const {
        return static_cast<T*>(lookup(name, &typeid(T)));
    }

private:
    struct Entry {
        Factory factory;
        const std::type_info* type;
    };
    void put(std::string name, Factory factory, const std::type_info* type);
    [[nodiscard]] void* lookup(std::string_view name, const std::type_info* type) const;
    std::unordered_map<std::string, std::shared_ptr<Entry>> services_;
};

class Plugin {
public:
    Plugin() = default;
    ~Plugin();

    Plugin(const Plugin&) = delete;
    Plugin& operator=(const Plugin&) = delete;
    Plugin(Plugin&& other) noexcept;
    Plugin& operator=(Plugin&& other) noexcept;

    [[nodiscard]] static Result<Plugin> load(const std::filesystem::path& file);

    [[nodiscard]] bool isValid() const noexcept { return handle_ != nullptr; }
    [[nodiscard]] const std::filesystem::path& path() const noexcept { return path_; }
    ServiceRegistry& services() noexcept { return services_; }
    [[nodiscard]] void* symbol(std::string_view name) const;

    // Resolves aurora_plugin_init and validates the descriptor ABI version.
    [[nodiscard]] Result<PluginDescriptor> initialize(
        std::uint32_t host_abi_version = 1,
        std::string_view entry = "aurora_plugin_init") const;

private:
    friend class PluginHost;
    void close() noexcept;
    Status activate(const PluginManifest& manifest);
    ServiceRegistry services_;
    bool active_ = false;
    void* handle_ = nullptr;
    std::filesystem::path path_;
};

// Owns loaded plugin DLLs and provides simple hot-reload orchestration.
class PluginManager {
public:
    PluginManager() = default;
    ~PluginManager() { clear(); }
    PluginManager(PluginManager&&) noexcept = default;
    PluginManager& operator=(PluginManager&& other) noexcept {
        if (this != &other) {
            clear();
            plugins_ = std::move(other.plugins_);
        }
        return *this;
    }
    // Addresses survive other loads and unloads. Reload, unload of this
    // plugin, or clear invalidates all pointers into its DLL and services.
    [[nodiscard]] Result<Plugin*> load(const std::filesystem::path& file);

    [[nodiscard]] bool unload(const std::filesystem::path& file);

    [[nodiscard]] Result<Plugin*> reload(const std::filesystem::path& file);

    void clear();

    [[nodiscard]] std::size_t count() const noexcept { return plugins_.size(); }
    [[nodiscard]] Plugin* at(std::size_t index) noexcept;
    [[nodiscard]] const Plugin* at(std::size_t index) const noexcept;

private:
    std::vector<std::unique_ptr<Plugin>> plugins_;
};

// Directory-based plugin host: scans `*.plugin.json` manifests, resolves
// dependencies/versions and loads the matching DLLs in dependency order.
class PluginHost {
public:
    explicit PluginHost(std::filesystem::path directory);

    Result<std::vector<std::string>> loadAll();
    Result<std::vector<std::string>> reloadAll();
    void unloadAll() { manager_.clear(); }

    // Resolves manifest dependency order without loading DLLs.
    Result<std::vector<std::string>> resolveAll() const;

    [[nodiscard]] const std::filesystem::path& directory() const noexcept { return directory_; }
    [[nodiscard]] std::size_t count() const noexcept { return manager_.count(); }
    [[nodiscard]] Plugin* at(std::size_t index) noexcept { return manager_.at(index); }

private:
    std::filesystem::path directory_;
    PluginManager manager_;
};

}  // namespace aurora
