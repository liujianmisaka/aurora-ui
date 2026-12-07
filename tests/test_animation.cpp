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
