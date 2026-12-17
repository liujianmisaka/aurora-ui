#include <cstdio>
#include <cstdlib>
import std;
import aurora.core;
import aurora.ui;
import device.app;

#include "windows/workspace.hpp"
namespace manager {
void checkRules();
}
int wmain(int argc, wchar_t** argv) {
    using namespace manager;
    auto mode = argc > 1 ? device::display(argv[1]) : std::string{};
    bool test = !mode.empty();
    try {
        if (mode == "--rules-test") {
            checkRules();
            std::puts("PASS catalog without UI");
            return 0;
        }
        if (mode == "--export-schema") {
            ui::UiRegistry registry;
            device::registerLibrary(registry, device::appDirectory() / "resources").value();
            return device::exportSchema(registry) ? 0 : 1;
        }
        if (test && ::_putenv_s("AURORA_TEST_WINDOW_MODE", "background"))
            return 3;
        Store store{device::environmentPath(L"AURORA_SETTINGS_DIR")};
        if (store.folder.empty()) {
            require(!test || mode == "--self-test", "Set AURORA_SETTINGS_DIR for this operation");
            auto local = device::environmentPath(L"LOCALAPPDATA");
            require(!local.empty(), "Missing LOCALAPPDATA");
            store.folder = local / "AuroraDeviceManager";
        }
        if (mode == "--import" && argc == 3) {
            require(!fs::exists(store.folder / "devices.json"), "Cannot overwrite catalog");
            store.save(importLegacy(argv[2]));
            return 0;
        }
        if (mode == "--inspect") {
            auto c = store.load();
            for (auto& d : c.devices)
                std::puts(d.name.c_str());
            return 0;
        }
        bool verify = mode == "--verify-restart";
        bool save = mode == "--save-test";
        require(!test || mode == "--self-test" || save || verify, "Unknown mode");
        if (save)
            require(!fs::exists(store.folder) || fs::is_empty(store.folder), "Test directory must be empty");
        ui::Application app("Aurora Device Manager");
        try {
            Workspace workspace(store, test && !save && !verify);
            if (verify)
                return verifyRestart(workspace) ? 0 : 4;
            if (test)
                return exercise(workspace, save, argc > 2 ? fs::path(argv[2]) : fs::path{});
            workspace.show();
            return app.run();
        } catch (const std::exception& e) {
            if (!test) {
                store.log(e.what());
                (void)ui::MessageDialog::show(
                    nullptr, "Cannot open Device Manager",
                    string(e.what()) + "\nCheck resources and data. Restore a verified .bak copy if needed.");
            }
            throw;
        }
    } catch (const std::exception& e) {
        std::fprintf(stderr, "DeviceManager: %s\n", e.what());
        return 1;
    }
}
