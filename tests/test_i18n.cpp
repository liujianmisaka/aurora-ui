#include <cstdio>

import std;
import aurora;

#include "aurora_test.inc"

namespace {
namespace ui = aurora;
}

TEST_CASE("i18n.catalog_lookup") {
    ui::Translator translator;
    translator.addCatalog("en", {{"hello", "Hello"}, {"bye", "Bye"}});
    translator.addCatalog("zh", {{"hello", "你好"}});
    translator.setLanguage("zh");
    CHECK_EQ(translator.translate("hello"), std::string("你好"));
    CHECK_EQ(translator.translate("bye"), std::string("bye"));
    translator.setLanguage("en");
    CHECK_EQ(translator.translate("hello"), std::string("Hello"));
    CHECK_EQ(translator.language(), std::string("en"));
}

TEST_CASE("i18n.catalog_file") {
    const auto path = std::filesystem::current_path() / "aurora-i18n-test.zh.txt";
    std::error_code error;
    std::filesystem::remove(path, error);
    {
        std::ofstream stream(path, std::ios::binary | std::ios::trunc);
        stream << "# catalog\nhello=你好\nfile=文件\n";
    }
    ui::Translator translator;
    CHECK(translator.loadCatalogFromFile(path).has_value());
    translator.setLanguage("aurora-i18n-test.zh");
    CHECK_EQ(translator.translate("hello"), std::string("你好"));
    CHECK_EQ(translator.translate("file"), std::string("文件"));
    std::filesystem::remove(path, error);
}

TEST_CASE("i18n.widget_retranslate") {
    ui::translator().addCatalog("en", {{"hello", "Hello"}});
    ui::translator().addCatalog("zh", {{"hello", "你好"}});
    ui::Window window(ui::WindowOptions{
        .title = "i18n",
        .size = {320.0f, 200.0f},
        .minimumSize = {160.0f, 120.0f},
        .resizable = false,
        .centered = false,
        .startMaximized = false,
        .darkTitleBar = false,
        .frame = ui::WindowFrame::Standard,
        .topMost = false,
        .toolWindow = true,
    });
    auto& label = window.content().emplaceChild<ui::Label>();
    label.setTextKey("hello");
    CHECK_EQ(label.text(), std::string("Hello"));
    auto& button = window.content().emplaceChild<ui::Button>();
    button.setTextKey("hello");
    if (auto* application = ui::Application::instance(); application != nullptr) {
        application->setLanguage("zh");
        CHECK_EQ(application->language(), std::string("zh"));
    }
    CHECK_EQ(label.text(), std::string("你好"));
    CHECK_EQ(button.text(), std::string("你好"));
    ui::translator().setLanguage("en");
}

TEST_CASE("i18n.window_title_key") {
    ui::translator().addCatalog("en", {{"title", "English title"}});
    ui::translator().addCatalog("zh", {{"title", "中文标题"}});
    ui::Window window(ui::WindowOptions{
        .title = "i18n",
        .size = {320.0f, 200.0f},
        .minimumSize = {160.0f, 120.0f},
        .resizable = false,
        .centered = false,
        .startMaximized = false,
        .darkTitleBar = false,
        .frame = ui::WindowFrame::Standard,
        .topMost = false,
        .toolWindow = true,
    });
    window.setTitleKey("title");
    CHECK_EQ(window.title(), std::string("English title"));
    if (auto* application = ui::Application::instance(); application != nullptr) {
        application->setLanguage("zh");
    }
    CHECK_EQ(window.title(), std::string("中文标题"));
    ui::translator().setLanguage("en");
}

TEST_CASE("i18n.tab_titles") {
    ui::translator().addCatalog("en", {{"tab.home", "Home"}});
    ui::translator().addCatalog("zh", {{"tab.home", "首页"}});
    ui::Window window(ui::WindowOptions{
        .title = "i18n",
        .size = {320.0f, 200.0f},
        .minimumSize = {160.0f, 120.0f},
        .resizable = false,
        .centered = false,
        .startMaximized = false,
        .darkTitleBar = false,
        .frame = ui::WindowFrame::Standard,
        .topMost = false,
        .toolWindow = true,
    });
    auto& tabs = window.content().emplaceChild<ui::TabView>();
    tabs.addTabKey("tab.home", std::make_unique<ui::Panel>());
    CHECK_EQ(std::string(tabs.tabTitle(0)), std::string("Home"));
    if (auto* application = ui::Application::instance(); application != nullptr) {
        application->setLanguage("zh");
    }
    CHECK_EQ(std::string(tabs.tabTitle(0)), std::string("首页"));
    ui::translator().setLanguage("en");
}

TEST_CASE("i18n.textbox_placeholder") {
    ui::translator().addCatalog("en", {{"hint", "Type here"}});
    ui::translator().addCatalog("zh", {{"hint", "请输入"}});
    ui::Window window(ui::WindowOptions{
        .title = "i18n",
        .size = {320.0f, 200.0f},
        .minimumSize = {160.0f, 120.0f},
        .resizable = false,
        .centered = false,
        .startMaximized = false,
        .darkTitleBar = false,
        .frame = ui::WindowFrame::Standard,
        .topMost = false,
        .toolWindow = true,
    });
    auto& box = window.content().emplaceChild<ui::TextBox>();
    box.setPlaceholderKey("hint");
    CHECK_EQ(box.placeholder(), std::string("Type here"));
    if (auto* application = ui::Application::instance(); application != nullptr) {
        application->setLanguage("zh");
    }
    CHECK_EQ(box.placeholder(), std::string("请输入"));
    ui::translator().setLanguage("en");
}

TEST_CASE("i18n.p18.tab_keys_follow_pages") {
    auto& catalog = ui::translator();
    const std::string original(catalog.language());
    catalog.addCatalog("tabs", {{"one", "First"}, {"two", "Second"}});
    ui::TabView tabs;
    tabs.addTabKey("one", std::make_unique<ui::Panel>());
    tabs.addTabKey("two", std::make_unique<ui::Panel>());
    CHECK(tabs.removeTab(0));
    catalog.setLanguage("tabs");
    tabs.retranslate();
    CHECK_EQ(tabs.tabTitle(0), std::string_view("Second"));
    tabs.clearTabs();
    tabs.addTab("literal", std::make_unique<ui::Panel>());
    tabs.retranslate();
    CHECK_EQ(tabs.tabTitle(0), std::string_view("literal"));
    catalog.setLanguage(original);
}
