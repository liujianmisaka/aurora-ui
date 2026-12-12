// Aurora UI: plugin service registry.
module aurora.ui;

import std;

namespace aurora {

void ServiceRegistry::registerService(std::string name, Factory factory) {
    put(std::move(name), std::move(factory), nullptr);
}

void ServiceRegistry::put(std::string name, Factory factory, const std::type_info* type) {
    if (name.empty() || !factory) return;
    services_[std::move(name)] = std::make_shared<Entry>(Entry{std::move(factory), type});
}

void* ServiceRegistry::lookup(std::string_view name, const std::type_info* type) const {
    const auto found = services_.find(std::string(name));
    if (found == services_.end()) return nullptr;
    // A factory may replace its own registration.
    auto entry = found->second;
    if (type && (!entry->type || *entry->type != *type)) return nullptr;
    return entry->factory();
}

void* ServiceRegistry::resolve(std::string_view name) const {
    return lookup(name, nullptr);
}

bool ServiceRegistry::contains(std::string_view name) const {
    return services_.find(std::string(name)) != services_.end();
}

void ServiceRegistry::clear() {
    services_.clear();
}

}  // namespace aurora
