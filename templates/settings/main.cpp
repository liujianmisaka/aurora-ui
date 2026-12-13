#include <cstdio>
import std;
import aurora.core;
import aurora.ui;
import device.controls;

namespace ui = aurora;
namespace fs = std::filesystem;

namespace {
struct Preferences {
    fs::path file;
    std::string saved = "64";

    void load() {
        if (!fs::exists(file)) return;
        auto value = ui::Settings(file).value("percent");
        if (!device::checkPercent(value))
            throw std::runtime_error("Unreadable or invalid threshold in " + device::display(file));
        saved = std::move(value);
    }

    bool store(const std::string& value) {
        // Write beside the destination. A failed replace leaves the old settings intact.
        std::error_code ec;
        fs::create_directories(file.parent_path(),ec);
        if (ec) return false;
        const auto stage = file.parent_path() / std::format(".saving-{}",std::random_device{}());
        if (!fs::create_directory(stage,ec)) return false;
        ui::Settings next(stage / "settings.ini");
        next.setValue("percent", value);
        if (next.sync() && ui::Settings(next.file()).value("percent") == value) {
            fs::rename(next.file(), file, ec);
            if (!ec) {
                saved = value;
                fs::remove(stage,ec);
                return true;
            }
        }
        fs::remove(next.file(),ec);
        fs::remove(stage,ec);
        return false;
    }
};

template<class T>
T& control(ui::Window& window, std::string_view name) {
    auto* widget = dynamic_cast<T*>(window.content().findByName(name));
    if (!widget) throw std::runtime_error("Missing or wrong control type: " + std::string(name));
    return *widget;
}

struct SettingsForm {
    device::Page page;
    Preferences preferences;
    std::shared_ptr<ui::UndoStack> history = std::make_shared<ui::UndoStack>();
    ui::ScopedConnection invalid, changed;
    int saves = 0;

    explicit SettingsForm(fs::path path) : preferences{std::move(path)} {
        preferences.load();
        page.fields->set("percent",preferences.saved).value();
        page.fields->setHistory(history);
        page.target->setHistory(history);
        page.router->setShortcut(ui::Key::Z, ui::Modifier::Control, "undo");
        invalid = page.fields->validationFailed.connect([this](const auto& key,const auto& message) {
            if (key == "percent") page.fields->set("error",message).value();
        });
        changed = page.fields->changed.connect([this](const auto& key,const auto&) {
            if (key == "percent") page.fields->set("error","").value();
        });
        page.target->add("saveSettings",[this] {
            if (!page.fields->error("percent").empty()) return false;
            if (!preferences.store(page.fields->value("percent"))) {
                page.fields->set("error","Could not save settings. Check write access.").value();
                std::fprintf(stderr,"Cannot save %s\n",device::display(preferences.file).c_str());
                return false;
            }
            ++saves;
            page.fields->set("error","").value();
            history->clear();
            return true;
        });
        page.target->add("cancelSettings",[this] {
            if (!page.fields->set("percent",preferences.saved)) return false;
            page.fields->set("error","").value();
            history->clear();
            return true;
        });
    }

    void open(ui::Window& window) {
        auto form = page.open();
        if (!form) throw std::runtime_error(form.error().message);
        window.setContent(std::move(*form));
        window.setCommandRouter(page.router);
        (void)control<device::Gauge>(window,"reading");
        (void)control<ui::Label>(window,"error");
        (void)control<ui::Button>(window,"saveButton");
        control<ui::TextBox>(window,"editor").setFocus();
    }
};

#include "checks.inc"

int run(int argc, char** argv) {
    const auto mode = argc > 1 ? std::string_view(argv[1]) : "";
    if (mode == "--export-schema") return device::exportSchema(device::Page().registry) ? 0 : 1;
    ui::Application app("Device Settings");
    const bool self = mode == "--self-test";
    auto data = device::environmentPath(L"AURORA_SETTINGS_DIR");
    if (self) {
        const auto name = std::format("aurora-settings-{}",std::random_device{}());
        if (data.empty()) {
            std::error_code ec;
            data = fs::temp_directory_path(ec) / name;
            if (ec || !fs::create_directory(data,ec)) {
                data = device::appDirectory() / name;
                if (!fs::create_directory(data)) throw std::runtime_error("Cannot create isolated test directory");
            }
        } else {
            if (!data.is_absolute()) throw std::runtime_error("Test directory must be absolute");
            fs::create_directories(data);
            data /= name;
            if (!fs::create_directory(data)) throw std::runtime_error("Test directory already exists");
        }
    }
    if (data.empty()) {
        data = device::environmentPath(L"LOCALAPPDATA");
        if (data.empty()) throw std::runtime_error("LOCALAPPDATA unavailable");
        data /= "AuroraDeviceSettings";
    }
    if (!data.is_absolute()) throw std::runtime_error("Settings directory must be absolute");
    SettingsForm settings(data / "settings.ini");
    ui::Window window({.title = "Threshold settings", .size = {440, 300}, .minimumSize = {440,300}});
    settings.open(window);
    if (self) {
        int result = exercise(settings,window);
        if (!result) {
            fs::remove(data / "settings.ini");
            fs::remove(data);
        }
        return result;
    }
    if (mode == "--inspect" || mode == "--save-test" || mode == "--fail-save-test") {
        if (mode == "--fail-save-test") {
            auto& editor = control<ui::TextBox>(window,"editor");
            editor.setText("51");
            if (settings.page.router->execute("saveSettings") || editor.text() != "51" ||
                control<ui::Label>(window,"error").text().empty()) return 29;
            std::puts("PASS write rejected, draft preserved");
            return 0;
        }
        if (mode == "--save-test") {
            control<ui::TextBox>(window,"editor").setText("85");
            if (!settings.page.router->execute("saveSettings")) return 27;
        }
        auto value = control<ui::TextBox>(window,"editor").text();
        std::printf("heading=%s value=%s gauge=%d\n",
            control<ui::Label>(window,"heading").text().c_str(), value.c_str(),
            control<device::Gauge>(window,"reading").percent());
        if (argc > 2 && !window.saveScreenshot(argv[2])) return 28;
        return 0;
    }
    window.show();
    return app.run();
}
}

int main(int argc,char** argv) {
    try { return run(argc,argv); }
    catch (const std::exception& error) {
        std::fprintf(stderr,"%s\n",error.what());
        return 2;
    }
}
