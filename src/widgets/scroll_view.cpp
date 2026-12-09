// Aurora module implementation unit: defines exported entities of module aurora.
module;

#include <windows.h>
#include <objidl.h>
#include <gdiplus.h>
#include <dwmapi.h>
#include <windowsx.h>
#include <shellapi.h>
#include <uxtheme.h>
#include <imm.h>
#include <objbase.h>

module aurora.ui;

import std;
import :internal;

namespace aurora {

namespace {

// The window's layout pass only invokes layoutEvent() for widgets that own a
// Layout. ScrollView arranges manually, so it carries this empty layout to keep
// taking part in the pass (e.g. when the content invalidates its size hint).
class OverlayLayout final : public Layout {
public:
    [[nodiscard]] Size measure(const Widget& /*parent*/, Constraints /*constraints*/) const override { return {}; }
    void arrange(Widget& /*parent*/, Rect /*bounds*/) override {}
};

constexpr float kWheelStep = 48.0f;

}  // namespace

ScrollView::ScrollView() : Widget("ScrollView") {
    setLayout(std::make_unique<OverlayLayout>());
    vertical_bar_ = &emplaceChild<ScrollBar>(Orientation::Vertical);
    horizontal_bar_ = &emplaceChild<ScrollBar>(Orientation::Horizontal);
    vertical_bar_->hide();
    horizontal_bar_->hide();
    vertical_bar_connection_ = vertical_bar_->valueChanged.connect(
        [this](float value) { onBarValueChanged(Orientation::Vertical, value); });
    horizontal_bar_connection_ = horizontal_bar_->valueChanged.connect(
        [this](float value) { onBarValueChanged(Orientation::Horizontal, value); });
}

ScrollView::~ScrollView() = default;

void ScrollView::setContent(std::unique_ptr<Widget> content) {
    if (!content) {
        throw std::invalid_argument("aurora::ScrollView::setContent: content must not be null");
    }
    if (content_ != nullptr) {
        // Hide while still attached: the window clears its hover/focus/capture
        // pointers, which would otherwise dangle once the widget is destroyed.
        content_->hide();
        std::unique_ptr<Widget> previous = takeChild(*content_);
        content_ = nullptr;
        previous.reset();
    }
    content_ = &addChild(std::move(content));
    // Child order decides paint order (first = bottom). The overlay bars were
    // created in the constructor, so the content has to move below them.
    content_->lower();
    content_connection_ = content_->destroyed.connect([this] { content_ = nullptr; });
    offset_ = {};
    // Arrange the new content immediately so that sizeHint()/scroll ranges and
    // a following setScrollOffset() see a valid content geometry.
    layoutEvent();
    invalidateLayout();
    update();
}

void ScrollView::setScrollOffset(Point offset) {
    applyOffset(offset);
}

Size ScrollView::sizeHint() const {
    if (content_ != nullptr) {
        return content_->sizeHint();
    }
    return {320.0f, 240.0f};
}

void ScrollView::layoutEvent() {
    if (content_ == nullptr) {
        if (vertical_bar_ != nullptr) {
            vertical_bar_->hide();
        }
        if (horizontal_bar_ != nullptr) {
            horizontal_bar_->hide();
        }
        return;
    }

    const Size viewport = size();
    const Size hint = content_->sizeHint();
    const float content_width = std::max(viewport.width, std::max(0.0f, hint.width));
    const float content_height = std::max(viewport.height, std::max(0.0f, hint.height));
    const float maximum_x = std::max(0.0f, content_width - viewport.width);
    const float maximum_y = std::max(0.0f, content_height - viewport.height);

    offset_.x = clampf(offset_.x, 0.0f, maximum_x);
    offset_.y = clampf(offset_.y, 0.0f, maximum_y);
    content_->setGeometry({-offset_.x, -offset_.y, content_width, content_height});
    updateScrollBars();
}

void ScrollView::updateScrollBars() {
    if (vertical_bar_ == nullptr || horizontal_bar_ == nullptr || content_ == nullptr) {
        return;
    }
    const Size viewport = size();
    const Size content_size = content_->size();
    const float maximum_x = std::max(0.0f, content_size.width - viewport.width);
    const float maximum_y = std::max(0.0f, content_size.height - viewport.height);
    const float bar_thickness = std::max(1.0f, theme().metrics.scrollbarWidth);
    const bool need_vertical = maximum_y > kEpsilon;
    const bool need_horizontal = maximum_x > kEpsilon;

    syncing_bars_ = true;
    vertical_bar_->setVisible(need_vertical);
    horizontal_bar_->setVisible(need_horizontal);
    if (need_vertical) {
        vertical_bar_->setRange(maximum_y);
        vertical_bar_->setPageSize(viewport.height);
        vertical_bar_->setValue(offset_.y);
        vertical_bar_->setGeometry({viewport.width - bar_thickness, 0.0f, bar_thickness,
                                    std::max(1.0f, viewport.height - (need_horizontal ? bar_thickness : 0.0f))});
    }
    if (need_horizontal) {
        horizontal_bar_->setRange(maximum_x);
        horizontal_bar_->setPageSize(viewport.width);
        horizontal_bar_->setValue(offset_.x);
        horizontal_bar_->setGeometry({0.0f, viewport.height - bar_thickness,
                                      std::max(1.0f, viewport.width - (need_vertical ? bar_thickness : 0.0f)),
                                      bar_thickness});
    }
    syncing_bars_ = false;
}

void ScrollView::applyOffset(Point offset) {
    if (content_ == nullptr) {
        return;
    }
    const Size viewport = size();
    const Size content_size = content_->size();
    const float maximum_x = std::max(0.0f, content_size.width - viewport.width);
    const float maximum_y = std::max(0.0f, content_size.height - viewport.height);
    const Point clamped{clampf(offset.x, 0.0f, maximum_x), clampf(offset.y, 0.0f, maximum_y)};
    if (nearlyEqual(clamped.x, offset_.x) && nearlyEqual(clamped.y, offset_.y)) {
        return;
    }
    offset_ = clamped;
    content_->setPosition({-offset_.x, -offset_.y});
    syncing_bars_ = true;
    if (vertical_bar_ != nullptr && vertical_bar_->isVisible()) {
        vertical_bar_->setValue(offset_.y);
    }
    if (horizontal_bar_ != nullptr && horizontal_bar_->isVisible()) {
        horizontal_bar_->setValue(offset_.x);
    }
    syncing_bars_ = false;
    update();
}

void ScrollView::onBarValueChanged(Orientation orientation, float value) {
    if (syncing_bars_) {
        return;
    }
    Point target = offset_;
    if (orientation == Orientation::Vertical) {
        target.y = value;
    } else {
        target.x = value;
    }
    applyOffset(target);
}

void ScrollView::paintEvent(PaintEvent& event) {
    const Rect area = rect();
    if (area.isEmpty()) {
        return;
    }
    event.painter().fillRect(area, resolvedStyle().background.value_or(theme().palette.surface));
}

void ScrollView::wheelEvent(WheelEvent& event) {
    if (content_ == nullptr) {
        return;
    }
    Point target = offset_;
    if (hasModifier(event.modifiers(), Modifier::Shift)) {
        const float delta = !nearlyEqual(event.deltaX(), 0.0f) ? event.deltaX() : event.deltaY();
        target.x -= delta * kWheelStep;
    } else {
        target.y -= event.deltaY() * kWheelStep;
        if (nearlyEqual(event.deltaY(), 0.0f)) {
            target.x -= event.deltaX() * kWheelStep;
        }
    }
    const Point before = offset_;
    applyOffset(target);
    if (!nearlyEqual(offset_.x, before.x) || !nearlyEqual(offset_.y, before.y)) {
        event.accept();
    }
}

}  // namespace aurora
