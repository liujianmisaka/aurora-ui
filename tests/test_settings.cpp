#include <cstdio>

import std;
import aurora;

#include "aurora_test.inc"

namespace {
namespace ui = aurora;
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
