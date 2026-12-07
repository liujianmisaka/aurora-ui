#include <cstdio>

import std;
import aurora;

#include "aurora_test.inc"

namespace {
namespace ui = aurora;
}

TEST_CASE("animation.value_and_finish") {
    ui::Animation animation(0.0f, 100.0f, std::chrono::milliseconds{1000}, ui::Easing::OutQuad);
    int changes = 0;
    bool finished = false;
    animation.valueChanged.connect([&](float) { ++changes; });
    animation.finished.connect([&] { finished = true; });
    CHECK(!animation.isRunning());
    animation.start();
    CHECK(animation.isRunning());
    animation.advance(std::chrono::milliseconds{500});
    CHECK_NEAR(animation.progress(), 0.5f, 1.0e-6f);
    CHECK_NEAR(animation.value(), 75.0f, 0.01f);
    CHECK(!finished);
    animation.advance(std::chrono::milliseconds{600});
    CHECK(!animation.isRunning());
    CHECK(finished);
    CHECK_NEAR(animation.value(), 100.0f, 1.0e-6f);
    CHECK(changes >= 2);
}

TEST_CASE("animation.easing_edges") {
    CHECK_NEAR(ui::applyEasing(ui::Easing::Linear, -1.0f), 0.0f, 1.0e-6f);
    CHECK_NEAR(ui::applyEasing(ui::Easing::Linear, 2.0f), 1.0f, 1.0e-6f);
    CHECK_NEAR(ui::applyEasing(ui::Easing::InQuad, 0.5f), 0.25f, 1.0e-6f);
    CHECK_NEAR(ui::applyEasing(ui::Easing::OutCubic, 0.5f), 0.875f, 1.0e-6f);
}

TEST_CASE("animation.manager_tick") {
    ui::Animation animation(0.0f, 10.0f, std::chrono::milliseconds{100});
    animation.start();
    CHECK_EQ(ui::animationManager().count(), 1u);
    ui::tickAnimations(std::chrono::milliseconds{50});
    CHECK_NEAR(animation.value(), 5.0f, 0.01f);
    ui::tickAnimations(std::chrono::milliseconds{60});
    CHECK(!animation.isRunning());
    CHECK_EQ(ui::animationManager().count(), 0u);
    CHECK_NEAR(animation.value(), 10.0f, 1.0e-6f);
}

TEST_CASE("animation.widget_geometry_transition") {
    ui::Window window(ui::WindowOptions{
        .title = "Aurora UI animation test",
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
    auto& panel = window.content().emplaceChild<ui::Panel>();
    panel.setGeometry({0.0f, 0.0f, 10.0f, 10.0f});
    std::unique_ptr<ui::Animation> animation =
        panel.animateGeometry({100.0f, 50.0f, 50.0f, 20.0f}, std::chrono::milliseconds{100});
    ui::tickAnimations(std::chrono::milliseconds{50});
    CHECK_NEAR(panel.geometry().x, 75.0f, 0.5f);
    CHECK_NEAR(panel.geometry().width, 40.0f, 0.5f);
    ui::tickAnimations(std::chrono::milliseconds{60});
    CHECK_NEAR(panel.geometry().x, 100.0f, 1.0e-6f);
    CHECK_NEAR(panel.geometry().height, 20.0f, 1.0e-6f);
}
