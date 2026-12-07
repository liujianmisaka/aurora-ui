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



