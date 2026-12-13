// In-memory example. The connection belongs to its device, not a view.
export module device_fleet;

import std;
import aurora;

namespace ui = aurora;

export namespace devices {
struct Device {
    std::string id;
    std::shared_ptr<ui::UiBindingContext> fields;
    std::shared_ptr<ui::CommandTarget> commands;
    ui::ScopedConnection changes;
    std::uint64_t loadRevision = 0;
};

class Fleet final : public ui::ItemModel {
public:
    Fleet() {
        insert(rowCount(), "ac-1", "West", "64");
        insert(rowCount(), "ac-2", "East", "42");
        insert(rowCount(), "ac-3", "South", "18");
    }

    int rowCount() const override { return static_cast<int>(devices_.size()); }
    int columnCount() const override { return 3; }
    std::optional<std::string> headerData(int column) const override {
        if (column < 0 || column >= 3) return {};
        return std::array{"Device", "Site", "Load %"}[column];
    }
    std::optional<std::string> rowKey(int row) const override {
        if (row < 0 || row >= rowCount()) return {};
        return devices_[row].id;
    }
    std::optional<std::string> data(const ui::ItemIndex& i, ui::ItemRole role) const override {
        if (role != ui::ItemRole::Display || !i.isValid() || i.column >= 3 || i.row >= rowCount()) return {};
        if (i.column == 0) return rowKey(i.row);
        return devices_[i.row].fields->value(i.column == 1 ? "site" : "load");
    }
    const Device& at(int row) const { return devices_.at(row); }

    void remove(int row) {
        devices_.erase(devices_.begin() + row);
        notifyRowsRemoved(row, 1);
    }

    void clear() {
        devices_.clear();
        notifyReset();
    }

    void insert(int row, std::string id, std::string site, std::string load) {
        auto fields = std::make_shared<ui::UiBindingContext>(
            ui::UiBindings{{"id", id}, {"site", site}, {"load", load}});
        auto history = std::make_shared<ui::UndoStack>();
        fields->setHistory(history);
        fields->setValidator("site", [](std::string_view s) -> ui::Status {
            if (s.find_first_not_of(" \t") == std::string_view::npos)
                return std::unexpected(ui::Error::make(ui::ErrorCode::InvalidArgument, "Site is required"));
            return {};
        });
        auto commands = std::make_shared<ui::CommandTarget>();
        commands->setHistory(history);
        ui::ScopedConnection changes = fields->changed.connect([this, id](const auto& key, const auto&) {
            const int current = rowForKey(id);
            if (current < 0) return;
            if (key == "load") ++devices_[current].loadRevision;
            const ui::ItemIndex i{current, key == "site" ? 1 : 2};
            notifyCellsChanged(i, i);
        });
        devices_.insert(devices_.begin() + row,
                        Device{std::move(id), std::move(fields), std::move(commands), std::move(changes)});
        notifyRowsInserted(row, 1);
    }

private:
    std::vector<Device> devices_;
};
}  // namespace devices
