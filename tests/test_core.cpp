// Unit tests for core value types: geometry, colors, insets, modifiers and
// layout constraints. No Application/GDI+ dependency.
#include "aurora_test.hpp"

#include <cstdint>
#include <optional>
#include <string>

#include "aurora/core/types.hpp"
#include "aurora/layout/layout.hpp"

namespace {

using aurora::Align;
using aurora::Color;
using aurora::Constraints;
using aurora::FocusPolicy;
using aurora::Insets;
using aurora::Modifier;
using aurora::Point;
using aurora::Rect;
using aurora::Size;

bool nearlyRect(Rect left, Rect right) {
    return aurora::nearlyEqual(left.x, right.x) && aurora::nearlyEqual(left.y, right.y) &&
           aurora::nearlyEqual(left.width, right.width) && aurora::nearlyEqual(left.height, right.height);
}

}  // namespace

TEST_CASE("core.point_arithmetic") {
    const Point a{1.0f, 2.0f};
    const Point b{3.0f, 4.0f};

    CHECK_EQ(a + b, (Point{4.0f, 6.0f}));
    CHECK_EQ(b - a, (Point{2.0f, 2.0f}));
    CHECK_EQ(-a, (Point{-1.0f, -2.0f}));
    CHECK_EQ(a * 3.0f, (Point{3.0f, 6.0f}));
    CHECK_EQ(a / 2.0f, (Point{0.5f, 1.0f}));
    CHECK(a != b);
    CHECK_EQ(Point{}, (Point{0.0f, 0.0f}));

    Point changed = a;
    changed += b;
    CHECK_EQ(changed, (Point{4.0f, 6.0f}));
    changed -= b;
    CHECK_EQ(changed, a);
}

TEST_CASE("core.size_operations") {
    const Size size{2.0f, 3.0f};
    CHECK(!size.isEmpty());
    CHECK((Size{0.0f, 3.0f}.isEmpty()));
    CHECK((Size{2.0f, 0.0f}.isEmpty()));
    CHECK_NEAR(size.area(), 6.0f, 1.0e-5f);

    CHECK_EQ(size.expandedTo(Size{4.0f, 1.0f}), (Size{4.0f, 3.0f}));
    CHECK_EQ(size.boundedTo(Size{4.0f, 1.0f}), (Size{2.0f, 1.0f}));
    CHECK_EQ(size.scaled(2.0f), (Size{4.0f, 6.0f}));
    CHECK_EQ((size + Size{1.0f, 1.0f}), (Size{3.0f, 4.0f}));
    CHECK_EQ((size - Size{1.0f, 1.0f}), (Size{1.0f, 2.0f}));
    CHECK((size != Size{2.0f, 4.0f}));
    CHECK_EQ(Size{}, (Size{0.0f, 0.0f}));
}

TEST_CASE("core.insets") {
    const Insets all = Insets::all(4.0f);
    CHECK_EQ(all.left, 4.0f);
    CHECK_EQ(all.top, 4.0f);
    CHECK_EQ(all.right, 4.0f);
    CHECK_EQ(all.bottom, 4.0f);
    CHECK_EQ(all.horizontal(), 8.0f);
    CHECK_EQ(all.vertical(), 8.0f);
    CHECK(!all.isEmpty());

    const Insets symmetric = Insets::symmetric(3.0f, 5.0f);
    CHECK_EQ(symmetric.left, 3.0f);
    CHECK_EQ(symmetric.top, 5.0f);
    CHECK_EQ(symmetric.right, 3.0f);
    CHECK_EQ(symmetric.bottom, 5.0f);
    CHECK_EQ(Insets{}.horizontal(), 0.0f);
    CHECK(Insets{}.isEmpty());
}

TEST_CASE("core.rect_geometry") {
    const Rect rect{10.0f, 20.0f, 100.0f, 50.0f};
    CHECK_EQ(rect.left(), 10.0f);
    CHECK_EQ(rect.top(), 20.0f);
    CHECK_EQ(rect.right(), 110.0f);
    CHECK_EQ(rect.bottom(), 70.0f);
    CHECK_EQ(rect.position(), (Point{10.0f, 20.0f}));
    CHECK_EQ(rect.size(), (Size{100.0f, 50.0f}));
    CHECK_EQ(rect.center(), (Point{60.0f, 45.0f}));
    CHECK(!rect.isEmpty());
    CHECK((Rect{0.0f, 0.0f, 0.0f, 10.0f}.isEmpty()));

    CHECK_EQ(Rect(Point{1.0f, 2.0f}, Size{3.0f, 4.0f}), (Rect{1.0f, 2.0f, 3.0f, 4.0f}));
}

