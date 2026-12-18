export module manager.directory;
import std;
import device.app;
import aurora.core;
import aurora.ui;
import manager.domain;

export namespace manager {
inline const std::vector<string> columns{"name", "type", "address", "port", "protocol", "status", "threshold"};
inline int load(const Device& d, unsigned tick) {
    unsigned seed = 0;
    for (unsigned char c : d.id)
        seed = seed * 31 + c;
    return d.enabled ? static_cast<int>((seed + tick * 17) % 101) : 0;
}
inline string state(const Device& d, unsigned tick, int threshold) {
    if (!d.enabled || load(d, tick) == 0)
        return "offline";
    return load(d, tick) >= threshold ? "alarm" : "online";
}
class Directory final : public aurora::TableModel {
    std::vector<std::array<string, 9>> data;
    int order = -1;
    bool ascending = true;

  public:
    std::vector<string> keys = columns;
    int column(std::string_view name) const {
        auto it = std::ranges::find(keys, name);
        return it == keys.end() ? -1 : static_cast<int>(it - keys.begin());
    }
    std::function<bool(string, string)> writeThreshold;
    bool setCellText(int row, int column, string value) override {
        auto id = rowKey(row);
        return id && column == this->column("threshold") && writeThreshold && writeThreshold(*id, std::move(value));
    }
    int columnCount() const override { return static_cast<int>(keys.size()); }
    int rowCount() const override { return static_cast<int>(data.size()); }
    std::optional<string> rowKey(int row) const override {
        if (row < 0 || row >= rowCount())
            return {};
        return data[row].back();
    }
    int rowForKey(std::string_view id) const {
        for (int i = 0; i < rowCount(); ++i)
            if (data[i].back() == id)
                return i;
        return -1;
    }
    string cellText(int r, int c) const override { return data.at(r).at(c); }
    void sort(int c, bool asc) override {
        if (c < 0 || c >= columnCount())
            return;
        order = c;
        ascending = asc;
        std::stable_sort(data.begin(), data.end(), [&](auto& a, auto& b) {
            auto& x = asc ? a[c] : b[c];
            auto& y = asc ? b[c] : a[c];
            return keys[c] == "port" || keys[c] == "threshold" ? std::stoi(x) < std::stoi(y) : x < y;
        });
        notifyChanged();
    }
    void filter(const Catalog& catalog, const string& group, const aurora::UiBindingContext& filter, unsigned tick,
                int threshold) {
        data.clear();
        auto type = filter.value("type"), search = filter.value("search"), status = filter.value("stateFilter");
        for (auto& d : catalog.devices) {
            auto current = state(d, tick, d.alarmLimit(threshold));
            if (catalog.within(d.group, group) && (type == "all" || type == d.type) &&
                (status == "all" || status == current) && (d.name.contains(search) || d.address.contains(search)))
                data.push_back({d.name, d.type, d.address, d.port, d.protocol, current, std::to_string(d.alarmLimit(threshold)), d.notes, d.id});
        }
        if (order >= 0)
            sort(order, ascending);
        else
            notifyChanged();
    }
};
inline std::vector<aurora::TreeItem> hierarchy(const Catalog& c, const string& parent = "") {
    std::vector<aurora::TreeItem> result;
    for (auto& g : c.groups)
        if (g.parent == parent)
            result.push_back({"g:" + g.id, g.name, hierarchy(c, g.id), true});
    if (parent.empty())
        result.push_back({"g:-", "Ungrouped", hierarchy(c, "-"), true});
    for (auto& d : c.devices)
        if ((d.group.empty() ? "-" : d.group) == parent)
            result.push_back({"d:" + d.id, d.name});
    return result;
}
} // namespace manager
