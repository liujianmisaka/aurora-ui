// Aurora UI: fixed-extent dock container.
module;

#include <windows.h>

module aurora.ui;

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
    dragging_entry_ = -1;
    for (const auto& entry : std::exchange(entries_, {})) {
        removeChild(*entry.widget);
    }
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

void DockContainer::mousePressEvent(MouseEvent& event) {
    if (event.button() != MouseButton::Left) {
        Widget::mousePressEvent(event);
        return;
    }
    constexpr float kGrab = 5.0f;
    for (int index = 0; index < static_cast<int>(entries_.size()); ++index) {
        Entry& entry = entries_[static_cast<std::size_t>(index)];
        if (entry.widget == nullptr) {
            continue;
        }
        const Rect geometry = entry.widget->geometry();
        bool hit = false;
        switch (entry.side) {
            case DockSide::Left:
                hit = std::abs(event.position().x - geometry.right()) <= kGrab;
                break;
            case DockSide::Right:
                hit = std::abs(event.position().x - geometry.x) <= kGrab;
                break;
            case DockSide::Top:
                hit = std::abs(event.position().y - geometry.bottom()) <= kGrab;
                break;
            case DockSide::Bottom:
                hit = std::abs(event.position().y - geometry.y) <= kGrab;
                break;
            case DockSide::Fill:
                break;
        }
        if (hit) {
            dragging_entry_ = index;
            drag_start_ = event.position();
            drag_start_extent_ = entry.extent;
            event.accept();
            return;
        }
    }
    Widget::mousePressEvent(event);
}

void DockContainer::mouseMoveEvent(MouseEvent& event) {
    if (dragging_entry_ >= 0 && dragging_entry_ < static_cast<int>(entries_.size())) {
        Entry& entry = entries_[static_cast<std::size_t>(dragging_entry_)];
        float extent = drag_start_extent_;
        switch (entry.side) {
            case DockSide::Left:
                extent += event.position().x - drag_start_.x;
                break;
            case DockSide::Right:
                extent -= event.position().x - drag_start_.x;
                break;
            case DockSide::Top:
                extent += event.position().y - drag_start_.y;
                break;
            case DockSide::Bottom:
                extent -= event.position().y - drag_start_.y;
                break;
            case DockSide::Fill:
                break;
        }
        entry.extent = std::clamp(extent, 40.0f, 1200.0f);
        arrangeDocks();
        update();
        event.accept();
        return;
    }
    Widget::mouseMoveEvent(event);
}

void DockContainer::mouseReleaseEvent(MouseEvent& event) {
    if (dragging_entry_ >= 0) {
        dragging_entry_ = -1;
        event.accept();
        return;
    }
    Widget::mouseReleaseEvent(event);
}

}  // namespace aurora

