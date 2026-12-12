#include <cstdio>

import std;
import aurora;
import aurora.abi;

#include "aurora_test.inc"

namespace {
namespace ui = aurora;
}

TEST_CASE("settings.api_abi_freeze") {
    CHECK_EQ(aurora::abi::aurora_abi_version(), 2u);
    CHECK_EQ(aurora::abi::aurora_plugin_abi_version(), 1u);
    CHECK(aurora::abi::aurora_abi_compatible(2));
    CHECK(!aurora::abi::aurora_abi_compatible(3));
    CHECK_EQ(std::string(aurora::abi::aurora_abi_version_string()), std::string(AURORA_EXPECTED_VERSION));
}

TEST_CASE("settings.ini_roundtrip") {
    const auto path = std::filesystem::current_path() / "aurora-settings-test.ini";
    std::error_code error;
    std::filesystem::remove(path, error);
    {
        ui::Settings settings(path);
        settings.setValue("theme", "dark");
        settings.setIntValue("width", 1280);
        settings.setBoolValue("resizable", true);
        CHECK(settings.sync().has_value());
    }
    {
        ui::Settings settings(path);
        CHECK_EQ(settings.value("theme"), std::string("dark"));
        CHECK_EQ(settings.intValue("width"), 1280);
        CHECK(settings.boolValue("resizable"));
        CHECK_EQ(settings.intValue("missing", 42), 42);
        CHECK_EQ(settings.value("missing", "fallback"), std::string("fallback"));
        settings.remove("theme");
        CHECK_EQ(settings.value("theme"), std::string(""));
        CHECK(settings.sync().has_value());
    }
    {
        ui::Settings settings(path);
        CHECK_EQ(settings.value("theme"), std::string(""));
        CHECK_EQ(settings.intValue("width"), 1280);
    }
    std::filesystem::remove(path, error);
}




TEST_CASE("settings.window_state") {
    const auto path = std::filesystem::current_path() / "aurora-window-state-test.ini";
    std::error_code error;
    std::filesystem::remove(path, error);
    {
        ui::Settings settings(path);
        ui::Window window(ui::WindowOptions{
            .title = "state",
            .size = {320.0f, 200.0f},
            .minimumSize = {160.0f, 120.0f},
            .resizable = true,
            .centered = false,
            .startMaximized = false,
            .darkTitleBar = false,
            .frame = ui::WindowFrame::Standard,
            .topMost = false,
            .toolWindow = true,
        });
        window.setSize({440.0f, 280.0f});
        window.setPosition({120.0f, 140.0f});
        window.saveState(settings);
        CHECK(settings.sync().has_value());
    }
    {
        ui::Settings settings(path);
        ui::Window window(ui::WindowOptions{
            .title = "state2",
            .size = {320.0f, 200.0f},
            .minimumSize = {160.0f, 120.0f},
            .resizable = true,
            .centered = false,
            .startMaximized = false,
            .darkTitleBar = false,
            .frame = ui::WindowFrame::Standard,
            .topMost = false,
            .toolWindow = true,
        });
        CHECK(window.restoreState(settings));
        CHECK_NEAR(window.size().width, 440.0f, 1.0f);
        CHECK_NEAR(window.size().height, 280.0f, 1.0f);
    }
    std::filesystem::remove(path, error);
}

TEST_CASE("settings.plugin_loader") {
    const ui::Result<ui::Plugin> plugin = ui::Plugin::load(std::filesystem::path(L"kernel32.dll"));
    REQUIRE(plugin.has_value());
    CHECK(plugin->isValid());
    CHECK(plugin->symbol("GetCurrentProcessId") != nullptr);
    CHECK(plugin->symbol("NoSuchSymbol") == nullptr);
    CHECK(!ui::Plugin::load(std::filesystem::path(L"nonexistent-aurora-plugin.dll")).has_value());
}

TEST_CASE("settings.plugin_entry_contract") {
    const ui::Result<ui::Plugin> plugin = ui::Plugin::load(std::filesystem::path(L"kernel32.dll"));
    REQUIRE(plugin.has_value());
    const ui::Result<ui::PluginDescriptor> descriptor = plugin->initialize(1);
    CHECK(!descriptor.has_value());
}

TEST_CASE("settings.com_apartment") {
    ui::ComApartment apartment(true);
    CHECK(apartment.isValid());
}

