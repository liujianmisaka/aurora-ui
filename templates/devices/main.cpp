#include <cstdio>
#include <cstdlib>
import std;
import aurora.core;
import aurora.ui;
import device.app;

namespace ui = aurora;
namespace fs = std::filesystem;

namespace {
using Row = ui::UiBindings;
using Records = std::vector<Row>;

const std::array<std::string, 5> keys{"type", "name", "port", "address", "enabled"};

struct Directory : ui::TableModel {
    Records rows{{{"id", "1"},
                  {"name", "Device-001"},
                  {"type", "plc"},
                  {"address", "192.168.1.10"},
                  {"port", "502"},
                  {"enabled", "true"}},
                 {{"id", "2"},
                  {"name", "Device-002"},
                  {"type", "hmi"},
                  {"address", "192.168.1.11"},
                  {"port", "80"},
                  {"enabled", "false"}}};
    std::vector<int> visible;
    int order = -1;
    bool ascending = true;
    int columnCount() const override { return static_cast<int>(keys.size()); }
    int rowCount() const override { return static_cast<int>(visible.size()); }
    std::optional<std::string> rowKey(int i) const override {
        if (i < 0 || i >= rowCount()) return {};
        return rows.at(visible[i]).at("id");
    }
    std::string cellText(int i, int c) const override { return rows.at(visible.at(i)).at(keys.at(c)); }
    void sort(int col, bool asc) override {
        order = col;
        ascending = asc;
        std::stable_sort(visible.begin(), visible.end(), [&](int i, int j) {
            if (!asc) std::swap(i, j);
            const auto& a = rows[i].at(keys[col]);
            const auto& b = rows[j].at(keys[col]);
            return keys[col] == "port" ? std::stoi(a) < std::stoi(b) : a < b;
        });
        notifyChanged();
    }
    void filter(const std::string& type, const std::string& search) {
        visible.clear();
        for (int i = 0; std::cmp_less(i, rows.size()); ++i) {
            const auto& r = rows[i];
            if ((type == "all" || type == r.at("type")) &&
                (r.at("name").contains(search) || r.at("address").contains(search)))
                visible.push_back(i);
        }
        if (order >= 0)
            sort(order, ascending);
        else
            notifyChanged();
    }
    void load(const fs::path& file) {
        if (!fs::exists(file)) return;
        std::ifstream in(file);
        std::string line;
        if (!std::getline(in, line) || line != "Aurora devices 1") throw std::runtime_error("Invalid device file");
        rows.clear();
        std::set<std::string> ids;
        while (std::getline(in, line)) {
            std::istringstream fields(line);
            Row r;
            fields >> std::quoted(r["id"]);
            for (auto& k : keys)
                fields >> std::quoted(r[k]);
            if (!fields || r["id"].empty() || !ids.insert(r["id"]).second ||
                r["port"].find_first_not_of("0123456789") != std::string::npos || std::stoi(r["port"]) < 1 ||
                std::stoi(r["port"]) > 65535)
                throw std::runtime_error("Invalid device record");
            fields >> std::ws;
            if (fields.eof())
                r["protocol"] = "tcp"; // P33 files
            else if (!(fields >> std::quoted(r["protocol"])) || (r["protocol"] != "tcp" && r["protocol"] != "udp"))
                throw std::runtime_error("Invalid device protocol");
            rows.push_back(std::move(r));
        }
        if (!in.eof()) throw std::runtime_error("Cannot read device file");
    }
};

ui::Status save(const fs::path& file, const Records& rows) {
    std::error_code ec;
    fs::create_directories(file.parent_path(), ec);
    std::ostringstream out;
    out << "Aurora devices 1\n";
    for (auto& row : rows) {
        out << std::quoted(row.at("id"));
        for (auto& k : keys)
            out << ' ' << std::quoted(row.at(k));
        out << ' ' << std::quoted(row.contains("protocol") ? row.at("protocol") : std::string("tcp")) << '\n';
    }
    ui::Document doc;
    doc.setContent(out.str());
    return doc.saveAs(file);
}

template <class T> T& get(ui::Widget& root, std::string_view name) {
    auto* control = dynamic_cast<T*>(root.findByName(name));
    if (!control) throw std::runtime_error("Missing or mistyped control " + std::string(name));
    return *control;
}

int run(std::string_view mode) {
    auto folder = device::environmentPath(L"AURORA_SETTINGS_DIR");
    if (folder.empty()) {
        folder = device::environmentPath(L"LOCALAPPDATA");
        if (folder.empty()) throw std::runtime_error("No settings directory");
        folder /= "AuroraDevices";
    }
    const auto file = folder / "devices.txt";
    if (mode == "--save-test" && fs::exists(file)) return 5;
    ui::Application app("Device directory");
    const auto resources = device::appDirectory() / "resources";
    const auto read = [&](std::string name) {
        auto form = ui::UiResource::load(resources / (name + ".aurora.ui"));
        if (!form) throw std::runtime_error(name + ": " + form.error().message);
        return std::move(*form);
    };
    auto mainForm = read("main"), editForm = read("edit");
    auto model = std::make_shared<Directory>();
    if (mode != "--self-test" && mode != "--save-test") model->load(file);
    auto fields = std::make_shared<ui::UiBindingContext>(
        Row{{"type", "all"}, {"search", ""}, {"summary", ""}, {"message", "Ready"}});
    auto router = std::make_shared<ui::CommandRouter>();
    auto target = std::make_shared<ui::CommandTarget>();
    router->setApplication(target);
    ui::UiRegistry registry;
    device::registerLibrary(registry, resources).value();
    ui::Window window({.title = mainForm.root().attribute("title"), .size = {820, 520}, .minimumSize = {820, 520}});
    auto tree = registry.buildLive(mainForm.root(), fields, router);
    if (!tree) throw std::runtime_error(tree.error().message);
    window.setContent(std::move(*tree));
    window.setCommandRouter(router);
    auto& table = get<ui::TableView>(window.content(), "devices");
    table.setMappedModel(model, keys).value();
    auto& indicator = window.content().emplaceChild<device::StatusIndicator>("offline");
    indicator.setGeometry({628, 38, 170, 34});
    auto selected = [&] { return model->rowKey(table.currentRow()); };
    auto update = [&] {
        fields->set("summary", std::format("{} devices   /   {} selected", model->rowCount(), selected() ? 1 : 0))
            .value();
        indicator.setState(selected() && model->rows.at(model->visible.at(table.currentRow())).at("enabled") == "true"
                               ? "online"
                               : "offline");
        target->invalidate();
        return true;
    };
    auto refresh = [&](std::string id) {
        table.setCurrentRow(-1);
        model->filter(fields->value("type"), fields->value("search"));
        for (int row = 0; row < model->rowCount(); ++row)
            if (model->rowKey(row) == id) table.setCurrentRow(row);
        return update();
    };
    auto persist = [&](Records next) -> ui::Status {
        if (mode != "--self-test") {
            if (auto ok = save(file, next); !ok) {
                fields->set("message", "Write failed").value();
                return ok;
            }
        }
        model->rows = std::move(next);
        fields->set("message", "Saved").value();
        return {};
    };
    int modalChecks = 0;
    auto open = [&](bool create) {
        auto id = selected().value_or("");
        if (create) {
            do {
                id = std::to_string(std::random_device{}());
            } while (std::ranges::any_of(model->rows, [&](auto& r) { return r.at("id") == id; }));
        }
        Row row = create ? Row{{"name", ""},    {"address", ""},     {"type", "plc"},
                               {"port", "502"}, {"enabled", "true"}, {"id", id}}
                         : model->rows.at(model->visible.at(table.currentRow()));
        row.try_emplace("protocol", "tcp");
        row["kind"] = row.at("type");
        row["error"] = "";
        ui::FormSession draft(row);
        draft.addRule("host", [&](const Row& data) -> ui::Status {
            for (auto& existing : model->rows)
                if (existing.at("id") != id && existing.at("address") == data.at("address") &&
                    std::stoi(existing.at("port")) == std::stoi(data.at("port")))
                    return std::unexpected(
                        ui::Error::make(ui::ErrorCode::InvalidArgument, "Address and port already used"));
            return {};
        });

        ui::Dialog* active = nullptr;
        auto submit = [&] {
            draft.fields()->set("error", "").value();
            auto ok = draft.apply(
                editForm.root(),
                [&](const Row& data) {
                    auto next = model->rows;
                    auto it = std::ranges::find_if(next, [&](auto& r) { return r.at("id") == id; });
                    auto record = data;
                    record["type"] = record.at("kind");
                    if (it == next.end())
                        next.push_back(record);
                    else
                        *it = record;
                    auto saved = persist(std::move(next));
                    if (saved) refresh(id);
                    return saved;
                },
                active->bodyWidget());
            if (!ok) {
                draft.fields()->set("error", ok.error().message).value();
                if (draft.invalidControl() == "host")
                    get<device::EndpointEditor>(*active->bodyWidget(), "endpoint").address().setFocus();
                else if (draft.invalidControl() != "endpoint")
                    if (auto* bad = active->bodyWidget()->findByName(draft.invalidControl())) bad->setFocus();
            }
            return ok.has_value();
        };
        auto localRouter = std::make_shared<ui::CommandRouter>();
        auto localTarget = std::make_shared<ui::CommandTarget>();
        localRouter->setApplication(localTarget);
        localTarget->add("checkEndpoint", [&] {
            auto check = get<device::EndpointEditor>(*active->bodyWidget(), "endpoint").validateInput();
            draft.fields()->set("error", check ? "Valid endpoint (offline check)" : check.error().message).value();
            return true;
        });
        auto dialog = ui::Dialog::fromForm(registry, editForm.root(), draft.fields(), localRouter, submit);
        if (!dialog) throw std::runtime_error(dialog.error().message);
        active = dialog->get();
        auto& editor = get<ui::TextBox>(*active->bodyWidget(), "editor");
        auto& endpoint = get<device::EndpointEditor>(*active->bodyWidget(), "endpoint");
        auto& port = endpoint.port();
        editor.setFocus();
        ui::Timer timer;
        if (!mode.empty()) {
            timer.setSingleShot(true);
            timer.timeout.connect([&] {
                if (create) {
                    auto& address = endpoint.address();
                    editor.setText("Transient device");
                    address.setText("192.168.1.10");
                    port.setFocus();
                    active->dispatchKeyPress(ui::Key::Enter);
                    if (active->isModal() && draft.invalidControl() == "host" && model->rows.size() == 2) ++modalChecks;
                    address.setText("192.168.1.99");
                    active->dispatchKeyPress(ui::Key::Enter);
                    if (model->rows.size() != 3) active->reject();
                    return;
                }
                port.setText("70000");
                port.setFocus();
                active->dispatchKeyPress(ui::Key::Enter);
                if (active->isModal() && draft.invalidControl() == "endpoint" && port.hasFocus()) ++modalChecks;
                port.setText("502");
                editor.setText("Device-085");
                active->content().forEachPreorder([&](ui::Widget& w) {
                    if (auto* b = dynamic_cast<ui::Button*>(&w); b && b->text() == "Apply") b->clicked.emit();
                });
                if (active->isModal() && !draft.dirty() && model->rows.front().at("name") == "Device-085")
                    ++modalChecks;
                editor.setText("Discard me");
                active->dispatchKeyPress(ui::Key::Escape);
                if (active->isModal()) active->reject();
            });
            timer.start(std::chrono::milliseconds(12));
        }
        (void)active->exec(&window);
        return true;
    };
    target->add("filter", [&] { return refresh(selected().value_or("")); });
    target->add("selection", update);
    target->add("device.new", [&] { return open(true); });
    target->add("device.edit", [&] { return open(false); }, [&] { return selected().has_value(); });
    target->add(
        "device.delete",
        [&] {
            auto next = model->rows;
            next.erase(next.begin() + model->visible.at(table.currentRow()));
            if (!persist(std::move(next))) return false;
            return refresh("");
        },
        [&] { return selected().has_value(); });
    target->add("device.save", [&] { return persist(model->rows).has_value(); });
    refresh("");
    if (mode == "--inspect") {
        for (auto& r : model->rows)
            std::printf("%s\n", r.at("name").c_str());
        return 0;
    }
    if (!mode.empty()) {
        auto& combo = get<ui::ComboBox>(window.content(), "type");
        auto& menu = get<ui::MenuBar>(window.content(), "menu");
        auto& edit = get<ui::Button>(window.content(), "device.edit");
        auto* deviceMenu = menu.menuAt(0);
        if (!deviceMenu || deviceMenu->isItemEnabled(1) || edit.isEnabled()) return 10;
        combo.setCurrentIndex(1);
        if (model->rowCount() != 1 || fields->value("type") != "plc") return 11;
        table.setCurrentRow(0);
        if (!deviceMenu->isItemEnabled(1) || !edit.isEnabled()) return 12;
        window.dispatchKeyPress(ui::Key::F2);
        if (modalChecks != 2 || model->rows.front().at("name") != "Device-085") return 13;
        window.dispatchKeyPress(ui::Key::N, ui::Modifier::Control);
        if (modalChecks != 3 || model->rows.size() != 3 || selected() != model->rows.back().at("id")) return 14;
        if (!router->execute("device.delete") || model->rows.size() != 2 || selected() || edit.isEnabled()) return 15;
        std::puts("Filter, shared commands, validation, apply, cancel, create and delete passed");
        return 0;
    }
    window.show();
    return app.run();
}
} // namespace

int main(int argc, char** argv) {
    try {
        const std::string_view mode = argc > 1 ? argv[1] : "";
        if (mode == "--export-schema") {
            ui::UiRegistry registry;
            device::registerLibrary(registry, device::appDirectory() / "resources").value();
            return device::exportSchema(registry) ? 0 : 1;
        }
        if (!mode.empty()) {
            if (mode != "--self-test" && mode != "--inspect" && mode != "--save-test") return 2;
            if (mode == "--save-test" && device::environmentPath(L"AURORA_SETTINGS_DIR").empty()) return 3;
            if (::_putenv_s("AURORA_TEST_WINDOW_MODE", "background")) return 4;
        }
        return run(mode);
    } catch (const std::exception& error) {
        std::fprintf(stderr, "Devices: %s\n", error.what());
        return 1;
    }
}
