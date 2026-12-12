#include <cstdio>
import std;
import aurora;
#include "aurora_test.inc"

namespace {
namespace ui = aurora;
using namespace std::chrono_literals;

class RecordedWidget final : public ui::Widget {
public:
    RecordedWidget() : Widget("RecordedWidget") {
        auto& list = layer.commands();
        list.fillRect({0, 0, 120, 64}, {255, 255, 255});
        list.fillRect({8, 8, 40, 32}, {210, 30, 20});
        list.drawRect({2, 2, 102, 59}, {0, 0, 0});
        list.drawLine({1, 55}, {100, 55}, {0, 0, 255}, 2);
        std::string title = "OK";
        list.drawText({58, 8, 49, 36}, title, {10, 10, 10});
    }
    void paintEvent(ui::PaintEvent& e) override {
        if (cache) layer.draw(e.painter(), {0, 0, 120, 64});
        else layer.commands().replay(e.painter());
    }
    bool cache = false;
    ui::PaintLayer layer;
};

TEST_CASE("render.p24.recorded_commands_match_pixels_and_cache_revision_scale_budget") {
    ui::Window window({.size = {320, 240}, .toolWindow = true});
    auto& view = window.content().emplaceChild<RecordedWidget>();
    view.setGeometry({10, 10, 120, 64});
    auto direct = window.renderToImage(1);
    auto& layer = view.layer;
    CHECK_EQ(layer.commands().count(), 5u);
    view.cache = true;
    auto cached = window.renderToImage(1);
    auto first = direct.copyRgbPixels();
    auto second = cached.copyRgbPixels();
    REQUIRE(first && second);
    CHECK(*first == *second);
    CHECK_EQ(layer.stats().builds, 1u);
    CHECK_EQ(layer.stats().bytes, 120u * 64u * 4u);
    (void)window.renderToImage(1);
    CHECK_EQ(layer.stats().hits, 1u);
    layer.commands().fillRect({8, 8, 40, 32}, {1, 2, 250});
    auto changed = window.renderToImage(1);
    CHECK_EQ(changed.pixelAt(30, 30).b, 250);
    CHECK_EQ(layer.stats().builds, 2u);
    (void)window.renderToImage(2);
    CHECK_EQ(layer.stats().builds, 3u);
    layer.invalidate();
    CHECK_EQ(layer.stats().bytes, 0u);
    (void)window.renderToImage(2);
    CHECK_EQ(layer.stats().builds, 4u);
    layer.setByteLimit(64);
    auto fallback = window.renderToImage(1);
    CHECK_EQ(fallback.pixelAt(30, 30).b, 250);
    CHECK_EQ(layer.stats().bypasses, 1u);
    CHECK_EQ(layer.stats().bytes, 0u);
    ui::D2DRenderer d2d;
    REQUIRE(d2d.beginOffscreen({120, 64}));
    layer.commands().replay(d2d);
    d2d.end();
    auto native = d2d.toImage();
    REQUIRE(!native.isNull());
    CHECK_EQ(native.pixelAt(20, 20).b, 250);
    layer.commands().clear();
    CHECK_EQ(layer.commands().count(), 0u);
}

TEST_CASE("render.p24.gpu_reuse_partial_upload_reset") {
    for (auto target : {ui::PresentationBackend::Direct2D, ui::PresentationBackend::Dxgi}) {
        ui::Window window({.size = {320, 240}, .toolWindow = true});
        window.setPresentationBackend(target);
        window.show();
        auto initial = window.presentationInfo();
        REQUIRE(initial.frames > 0);
        if (initial.actual != target) {
            CHECK(initial.fallbacks > 0);
            std::printf("P24 backend %d unavailable, using fallback\n", static_cast<int>(target));
            continue;
        }
        CHECK(initial.uploadAllocations > 0);
        CHECK(initial.residentUploadBytes > 0);
        window.update({10, 10, 8, 8});
        window.show();
        auto next = window.presentationInfo();
        CHECK_EQ(next.uploadAllocations, initial.uploadAllocations);
        CHECK(next.uploadReuses > initial.uploadReuses);
        CHECK(next.uploadedBytes > initial.uploadedBytes);
        CHECK(next.uploadedBytes - initial.uploadedBytes < initial.residentUploadBytes);
        window.resetPresentationResources();
        CHECK_EQ(window.presentationInfo().residentUploadBytes, 0u);
        window.show();
        auto rebuilt = window.presentationInfo();
        CHECK(rebuilt.uploadAllocations > next.uploadAllocations);
        CHECK(rebuilt.uploadedBytes - next.uploadedBytes >= rebuilt.residentUploadBytes);
        std::printf("P24 backend %d full %llu dirty %llu bytes\n", static_cast<int>(target),
            static_cast<unsigned long long>(initial.residentUploadBytes),
            static_cast<unsigned long long>(next.uploadedBytes - initial.uploadedBytes));
    }
}

TEST_CASE("render.p24.animation_demand_clock_and_callback_lifetime") {
    auto* app = ui::Application::instance();
    REQUIRE(app != nullptr);
    CHECK(!app->animationTimerActive());
    ui::Animation first(0, 1, 200ms);
    auto other = std::make_unique<ui::Animation>(0.0f, 1.0f, 200ms);
    first.valueChanged.connect([&](float v) { if (v > 0) other.reset(); });
    first.start();
    other->start();
    CHECK(app->animationTimerActive());
    ui::tickAnimations(50ms);
    CHECK(!other);
    CHECK_EQ(ui::animationManager().count(), 1u);
    first.stop();
    CHECK(!app->animationTimerActive());
    first.start();
    ui::animationManager().clear();
    CHECK(!first.isRunning());
    CHECK(!app->animationTimerActive());
    first.start();
    CHECK_EQ(ui::animationManager().count(), 1u);
    std::this_thread::sleep_for(65ms);
    app->processEvents();
    CHECK(first.progress() >= 0.20f);
    first.stop();
    CHECK(!app->animationTimerActive());
    auto self = std::make_unique<ui::Animation>(0.0f, 1.0f, 10ms);
    self->valueChanged.connect([&](float v) { if (v >= 1) self.reset(); });
    self->start();
    ui::tickAnimations(10ms);
    CHECK(!self);
    CHECK(!app->animationTimerActive());
}
}  // namespace
