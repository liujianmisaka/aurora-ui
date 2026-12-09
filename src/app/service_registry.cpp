// Aurora UI: plugin service registry.
module aurora.ui;

import std;
import :internal;

namespace aurora {

void ServiceRegistry::registerService(std::string name, Factory factory) {
    if (name.empty() || !factory) {
        return;
    }
    services_[std::move(name)] = std::move(factory);
}

void* ServiceRegistry::resolve(std::string_view name) const {
    const auto iterator = services_.find(std::string(name));
    if (iterator == services_.end() || !iterator->second) {
        return nullptr;
    }
    return iterator->second();
}

bool ServiceRegistry::contains(std::string_view name) const {
    return services_.find(std::string(name)) != services_.end();
}

void ServiceRegistry::clear() {
    services_.clear();
}

}  // namespace aurora
