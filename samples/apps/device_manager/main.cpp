// A small two-page application with independent history for each device.
import std;
import aurora;

namespace ui = aurora;

namespace {
struct Device {
    std::string id;
    std::shared_ptr<ui::UiBindingContext> fields;
    std::shared_ptr<ui::CommandTarget> commands;
};

class Fleet final : public ui::ItemModel {
public:
    Fleet() {
        add("ac-1", "West", "64");
        add("ac-2", "East", "42");
        add("ac-3", "South", "18");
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

private:
    void add(std::string id, std::string site, std::string load) {
        const int row = rowCount();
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
        links_.emplace_back(fields->changed.connect([this, row](const auto& key, const auto&) {
            const ui::ItemIndex i{row, key == "site" ? 1 : 2};
            notifyCellsChanged(i, i);
        }));
        devices_.push_back({std::move(id), std::move(fields), std::move(commands)});
    }
    std::vector<Device> devices_;
    std::vector<ui::ScopedConnection> links_;
};

constexpr auto monitor = R"(panel
  label text="Device" x=18 y=18 width=90
  label text=@{id} x=124 y=18 width=160
  label text="Site" x=18 y=58 width=90
  label text=@{site} x=124 y=58 width=160
  label text="Load %" x=18 y=98 width=90
  label name=reading text=@{load} x=124 y=98 width=160
end)";

constexpr auto settings = R"(panel
  label text="Device" x=18 y=18 width=90
  label text=@{id} x=124 y=18 width=160
  label text="Site" x=18 y=58 width=90
  textbox name=site text=@{site} x=124 y=58 width=160
  label text="Load %" x=18 y=98 width=90
  slider name=load value=@{load} x=124 y=98 width=160
end)";

int verify(ui::Window& window, ui::TabView& pages, ui::TableView& view,
           const std::shared_ptr<ui::SortFilterProxyModel>& proxy, Fleet& fleet) {
    if (window.renderToImage().isNull()) return 1;
    proxy->setSort(1, true);
    if (view.currentRow() != 2 || proxy->rowKey(view.currentRow()) != "ac-1") return 2;
    pages.setCurrentIndex(1);
    auto* slider = dynamic_cast<ui::Slider*>(pages.findByName("load"));
    if (!slider) return 3;
    slider->setValue(77);
    pages.setCurrentIndex(0);
    auto* reading = dynamic_cast<ui::Label*>(pages.findByName("reading"));
    if (!reading || reading->text() != "77") return 4;
    view.setCurrentRow(0);
    if (window.commandRouter()->execute("undo") || fleet.at(0).fields->bindingCount() != 0) return 5;
    view.setCurrentRow(2);
    window.dispatchKeyPress(ui::Key::Z, ui::Modifier::Control);
    if (fleet.at(0).fields->value("load") != "64") return 6;
    return window.renderToImage().isNull() ? 7 : 0;
}
}  // namespace

int main(int argc, char** argv) {
    ui::Application application("Device manager");
    auto fleet = std::make_shared<Fleet>();
    auto proxy = std::make_shared<ui::SortFilterProxyModel>(fleet);
    auto router = std::make_shared<ui::CommandRouter>();
    router->setShortcut(ui::Key::Z, ui::Modifier::Control, "undo");
    router->setShortcut(ui::Key::Y, ui::Modifier::Control, "redo");
    ui::Window window({.title = "Device manager", .size = {840, 432}, .minimumSize = {720, 360}});
    window.setCommandRouter(router);
    auto& root = window.content();
    root.setLayout<ui::BoxLayout>(ui::Orientation::Vertical, 6.0f);
    auto& menu = root.emplaceChild<ui::MenuBar>().addMenu("Edit");
    menu.addCommand("Undo", router, "undo", "Ctrl+Z");
    menu.addCommand("Redo", router, "redo", "Ctrl+Y");
    auto& tools = root.emplaceChild<ui::ToolBar>();
    ui::bindCommand(tools.addButton("Undo"), router, "undo");
    ui::bindCommand(tools.addButton("Redo"), router, "redo");
    auto& body = root.emplaceChild<ui::Panel>();
    body.setLayoutStretch(1);
    body.setPadding(ui::Insets::all(12));
    body.setLayout<ui::BoxLayout>(ui::Orientation::Horizontal, 16.0f);
    auto& table = body.emplaceChild<ui::TableView>();
    table.setLayoutStretch(1);
    table.setModel(proxy);
    table.setSortingEnabled(true);
    auto& pages = body.emplaceChild<ui::TabView>();
    pages.setMinimumSize({320, 200});
    auto& status = root.emplaceChild<ui::StatusBar>();
    std::string current;
    ui::ScopedConnection validation, update;
    ui::ScopedConnection selection = table.currentChanged.connect([&](int row) {
        auto id = proxy->rowKey(row).value_or("");
        if (current == id) return;
        current = id;
        validation.disconnect();
        update.disconnect();
        const int tab = pages.currentIndex();
        pages.clearTabs();
        router->setActive(nullptr);
        if (id.empty()) {
            status.setText("Select a device");
            return;
        }
        const auto& device = fleet->at(proxy->sourceRow(row));
        router->setActive(device.commands);
        const auto build = [&](std::string_view text) {
            auto resource = ui::UiResource::parse(text).value();
            return ui::UiRegistry::defaults().buildLive(resource.root(), device.fields).value();
        };
        pages.addTab("Monitor", build(monitor));
        pages.addTab("Settings", build(settings));
        pages.setCurrentIndex(std::max(tab, 0));
        status.setText(id);
        validation = device.fields->validationFailed.connect([&](const auto&, const auto& error) {
            status.setText(error);
        });
        update = device.fields->changed.connect([&](const auto&, const auto&) { status.setText(current); });
    });
    table.setCurrentRow(0);
    if (argc > 1 && std::string_view(argv[1]) == "--self-test")
        return verify(window, pages, table, proxy, *fleet);
    window.show();
    return application.run();
}