TEST_CASE("settings.application_theme") {
    const auto path = std::filesystem::current_path() / "aurora-app-settings-test.ini";
    std::error_code error;
    std::filesystem::remove(path, error);
    auto* application = ui::Application::instance();
    REQUIRE(application != nullptr);
    application->setTheme(ui::Theme::dark());
    {
        ui::Settings settings(path);
        application->saveSettings(settings);
        CHECK(settings.sync().has_value());
    }
    application->setTheme(ui::Theme::light());
    {
        ui::Settings settings(path);
        CHECK(application->restoreSettings(settings));
        CHECK(application->theme().isDark());
    }
    application->setTheme(ui::Theme::light());
    std::filesystem::remove(path, error);
}

TEST_CASE("settings.plugin_manager") {
    ui::PluginManager manager;
    const auto kernel32 = std::filesystem::path(L"kernel32.dll");
    const ui::Result<ui::Plugin*> loaded = manager.load(kernel32);
    REQUIRE(loaded.has_value());
    CHECK_EQ(manager.count(), 1u);
    CHECK((*loaded)->isValid());
    CHECK(manager.load(kernel32).has_value());
    CHECK_EQ(manager.count(), 1u);
    CHECK(manager.reload(kernel32).has_value());
    CHECK_EQ(manager.count(), 1u);
    CHECK(manager.unload(kernel32));
    CHECK_EQ(manager.count(), 0u);
    manager.clear();
}

TEST_CASE("settings.service_registry") {
    ui::ServiceRegistry registry;
    int value = 42;
    registry.registerService("answer", [&]() -> void* { return &value; });
    CHECK(registry.contains("answer"));
    CHECK_EQ(registry.size(), 1u);
    CHECK_EQ(registry.resolve("answer"), static_cast<void*>(&value));
    CHECK(registry.resolve("missing") == nullptr);
    registry.clear();
    CHECK_EQ(registry.size(), 0u);
}

TEST_CASE("settings.plugin_manifest") {
    const auto path = std::filesystem::current_path() / "aurora-plugin-test.manifest";
    std::error_code error;
    std::filesystem::remove(path, error);
    {
        std::ofstream stream(path, std::ios::binary | std::ios::trunc);
        stream << "name=my-plugin\nversion=1.2.0\nentry=my_entry\nabi=1\ndependencies=a,b\n";
    }
    const ui::Result<ui::PluginManifest> manifest = ui::loadPluginManifest(path);
    REQUIRE(manifest.has_value());
    CHECK_EQ(manifest->name, std::string("my-plugin"));
    CHECK_EQ(manifest->version, std::string("1.2.0"));
    CHECK_EQ(manifest->entry, std::string("my_entry"));
    CHECK_EQ(manifest->abi_version, 1u);
    CHECK_EQ(manifest->dependencies.size(), 2u);

    const ui::Result<ui::Plugin> plugin = ui::Plugin::load(std::filesystem::path(L"kernel32.dll"));
    REQUIRE(plugin.has_value());
    CHECK(!plugin->initialize(manifest->abi_version, manifest->entry).has_value());
    std::filesystem::remove(path, error);
}

TEST_CASE("settings.com_ptr") {
    struct FakeCom {
        int references = 1;
        void Release() { --references; }
    };
    FakeCom object;
    ui::ComPtr<FakeCom> pointer(&object);
    CHECK(pointer.get() == &object);
    CHECK(static_cast<bool>(pointer));
    CHECK_EQ(object.references, 1);
    pointer.reset();
    CHECK(pointer.get() == nullptr);
    CHECK_EQ(object.references, 0);
    pointer = ui::ComPtr<FakeCom>(&object);
    CHECK(static_cast<bool>(pointer));
    FakeCom* detached = pointer.detach();
    CHECK(detached == &object);
    CHECK(pointer.get() == nullptr);
}


TEST_CASE("settings.plugin_manager_hot_reload") {
    ui::PluginManager manager;
    const std::filesystem::path path(L"kernel32.dll");
    const ui::Result<ui::Plugin*> loaded = manager.load(path);
    REQUIRE(loaded.has_value());
    CHECK_EQ(manager.count(), 1u);
    const ui::Result<ui::Plugin*> reloaded = manager.reload(path);
    REQUIRE(reloaded.has_value());
    CHECK_EQ(manager.count(), 1u);
    CHECK(manager.unload(path));
    CHECK_EQ(manager.count(), 0u);
}





TEST_CASE("settings.plugin_host_resolve") {
    const std::filesystem::path directory = "aurora-p5-plugin-manifests";
    std::error_code error;
    std::filesystem::remove_all(directory, error);
    std::filesystem::create_directories(directory, error);
    REQUIRE(!error);
    {
        std::ofstream stream(directory / "core.plugin.json", std::ios::binary | std::ios::trunc);
        stream << "name=core\nversion=1.0.0\nabi=1\n";
    }
    {
        std::ofstream stream(directory / "ui.plugin.json", std::ios::binary | std::ios::trunc);
        stream << "name=ui\nversion=1.0.0\nabi=1\ndependencies=core>=1.0.0\n";
    }
    const ui::PluginHost host(directory);
    const auto order = host.resolveAll();
    REQUIRE(order.has_value());
    CHECK_EQ(order->size(), 2u);
    CHECK_EQ(order->at(0), std::string("core"));
    CHECK_EQ(order->at(1), std::string("ui"));
    std::filesystem::remove_all(directory, error);
}

