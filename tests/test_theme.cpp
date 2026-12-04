// Unit tests for the built-in light/dark themes: palette roles, alpha values,
// defaultTheme() and typography/metrics sanity.
#include "aurora_test.hpp"

#include <cstdint>
#include <string>

#include "aurora/paint/font.hpp"
#include "aurora/theme/theme.hpp"

namespace {

using aurora::Color;
using aurora::Font;
using aurora::FontWeight;
using aurora::Palette;
using aurora::Theme;

struct RoleAlpha {
    const char* name;
    Color color;
    std::uint8_t expected_alpha;
};

void checkOpaqueRoles(const Palette& palette) {
    const RoleAlpha roles[] = {
        {"window", palette.window, 255},         {"surface", palette.surface, 255},
        {"surfaceAlt", palette.surfaceAlt, 255}, {"surfaceHover", palette.surfaceHover, 255},
        {"border", palette.border, 255},         {"borderStrong", palette.borderStrong, 255},
        {"text", palette.text, 255},             {"textSecondary", palette.textSecondary, 255},
        {"textDisabled", palette.textDisabled, 255},
        {"accent", palette.accent, 255},         {"accentHover", palette.accentHover, 255},
        {"accentPressed", palette.accentPressed, 255},
        {"onAccent", palette.onAccent, 255},     {"danger", palette.danger, 255},
        {"dangerHover", palette.dangerHover, 255},
        {"success", palette.success, 255},       {"warning", palette.warning, 255},
        {"separator", palette.separator, 255},
    };
    for (const RoleAlpha& role : roles) {
        ++aurora::test::detail::state().checks;
        if (role.color.a != role.expected_alpha) {
            aurora::test::detail::reportFailure(__FILE__, __LINE__,
                                                std::format("palette role '{}' alpha {} != {}", role.name,
                                                            static_cast<int>(role.color.a),
                                                            static_cast<int>(role.expected_alpha)));
        }
    }
}

void checkOverlayRoles(const Palette& palette) {
    CHECK_EQ(static_cast<int>(palette.hoverOverlay.a), 0x0F);
    CHECK_EQ(static_cast<int>(palette.pressedOverlay.a), 0x1F);
    CHECK_EQ(static_cast<int>(palette.selection.a), 0x40);
    CHECK_EQ(static_cast<int>(palette.focusRing.a), 0x66);
    CHECK_EQ(static_cast<int>(palette.scrollbarThumb.a), 0x26);
    CHECK_EQ(static_cast<int>(palette.scrollbarThumbHover.a), 0x40);
}

void checkTypography(const Theme& theme) {
    const Font* fonts[] = {&theme.fonts.body, &theme.fonts.bodyStrong, &theme.fonts.smallText,
                           &theme.fonts.title, &theme.fonts.heading, &theme.fonts.mono};
    for (const Font* font : fonts) {
        CHECK(!font->family().empty());
        CHECK(font->size() > 0.0f);
    }
    CHECK_EQ(theme.fonts.body.family(), std::string("Segoe UI"));
    CHECK_EQ(theme.fonts.body.size(), 14.0f);
    CHECK_EQ(theme.fonts.body.weight(), FontWeight::Normal);
    CHECK_EQ(theme.fonts.bodyStrong.weight(), FontWeight::SemiBold);
    CHECK_EQ(theme.fonts.heading.weight(), FontWeight::Bold);
    CHECK(theme.fonts.heading.size() > theme.fonts.body.size());
    CHECK(theme.fonts.title.size() > theme.fonts.body.size());
    CHECK(theme.fonts.smallText.size() < theme.fonts.body.size());
    CHECK_EQ(theme.fonts.mono.family(), std::string("Cascadia Mono"));
}

}  // namespace

TEST_CASE("theme.light_palette") {
    const Theme theme = Theme::light();
    CHECK_EQ(theme.name, std::string("light"));
    CHECK(!theme.dark_mode);
    CHECK(!theme.isDark());

    CHECK_EQ(theme.palette.window, (Color{0xF4, 0xF5, 0xF7, 255}));
    CHECK_EQ(theme.palette.surface, (Color{0xFF, 0xFF, 0xFF, 255}));
    CHECK_EQ(theme.palette.surfaceAlt, (Color{0xF0, 0xF2, 0xF5, 255}));
    CHECK_EQ(theme.palette.text, (Color{0x18, 0x20, 0x2A, 255}));
    CHECK_EQ(theme.palette.textSecondary, (Color{0x5B, 0x66, 0x73, 255}));
    CHECK_EQ(theme.palette.accent, (Color{0x2F, 0x6B, 0xFF, 255}));
    CHECK_EQ(theme.palette.onAccent, (Color{0xFF, 0xFF, 0xFF, 255}));
    CHECK_EQ(theme.palette.border, (Color{0xE1, 0xE5, 0xEA, 255}));

    checkOpaqueRoles(theme.palette);
    checkOverlayRoles(theme.palette);
}

