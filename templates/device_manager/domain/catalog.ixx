export module manager.domain;
import std;

export namespace manager {
using std::string;
struct Group {
    string id, name, parent;
    bool operator==(const Group&) const = default;
};
struct Device {
    string id, name, group, type, address, port, protocol, notes;
    bool enabled = true;
    std::optional<int> threshold{};
    bool operator==(const Device&) const = default;
    int alarmLimit(int fallback) const { return threshold.value_or(fallback); }
};
struct Settings {
    bool automatic = true, restore = true;
    int seconds = 3, threshold = 75;
};
struct Layout {
    int x = 0, y = 0, w = 1120, h = 740;
    string left, bottom, columns;
};
inline void require(bool ok, const string& why) {
    if (!ok)
        throw std::runtime_error(why);
}
inline int number(const string& text, int lo, int hi) {
    int v = 0;
    auto end = text.data() + text.size();
    auto r = std::from_chars(text.data(), end, v);
    require(r.ec == std::errc{} && r.ptr == end && v >= lo && v <= hi,
            "Expected " + std::to_string(lo) + " to " + std::to_string(hi));
    return v;
}
inline bool named(const string& s) {
    return s.find_first_not_of(" \n\r\t") != string::npos && s.find('\0') == string::npos;
}
inline void check(const Settings& s) {
    require(s.seconds >= 1 && s.seconds <= 300, "Refresh interval must be 1 to 300 seconds");
    require(s.threshold >= 1 && s.threshold <= 100, "Threshold must be 1 to 100");
}

struct Catalog {
    std::vector<Group> groups;
    std::vector<Device> devices;
    const Group* group(const string& id) const {
        for (auto& g : groups)
            if (g.id == id)
                return &g;
        return nullptr;
    }
    const Device* device(const string& id) const {
        for (auto& d : devices)
            if (d.id == id)
                return &d;
        return nullptr;
    }
    string path(string id) const {
        string result;
        while (auto* g = group(id)) {
            result = g->name + (result.empty() ? "" : " / " + result);
            id = g->parent;
        }
        return result;
    }
    bool within(string child, const string& ancestor) const {
        if (ancestor.empty())
            return true;
        if (ancestor == "-")
            return child.empty();
        while (!child.empty()) {
            if (child == ancestor)
                return true;
            auto* parent = group(child);
            if (!parent)
                return false;
            child = parent->parent;
        }
        return false;
    }
    void validate() const;
    [[nodiscard]] Catalog withThresholds(const std::vector<string>& ids, std::optional<int> limit) const;
    void eraseGroup(const string& id);
    void eraseDevice(const string& id);
    void update(Group g);
    void update(Device d);
    string nextId() const;
};
Catalog demo();
void checkRules();
namespace fs = std::filesystem;
struct Store {
    fs::path folder;
    Catalog load() const;
    Settings preferences() const;
    Layout layout() const;
    void save(const Catalog&) const;
    void save(const Settings&) const;
    void save(const Layout&) const;
    void log(const string&) const noexcept;
};
Catalog importLegacy(const fs::path&);
} // namespace manager
