// Render-target tests: Image::create + Window::renderInto, including partial
// (dirty-region) rendering that backs animated repaints and the native dirty
// blit path. A full render and a dirty-region render of the same state must
// agree pixel-for-pixel inside the dirty rectangle and leave the rest intact.
#include "aurora_test.hpp"

#include <memory>

#include "aurora/app/window.hpp"
#include "aurora/core/error.hpp"
#include "aurora/paint/image.hpp"
#include "aurora/paint/painter.hpp"
#include "aurora/theme/theme.hpp"
#include "aurora/widgets/panel.hpp"
#include "aurora/widgets/widget.hpp"

namespace {

namespace ui = aurora;

constexpr float kWidth = 320.0f;
constexpr float kHeight = 240.0f;
constexpr ui::Color kRed{230, 20, 20, 255};
constexpr ui::Color kBlue{20, 60, 230, 255};

class SolidBlockWidget final : public ui::Widget {
public:
    SolidBlockWidget() : ui::Widget("SolidBlockWidget") { setFixedSize({120.0f, 60.0f}); }
    void setColor(ui::Color color) {
        color_ = color;
        update();
    }
    void paintEvent(ui::PaintEvent& event) override { event.painter().fillRect(rect(), color_); }

private:
    ui::Color color_{kRed};
};

ui::WindowOptions makeOptions() {
    return ui::WindowOptions{.title = "Aurora UI render-target test",
                             .size = {kWidth, kHeight},
                             .minimumSize = {160.0f, 120.0f},
                             .resizable = false,
                             .centered = false,
                             .darkTitleBar = false,
                             .toolWindow = true};
}

bool samePixel(const ui::Color& left, const ui::Color& right) {
    return left.r == right.r && left.g == right.g && left.b == right.b && left.a == right.a;
}

}  // namespace

TEST_CASE("render.image_create_validates_dimensions") {
    const ui::Image valid = ui::Image::create(64, 32);
    CHECK(valid.size() == ui::Size(64.0f, 32.0f));
    CHECK(valid.pixelAt(0, 0).a == 0);
    CHECK(ui::Image::create(0, 10).isNull());
    CHECK(ui::Image::create(10, -1).isNull());
}

TEST_CASE("render.render_into_reuses_target") {
    ui::Window window(makeOptions());
    auto root = std::make_unique<ui::Panel>();
    root->setBackgroundRole(ui::ColorRole::Window);
    auto& block = root->emplaceChild<SolidBlockWidget>();
    block.setGeometry({30.0f, 40.0f, 120.0f, 60.0f});
    window.setContent(std::move(root));

    const ui::Image reference = window.renderToImage(1.0f);
    REQUIRE(!reference.isNull());
    ui::Image target = ui::Image::create(static_cast<int>(kWidth), static_cast<int>(kHeight));
    REQUIRE(!target.isNull());
    const auto status = window.renderInto(target, 1.0f);
    REQUIRE(status.has_value());

    CHECK_EQ(target.size(), reference.size());
    CHECK(samePixel(target.pixelAt(35, 45), reference.pixelAt(35, 45)));
    CHECK(samePixel(target.pixelAt(5, 5), reference.pixelAt(5, 5)));

    // Wrong target size must be rejected instead of silently clipping.
    ui::Image wrong = ui::Image::create(100, 100);
    const auto rejected = window.renderInto(wrong, 1.0f);
    REQUIRE(!rejected.has_value());
    CHECK(rejected.error().code == ui::ErrorCode::InvalidArgument);
}

TEST_CASE("render.dirty_region_matches_full_render") {
    ui::Window window(makeOptions());
    auto root = std::make_unique<ui::Panel>();
    root->setBackgroundRole(ui::ColorRole::Window);
    auto& block = root->emplaceChild<SolidBlockWidget>();
    block.setGeometry({30.0f, 40.0f, 120.0f, 60.0f});
    window.setContent(std::move(root));

    const ui::Image red_full = window.renderToImage(1.0f);
    REQUIRE(!red_full.isNull());
    ui::Image target = ui::Image::create(static_cast<int>(kWidth), static_cast<int>(kHeight));
    REQUIRE(!target.isNull());
    REQUIRE(window.renderInto(target, 1.0f).has_value());  // old (red) state

    block.setColor(kBlue);
    const ui::Image blue_full = window.renderToImage(1.0f);
    REQUIRE(!blue_full.isNull());
    // Partial repaint: only the top half of the block is dirty. The other half
    // must keep the old (red) pixels; the dirty half must match a full render.
    const ui::Rect dirty{30.0f, 40.0f, 120.0f, 30.0f};
    CHECK_EQ(dirty.x, 30.0f);
    CHECK_EQ(dirty.y, 40.0f);
    CHECK_EQ(dirty.width, 120.0f);
    CHECK_EQ(dirty.height, 30.0f);

    REQUIRE(window.renderInto(target, dirty, 1.0f).has_value());

    const int left = static_cast<int>(dirty.x);
    const int top = static_cast<int>(dirty.y);
    const int right = static_cast<int>(dirty.x + dirty.width);
    const int bottom = static_cast<int>(dirty.y + dirty.height);
    int compared_inside = 0;
    int compared_outside = 0;
    int mismatches_inside = 0;
    int mismatches_outside = 0;
    for (int y = 0; y < static_cast<int>(kHeight); ++y) {
        for (int x = 0; x < static_cast<int>(kWidth); ++x) {
            const ui::Color actual = target.pixelAt(x, y);
            const bool inside = x >= left && x < right && y >= top && y < bottom;
            if (inside) {
                ++compared_inside;
                if (!samePixel(actual, blue_full.pixelAt(x, y))) {
                    ++mismatches_inside;
                }
            } else {
                ++compared_outside;
                if (!samePixel(actual, red_full.pixelAt(x, y))) {
                    ++mismatches_outside;
                }
            }
        }
    }
    CHECK(compared_inside > 0);
    CHECK(compared_outside > 0);
    CHECK_EQ(mismatches_inside, 0);
    CHECK_EQ(mismatches_outside, 0);
}


