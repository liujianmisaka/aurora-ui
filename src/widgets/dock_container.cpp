// Aurora UI: fixed-extent dock container.
module;

#include <windows.h>

module aurora;

import std;
import :internal;

namespace aurora {

namespace {

constexpr float kGap = 1.0f;

}  // namespace

DockContainer::DockContainer() : Widget("DockContainer") {}

DockContainer::~DockContainer() = default;

Widget& DockContainer::dock(std::unique_ptr<Widget> widget, DockSide side, float extent) {
    if (widget == nullptr) {
        return *this;
    }
    Widget& reference = *widget;
    addChild(std::move(widget));
    entries_.push_back(Entry{&reference, side, std::max(0.0f, extent)});
    arrangeDocks();
    update();
    return reference;
}

void DockContainer::clearDocks() {
    entries_.clear();
    update();
}

Size DockContainer::sizeHint() const {
    return {640.0f, 420.0f};
}

void DockContainer::arrangeDocks() {
    Rect remaining = rect();
    for (Entry& entry : entries_) {
        if (entry.widget == nullptr) {
            continue;
        }
        Rect area{};
        switch (entry.side) {
            case DockSide::Left:
                area = {remaining.x, remaining.y, std::min(entry.extent, remaining.width),
                        remaining.height};
                remaining.x += area.width + kGap;
                remaining.width = std::max(0.0f, remaining.width - area.width - kGap);
                break;
            case DockSide::Right:
                area = {remaining.right() - std::min(entry.extent, remaining.width),
                        remaining.y, std::min(entry.extent, remaining.width),
                        remaining.height};
                remaining.width = std::max(0.0f, remaining.width - area.width - kGap);
                break;
            case DockSide::Top:
                area = {remaining.x, remaining.y, remaining.width,
                        std::min(entry.extent, remaining.height)};
                remaining.y += area.height + kGap;
                remaining.height = std::max(0.0f, remaining.height - area.height - kGap);
                break;
            case DockSide::Bottom:
                area = {remaining.x,
                        remaining.bottom() - std::min(entry.extent, remaining.height),
                        remaining.width, std::min(entry.extent, remaining.height)};
                remaining.height = std::max(0.0f, remaining.height - area.height - kGap);
                break;
            case DockSide::Fill:
                area = remaining;
                break;
        }
        entry.widget->setGeometry(area);
    }
}

void DockContainer::paintEvent(PaintEvent& event) {
    event.painter().fillRect(rect(), theme().palette.surfaceAlt);
}

void DockContainer::resizeEvent(ResizeEvent& event) {
    arrangeDocks();
    Widget::resizeEvent(event);
}

}  // namespace aurora