TEST_CASE("core.rect_contains") {
    const Rect rect{10.0f, 20.0f, 100.0f, 50.0f};
    CHECK(rect.contains(Point{10.0f, 20.0f}));
    CHECK(rect.contains(Point{109.5f, 69.5f}));
    // Right/bottom edges are exclusive.
    CHECK(!rect.contains(Point{110.0f, 20.0f}));
    CHECK(!rect.contains(Point{10.0f, 70.0f}));
    CHECK(!rect.contains(Point{9.0f, 20.0f}));

    CHECK(rect.contains(Rect{20.0f, 30.0f, 50.0f, 30.0f}));
    CHECK(rect.contains(rect));
    CHECK(!rect.contains(Rect{5.0f, 30.0f, 50.0f, 30.0f}));
    CHECK(!rect.contains(Rect{20.0f, 30.0f, 100.0f, 30.0f}));
}

TEST_CASE("core.rect_intersection_and_union") {
    const Rect a{0.0f, 0.0f, 10.0f, 10.0f};
    CHECK(a.intersects(Rect{5.0f, 5.0f, 10.0f, 10.0f}));
    CHECK(!a.intersects(Rect{10.0f, 0.0f, 10.0f, 10.0f}));
    CHECK(!a.intersects(Rect{-20.0f, -20.0f, 10.0f, 10.0f}));
    CHECK(a.intersects(a));

    CHECK_EQ(a.intersected(Rect{5.0f, 5.0f, 10.0f, 10.0f}), (Rect{5.0f, 5.0f, 5.0f, 5.0f}));
    CHECK(a.intersected(Rect{50.0f, 50.0f, 5.0f, 5.0f}).isEmpty());
    CHECK_EQ(a.intersected(a), a);

    CHECK_EQ(a.united(Rect{20.0f, 20.0f, 5.0f, 5.0f}), (Rect{0.0f, 0.0f, 25.0f, 25.0f}));
    CHECK_EQ(Rect{}.united(Rect{1.0f, 2.0f, 3.0f, 4.0f}), (Rect{1.0f, 2.0f, 3.0f, 4.0f}));
    CHECK_EQ(a.united(Rect{}), a);
}

TEST_CASE("core.rect_adjustments") {
    const Rect rect{10.0f, 20.0f, 100.0f, 50.0f};

    CHECK_EQ(rect.adjusted(5.0f, 5.0f, 5.0f, 5.0f), (Rect{15.0f, 25.0f, 90.0f, 40.0f}));
    CHECK_EQ(rect.deflated(Insets::all(5.0f)), (Rect{15.0f, 25.0f, 90.0f, 40.0f}));
    CHECK_EQ(rect.expanded(Insets::all(5.0f)), (Rect{5.0f, 15.0f, 110.0f, 60.0f}));
    CHECK_EQ(rect.inflated(5.0f), (Rect{5.0f, 15.0f, 110.0f, 60.0f}));
    CHECK_EQ(rect.translated(5.0f, -5.0f), (Rect{15.0f, 15.0f, 100.0f, 50.0f}));
    CHECK_EQ(rect.translated(Point{1.0f, 2.0f}), (Rect{11.0f, 22.0f, 100.0f, 50.0f}));
    CHECK_EQ(rect.movedTo(Point{1.0f, 2.0f}), (Rect{1.0f, 2.0f, 100.0f, 50.0f}));
    CHECK(rect != rect.translated(1.0f, 0.0f));
    CHECK(nearlyRect(rect.deflated(Insets{1.0f, 2.0f, 3.0f, 4.0f}), Rect{11.0f, 22.0f, 96.0f, 44.0f}));
}

TEST_CASE("core.color_construction") {
    const Color color = Color::fromRgb(0x12, 0x34, 0x56);
    CHECK_EQ(color.r, std::uint8_t{0x12});
    CHECK_EQ(color.g, std::uint8_t{0x34});
    CHECK_EQ(color.b, std::uint8_t{0x56});
    CHECK_EQ(color.a, std::uint8_t{255});

    const Color argb = Color::fromArgb(0x80FF1020u);
    CHECK_EQ(argb.a, std::uint8_t{0x80});
    CHECK_EQ(argb.r, std::uint8_t{0xFF});
    CHECK_EQ(argb.g, std::uint8_t{0x10});
    CHECK_EQ(argb.b, std::uint8_t{0x20});
    CHECK_EQ(argb.argb(), 0x80FF1020u);

    CHECK(Color::transparent().a == 0);
    CHECK_EQ(Color{}, (Color{0, 0, 0, 255}));
    CHECK(Color::fromRgb(1, 2, 3) != Color::fromRgb(1, 2, 4));
}