TEST_CASE("theme.dark_palette") {
    const Theme theme = Theme::dark();
    CHECK_EQ(theme.name, std::string("dark"));
    CHECK(theme.dark_mode);
    CHECK(theme.isDark());

    CHECK_EQ(theme.palette.window, (Color{0x11, 0x13, 0x18, 255}));
    CHECK_EQ(theme.palette.surface, (Color{0x18, 0x1B, 0x21, 255}));
    CHECK_EQ(theme.palette.surfaceAlt, (Color{0x20, 0x24, 0x2B, 255}));
    CHECK_EQ(theme.palette.text, (Color{0xE9, 0xEC, 0xF1, 255}));
    CHECK_EQ(theme.palette.textSecondary, (Color{0x9B, 0xA5, 0xB4, 255}));
    CHECK_EQ(theme.palette.accent, (Color{0x5B, 0x8C, 0xFF, 255}));
    CHECK_EQ(theme.palette.border, (Color{0x2B, 0x31, 0x3A, 255}));

    checkOpaqueRoles(theme.palette);
    checkOverlayRoles(theme.palette);
}

TEST_CASE("theme.light_and_dark_differ") {
    const Theme light = Theme::light();
    const Theme dark = Theme::dark();

    CHECK(light.palette.window != dark.palette.window);
    CHECK(light.palette.surface != dark.palette.surface);
    CHECK(light.palette.text != dark.palette.text);
    CHECK(light.palette.textSecondary != dark.palette.textSecondary);
    CHECK(light.palette.accent != dark.palette.accent);
    CHECK(light.palette.border != dark.palette.border);

    // Dark text must be lighter than the dark surface it sits on.
    const Color dark_text = dark.palette.text;
    const Color dark_surface = dark.palette.surface;
    CHECK(static_cast<int>(dark_text.r) + static_cast<int>(dark_text.g) + static_cast<int>(dark_text.b) >
          static_cast<int>(dark_surface.r) + static_cast<int>(dark_surface.g) + static_cast<int>(dark_surface.b));

    // Light text must be darker than the light surface.
    const Color light_text = light.palette.text;
    const Color light_surface = light.palette.surface;
    CHECK(static_cast<int>(light_text.r) + static_cast<int>(light_text.g) + static_cast<int>(light_text.b) <
          static_cast<int>(light_surface.r) + static_cast<int>(light_surface.g) + static_cast<int>(light_surface.b));

    CHECK_EQ(light.fonts.body.family(), dark.fonts.body.family());
}

TEST_CASE("theme.default_theme") {
    const Theme& first = aurora::defaultTheme();
    const Theme& second = aurora::defaultTheme();
    // Built-in fallback theme: light, stable reference, valid fonts/colors.
    CHECK_EQ(&first, &second);
    CHECK_EQ(first.name, std::string("light"));
    CHECK(!first.isDark());
    CHECK_EQ(first.palette.accent, Theme::light().palette.accent);
    CHECK_EQ(first.palette.window, Theme::light().palette.window);
    CHECK(first.fonts.body.size() > 0.0f);
    CHECK(!first.fonts.body.family().empty());
}

TEST_CASE("theme.typography") {
    const Theme light = Theme::light();
    const Theme dark = Theme::dark();
    checkTypography(light);
    checkTypography(dark);
}

TEST_CASE("theme.metrics") {
    const Theme theme = Theme::light();
    const aurora::Metrics& metrics = theme.metrics;
    CHECK_NEAR(metrics.cornerRadius, 10.0f, 1.0e-5f);
    CHECK_NEAR(metrics.controlRadius, 6.0f, 1.0e-5f);
    CHECK_NEAR(metrics.controlHeight, 36.0f, 1.0e-5f);
    CHECK_NEAR(metrics.inputHeight, 34.0f, 1.0e-5f);
    CHECK_NEAR(metrics.spacing, 8.0f, 1.0e-5f);
    CHECK_NEAR(metrics.padding, 16.0f, 1.0e-5f);
    CHECK_NEAR(metrics.borderWidth, 1.0f, 1.0e-5f);
    CHECK_NEAR(metrics.focusRingWidth, 2.0f, 1.0e-5f);
    CHECK(metrics.scrollbarWidth > 0.0f);
    CHECK(metrics.sliderTrackHeight > 0.0f);
    CHECK(metrics.titleBarHeight > 0.0f);
    CHECK(metrics.menuBarHeight > 0.0f);
    CHECK(metrics.statusBarHeight > 0.0f);
    CHECK(metrics.listItemHeight > 0.0f);
    CHECK(metrics.tabHeight > 0.0f);
    CHECK(metrics.controlHeight > metrics.borderWidth);

    // Metrics are shared by both built-in themes.
    CHECK_NEAR(Theme::dark().metrics.controlHeight, metrics.controlHeight, 1.0e-5f);
}

TEST_CASE("theme.font_value_semantics") {
    const Font body = Theme::light().fonts.body;
    const Font larger = body.withSize(20.0f);
    CHECK_EQ(larger.size(), 20.0f);
    CHECK_EQ(larger.family(), body.family());
    CHECK_EQ(larger, body.withSize(20.0f));
    CHECK(larger != body);

    const Font bold = body.withWeight(FontWeight::Bold);
    CHECK_EQ(bold.weight(), FontWeight::Bold);
    CHECK(bold != body);

    const Font italic = body.withItalic(true);
    CHECK(italic.italic());
    CHECK(!body.italic());
    CHECK(italic != body);

    const Font system = Font::systemUi();
    CHECK_EQ(system.family(), std::string("Segoe UI"));
    CHECK_EQ(system.size(), 14.0f);
    CHECK_EQ(system, Font("Segoe UI", 14.0f));
}
