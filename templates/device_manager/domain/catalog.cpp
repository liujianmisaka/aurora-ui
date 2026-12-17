module manager.domain;
import std;

namespace manager {
void Catalog::validate() const {
    std::set<string> ids;
    std::set<std::pair<string, string>> names;
    std::set<std::tuple<string, int, string>> endpoints;
    for (auto& g : groups) {
        require(named(g.id) && g.id != "-" && ids.insert(g.id).second, "Invalid group ID");
        require(named(g.name) && names.emplace(g.parent, g.name).second, "Missing or duplicate group name");
        int depth = 0;
        for (auto* p = &g; !p->parent.empty();) {
            p = group(p->parent);
            require(p && ++depth <= 32 && p != &g, "Invalid group hierarchy");
        }
    }
    for (auto& d : devices) {
        require(!d.threshold || (*d.threshold >= 1 && *d.threshold <= 100), "Invalid device threshold");
        require(named(d.id) && ids.insert(d.id).second, "Duplicate device ID");
        require(named(d.name) && named(d.address), "Name and address required");
        require(d.group.empty() || group(d.group), "Unknown group");
        require(d.protocol == "tcp" || d.protocol == "udp", "Unknown protocol");
        require(d.type == "plc" || d.type == "hmi" || d.type == "robot", "Unknown type");
        require(endpoints.emplace(d.address, number(d.port, 1, 65535), d.protocol).second,
                "Endpoint already in use");
    }
}
Catalog Catalog::withThresholds(const std::vector<string>& ids, std::optional<int> limit) const {
    std::set<string> pending(ids.begin(), ids.end());
    require(!ids.empty() && pending.size() == ids.size(), "Empty or duplicate batch");
    Catalog next = *this;
    for (auto& d : next.devices)
        if (pending.erase(d.id))
            d.threshold = limit;
    require(pending.empty(), "Device no longer available. Reopen the dialog.");
    next.validate();
    return next;
}
void Catalog::eraseGroup(const string& id) {
    require(group(id) != nullptr, "Select a group");
    for (auto& d : devices)
        require(d.group != id, "Move devices before deleting group");
    for (auto& g : groups)
        require(g.parent != id, "Move child groups first");
    std::erase_if(groups, [&](auto& g) { return g.id == id; });
}
void Catalog::eraseDevice(const string& id) {
    require(std::erase_if(devices, [&](auto& d) { return d.id == id; }) == 1, "Select a device");
}
void Catalog::update(Device d) {
    for (auto& row : devices)
        if (row.id == d.id) {
            row = std::move(d);
            return;
        }
    devices.push_back(std::move(d));
}
void Catalog::update(Group g) {
    for (auto& row : groups)
        if (row.id == g.id) {
            row = std::move(g);
            return;
        }
    groups.push_back(std::move(g));
}
string Catalog::nextId() const {
    string id;
    do {
        id = std::to_string(std::random_device{}());
    } while (device(id) || group(id));
    return id;
}
Catalog demo() {
    return {{{"a", "Assembly", ""}, {"b", "Warehouse", ""}, {"c", "Line 1", "a"}},
            {{"1", "PLC-001", "c", "plc", "192.168.1.10", "502", "tcp", "Primary controller"},
             {"2", "HMI-001", "a", "hmi", "192.168.1.11", "80", "tcp", "Operator panel", false},
             {"3", "Robot-001", "b", "robot", "192.168.1.12", "502", "udp", "Packing station"},
             {"4", "PLC-002", "", "plc", "192.168.1.14", "502", "tcp", "Spare"}}};
}
} // namespace manager