TEST_CASE("core.color_alpha") {
    const Color color = Color::fromRgb(10, 20, 30);
    CHECK_EQ(color.withAlpha(128), (Color{10, 20, 30, 128}));
    CHECK_EQ(color.withAlphaF(0.5f).a, std::uint8_t{128});
    CHECK_EQ(color.withAlphaF(1.0f).a, std::uint8_t{255});
    CHECK_EQ(color.withAlphaF(0.0f).a, std::uint8_t{0});
    CHECK_EQ(color.withAlphaF(2.0f).a, std::uint8_t{255});
    CHECK_EQ(color.withAlphaF(-1.0f).a, std::uint8_t{0});
}

TEST_CASE("core.color_hex") {
    const std::optional<Color> alpha_hex = Color::fromHex("#80FF1020");
    REQUIRE(alpha_hex.has_value());
    CHECK_EQ(*alpha_hex, (Color{0xFF, 0x10, 0x20, 0x80}));

    const std::optional<Color> rgb_hex = Color::fromHex("#2F6BFF");
    REQUIRE(rgb_hex.has_value());
    CHECK_EQ(*rgb_hex, (Color{0x2F, 0x6B, 0xFF, 255}));

    const std::optional<Color> lower_no_hash = Color::fromHex("2f6bff");
    REQUIRE(lower_no_hash.has_value());
    CHECK_EQ(*lower_no_hash, *rgb_hex);

    const std::optional<Color> short_hex = Color::fromHex("#F0A");
    REQUIRE(short_hex.has_value());
    CHECK_EQ(*short_hex, (Color{0xFF, 0x00, 0xAA, 255}));

    CHECK(!Color::fromHex("").has_value());
    CHECK(!Color::fromHex("#").has_value());
    CHECK(!Color::fromHex("#12345").has_value());
    CHECK(!Color::fromHex("#GGGGGG").has_value());
    CHECK(!Color::fromHex("#12 456").has_value());

    CHECK_EQ((Color{0x2F, 0x6B, 0xFF}.toHex()), std::string("#2F6BFF"));
    CHECK_EQ((Color{0x2F, 0x6B, 0xFF, 0x40}.toHex(true)), std::string("#402F6BFF"));
}

TEST_CASE("core.color_mix") {
    const Color black = Color::fromRgb(0, 0, 0);
    const Color white = Color::fromRgb(255, 255, 255);

    CHECK_EQ(aurora::mix(black, white, 0.0f), black);
    CHECK_EQ(aurora::mix(black, white, 1.0f), white);
    const Color middle = aurora::mix(black, white, 0.5f);
    CHECK_EQ(middle.r, std::uint8_t{127});
    CHECK_EQ(middle.g, std::uint8_t{127});
    CHECK_EQ(middle.b, std::uint8_t{127});
    CHECK_EQ(middle.a, std::uint8_t{255});

    // t is clamped into [0, 1].
    CHECK_EQ(aurora::mix(black, white, 2.0f), white);
    CHECK_EQ(aurora::mix(black, white, -1.0f), black);

    const Color red{255, 0, 0, 255};
    const Color blue{0, 0, 255, 0};
    const Color mixed = aurora::mix(red, blue, 0.5f);
    CHECK_EQ(mixed.r, std::uint8_t{127});
    CHECK_EQ(mixed.b, std::uint8_t{127});
    CHECK_EQ(mixed.a, std::uint8_t{127});
}

TEST_CASE("core.scalar_helpers") {
    CHECK_EQ(aurora::clampf(5.0f, 0.0f, 10.0f), 5.0f);
    CHECK_EQ(aurora::clampf(-1.0f, 0.0f, 10.0f), 0.0f);
    CHECK_EQ(aurora::clampf(11.0f, 0.0f, 10.0f), 10.0f);

    CHECK_EQ(aurora::lerp(10.0f, 20.0f, 0.5f), 15.0f);
    CHECK_EQ(aurora::lerp(10.0f, 20.0f, -1.0f), 10.0f);
    CHECK_EQ(aurora::lerp(10.0f, 20.0f, 2.0f), 20.0f);

    CHECK_EQ(aurora::roundToInt(1.5f), 2);
    CHECK_EQ(aurora::roundToInt(2.4f), 2);
    CHECK_EQ(aurora::roundToInt(-1.5f), -2);
    CHECK_EQ(aurora::roundToInt(0.0f), 0);

    CHECK(aurora::nearlyEqual(1.0f, 1.00005f));
    CHECK(aurora::nearlyEqual(1.0f, 1.0f));
    CHECK(!aurora::nearlyEqual(1.0f, 1.01f));
    CHECK(aurora::nearlyEqual(1.0f, 1.001f, 0.01f));
}