TEST_CASE("settings.drop_target") {
    ui::OleScope scope;
    (void)scope;
    ui::WindowOptions options{
        .title = "Drop target", .size = {320.0f, 200.0f},
        .minimumSize = {160.0f, 120.0f}, .resizable = false, .centered = false,
        .startMaximized = false, .darkTitleBar = false,
        .frame = ui::WindowFrame::Standard, .topMost = false, .toolWindow = true,
    };
    ui::Window window(options);
    ui::DropTarget target;
    const bool attached = target.attach(window.nativeHandle());
    if (attached) {
        CHECK(target.isAttached());
        target.detach();
    }
    CHECK(!target.isAttached());
}

TEST_CASE("settings.shell_integration") {
    CHECK(ui::ShellIntegration::setAppUserModelId("Aurora.UI.Test"));
    const std::filesystem::path path = "aurora-p7-recent.txt";
    {
        std::ofstream stream(path, std::ios::binary | std::ios::trunc);
        stream << "recent";
    }
    CHECK(ui::ShellIntegration::addRecentDocument(path));
    ui::WindowOptions options{
        .title = "Shell", .size = {320.0f, 200.0f},
        .minimumSize = {160.0f, 120.0f}, .resizable = false, .centered = false,
        .startMaximized = false, .darkTitleBar = false,
        .frame = ui::WindowFrame::Standard, .topMost = false, .toolWindow = true,
    };
    ui::Window window(options);
    const bool progress = ui::ShellIntegration::setTaskbarProgress(window.nativeHandle(), 0.5f);
    if (progress) {
        CHECK(ui::ShellIntegration::clearTaskbarProgress(window.nativeHandle()));
    }
    CHECK(!ui::ShellIntegration::setTaskbarProgress(nullptr, 0.5f));
    std::filesystem::remove(path);
}

TEST_CASE("settings.ole_automation") {
    ui::OleScope scope;
    (void)scope;
    const auto created = ui::OleAutomation::create("WScript.Shell");
    if (!created.has_value()) {
        SKIP_TEST("OLE automation is unavailable");
    }
    CHECK(created->isValid());
    const auto expanded = created->invoke("ExpandEnvironmentStrings", {"%TEMP%"});
    REQUIRE(expanded.has_value());
    CHECK(!expanded->empty());
    const auto invalid = created->invoke("NoSuchMethod", {});
    CHECK(!invalid.has_value());
}

TEST_CASE("settings.deployment_inspection") {
    const ui::DeploymentReport report = ui::Deployment::inspect();
    CHECK(report.checks.size() >= 6u);
    CHECK(report.ready());
    CHECK(ui::Deployment::missingRequiredDependencies().empty());
    bool has_webview = false;
    for (const auto& check : report.checks) {
        if (check.name == "WebView2Loader") {
            has_webview = true;
            CHECK(!check.required);
            CHECK_EQ(check.detail, check.present ? std::string("optional; required only for aurora:webview")
                                                : std::string("not loadable"));
        }
    }
    CHECK(has_webview);
}

TEST_CASE("settings.activex_host") {
    ui::OleScope scope;
    (void)scope;
    ui::WindowOptions options{
        .title = "ActiveX", .size = {480.0f, 360.0f},
        .minimumSize = {240.0f, 200.0f}, .resizable = true, .centered = false,
        .startMaximized = false, .darkTitleBar = false,
        .frame = ui::WindowFrame::Standard, .topMost = false, .toolWindow = true,
    };
    ui::Window window(options);
    auto& host = window.content().emplaceChild<ui::ActiveXHost>();
    host.setGeometry({20.0f, 20.0f, 400.0f, 260.0f});
    const bool created = host.create("Shell.Explorer");
    CHECK_EQ(host.isCreated(), created);
    if (created) {
        host.close();
    }
    CHECK(!host.isCreated());
}

