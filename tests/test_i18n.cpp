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