TEST_CASE("core.modifier_flags") {
    const Modifier combined = Modifier::Shift | Modifier::Control;
    CHECK(aurora::hasModifier(combined, Modifier::Shift));
    CHECK(aurora::hasModifier(combined, Modifier::Control));
    CHECK(!aurora::hasModifier(combined, Modifier::Alt));
    CHECK(!aurora::hasModifier(Modifier::None, Modifier::Shift));
    CHECK_EQ(aurora::hasModifier(Modifier::Shift | Modifier::Alt, Modifier::Alt), true);

    const Modifier intersected = combined & Modifier::Shift;
    CHECK_EQ(intersected, Modifier::Shift);
    CHECK_EQ(aurora::hasModifier(intersected, Modifier::Control), false);
}

TEST_CASE("core.focus_policy_flags") {
    CHECK(aurora::hasFocusPolicy(FocusPolicy::StrongFocus, FocusPolicy::Click));
    CHECK(aurora::hasFocusPolicy(FocusPolicy::StrongFocus, FocusPolicy::Tab));
    CHECK(aurora::hasFocusPolicy(FocusPolicy::Click, FocusPolicy::Click));
    CHECK(!aurora::hasFocusPolicy(FocusPolicy::Click, FocusPolicy::Tab));
    CHECK(!aurora::hasFocusPolicy(FocusPolicy::None, FocusPolicy::Click));
    CHECK_EQ(FocusPolicy::Click | FocusPolicy::Tab, FocusPolicy::StrongFocus);
}

TEST_CASE("core.constraints") {
    const Constraints tight = Constraints::tight(Size{100.0f, 50.0f});
    CHECK_EQ(tight.min, (Size{100.0f, 50.0f}));
    CHECK_EQ(tight.max, (Size{100.0f, 50.0f}));
    CHECK_EQ(tight.constrain(Size{200.0f, 10.0f}), (Size{100.0f, 50.0f}));
    CHECK(tight.hasBoundedWidth());
    CHECK(tight.hasBoundedHeight());

    const Constraints loose = Constraints::loose();
    CHECK_EQ(loose.min, (Size{0.0f, 0.0f}));
    CHECK_EQ(loose.max.width, Constraints::unbounded());
    CHECK_EQ(loose.max.height, Constraints::unbounded());
    CHECK(!loose.hasBoundedWidth());
    CHECK(!loose.hasBoundedHeight());
    CHECK_EQ(loose.constrain(Size{200.0f, 10.0f}), (Size{200.0f, 10.0f}));

    const Constraints fixed_width = Constraints::fixedWidth(120.0f);
    CHECK_EQ(fixed_width.min.width, 120.0f);
    CHECK_EQ(fixed_width.max.width, 120.0f);
    CHECK(fixed_width.hasBoundedWidth());
    CHECK(!fixed_width.hasBoundedHeight());
    CHECK_EQ(fixed_width.constrain(Size{50.0f, 10.0f}), (Size{120.0f, 10.0f}));

    const Constraints fixed_height = Constraints::fixedHeight(40.0f);
    CHECK_EQ(fixed_height.min.height, 40.0f);
    CHECK_EQ(fixed_height.max.height, 40.0f);
    CHECK_EQ(fixed_height.constrain(Size{50.0f, 10.0f}), (Size{50.0f, 40.0f}));

    const Constraints deflated = tight.deflated(Insets::all(10.0f));
    CHECK_EQ(deflated.min, (Size{80.0f, 30.0f}));
    CHECK_EQ(deflated.max, (Size{80.0f, 30.0f}));

    const Constraints loosened = tight.loosen();
    CHECK_EQ(loosened.min, (Size{0.0f, 0.0f}));
    CHECK_EQ(loosened.max, (Size{100.0f, 50.0f}));
}

TEST_CASE("core.shared_enums") {
    // Key codes intentionally mirror Win32 virtual-key codes.
    CHECK_EQ(static_cast<int>(aurora::Key::Tab), 0x09);
    CHECK_EQ(static_cast<int>(aurora::Key::Enter), 0x0D);
    CHECK_EQ(static_cast<int>(aurora::Key::Escape), 0x1B);
    CHECK_EQ(static_cast<int>(aurora::Key::A), 0x41);
    CHECK_EQ(static_cast<int>(aurora::Key::F1), 0x70);
    CHECK_EQ(static_cast<int>(aurora::Key::Delete), 0x2E);

    CHECK_EQ(static_cast<int>(Align::Start), 0);
    CHECK_EQ(static_cast<int>(Align::Center), 1);
    CHECK_EQ(static_cast<int>(Align::End), 2);
    CHECK_EQ(static_cast<int>(Align::Stretch), 3);
}