TEST_CASE("settings.diagnostics_logging") {
    const std::filesystem::path log = "aurora-p8-diagnostics.log";
    std::filesystem::remove(log);
    REQUIRE(ui::Diagnostics::initialize(log));
    CHECK_EQ(ui::Diagnostics::logFile(), log);
    ui::Diagnostics::log("info", "hello diagnostics");
    ui::Diagnostics::log("warn", "warning entry");
    ui::Diagnostics::shutdown();
    {
        std::ifstream stream(log, std::ios::binary);
        REQUIRE(stream.good());
        const std::string content((std::istreambuf_iterator<char>(stream)),
                                  std::istreambuf_iterator<char>());
        CHECK(content.find("hello diagnostics") != std::string::npos);
        CHECK(content.find("[warn]") != std::string::npos);
    }
    ui::Diagnostics::installCrashHandler("aurora-p8-dumps");
    std::filesystem::remove(log);
    std::filesystem::remove_all("aurora-p8-dumps");
}


TEST_CASE("settings.plugin_sdk_sample") {
    const std::filesystem::path path = "aurora_sample_plugin.dll";
    const auto loaded = ui::Plugin::load(path);
    if (!loaded.has_value()) {
        SKIP_TEST("sample plugin DLL is unavailable");
    }
    const auto descriptor = loaded->initialize(1);
    REQUIRE(descriptor.has_value());
    CHECK_EQ(descriptor->abi_version, 1u);
    CHECK_EQ(std::string(descriptor->name), std::string("aurora-sample-plugin"));
    CHECK_EQ(std::string(descriptor->version), std::string("1.0.0"));
}

TEST_CASE("settings.p19.plugin_addresses") {
    ui::PluginManager plugins;
    REQUIRE(plugins.load(L"kernel32.dll").has_value());
    const auto first = reinterpret_cast<std::uintptr_t>(plugins.at(0));
    REQUIRE(plugins.load(L"user32.dll").has_value());
    CHECK(first == reinterpret_cast<std::uintptr_t>(plugins.at(0)));
    const auto second = reinterpret_cast<std::uintptr_t>(plugins.at(1));
    REQUIRE(plugins.unload(L"kernel32.dll"));
    CHECK(second == reinterpret_cast<std::uintptr_t>(plugins.at(0)));
}

#ifdef AURORA_PLUGIN_FIXTURE
TEST_CASE("settings.p19.manifest_activation") {
    auto loaded = ui::Plugin::load("aurora_sample_plugin.dll");
    REQUIRE(loaded.has_value());
    const auto dir = std::filesystem::current_path() /
        ("aurora-p19-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    REQUIRE(std::filesystem::create_directory(dir));
    struct Cleanup {
        std::filesystem::path path;
        ~Cleanup() { std::error_code ec; std::filesystem::remove_all(path, ec); }
    } cleanup{dir};
    const std::filesystem::path source = AURORA_PLUGIN_FIXTURE;
    std::filesystem::copy_file(source, dir / "sample.dll");
    auto manifest = [&](std::string abi, std::string entry, std::string version) {
        std::ofstream(dir / "sample.plugin.json")
            << "name=aurora-sample-plugin\nversion=" << version << "\nabi=" << abi
            << "\nentry=" << entry << "\n";
    };
    int trace = 0;
    ui::PluginHost host(dir);
    manifest("9", "aurora_plugin_init", "1.0.0");
    CHECK(!host.loadAll().has_value());
    CHECK(host.count() == 0);
    manifest("1", "missing_init", "1.0.0");
    CHECK(!host.loadAll().has_value());
    manifest("1", "aurora_plugin_init", "2.0.0");
    CHECK(!host.loadAll().has_value());
    manifest("1", "aurora_plugin_init", "1.0.0");
    REQUIRE(host.loadAll().has_value());
    CHECK(host.count() == 1);
    auto* plugin = host.at(0);
    REQUIRE(plugin != nullptr);
    using Trace = void (*)(int*) noexcept;
    auto begin = reinterpret_cast<Trace>(plugin->symbol("aurora_sample_trace"));
    REQUIRE(begin != nullptr);
    begin(&trace);
    struct Counter {
        int* trace;
        ~Counter() { *trace = *trace * 10 + 2; }
    };
    auto counter = std::make_unique<Counter>();
    counter->trace = &trace;
    plugin->services().registerService<Counter>("counter", [service = std::move(counter)] {
        return service.get();
    });
    CHECK(plugin->services().resolve<Counter>("counter") != nullptr);
    CHECK(plugin->services().resolve<int>("counter") == nullptr);
    CHECK(host.reloadAll().has_value());
    CHECK(trace == 123);
    REQUIRE(host.at(0) != nullptr);
    CHECK(!host.at(0)->services().contains("counter"));
    std::ofstream(dir / "bad.plugin.json")
        << "name=zbad\nversion=1.0.0\nabi=1\ndependencies=aurora-sample-plugin\n";
    CHECK(!host.reloadAll().has_value());
    CHECK(host.count() == 0);
}

#endif
