// Edge layout, drag resizing and ownership of docked content.
module aurora.ui;

import std;

namespace aurora {

namespace {

constexpr float kGap = 1.0f;

}  // namespace

DockContainer::DockContainer() : Widget("DockContainer") {}

DockContainer::~DockContainer() {
    outside_press_.disconnect();
    deactivate_.disconnect();
    entries_.clear();
}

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
    dismiss();
    for (const auto& entry : std::exchange(entries_, {})) {
        if (entry.tab) removeChild(*entry.tab);
        if (entry.mode != DockMode::Floating) removeChild(*entry.widget);
    }
    update();
}

Size DockContainer::sizeHint() const {
    return {640.0f, 420.0f};
}

void DockContainer::arrangeDocks() {
    Rect remaining = rect();
    const auto edge = [](Rect& space, DockSide side, float extent) {
        Rect area = space;
        if (side == DockSide::Left || side == DockSide::Right) {
            area.width = std::min(extent, space.width);
            if (side == DockSide::Left) space.x += area.width + kGap;
            else area.x = space.right() - area.width;
            space.width = std::max(0.f, space.width - area.width - kGap);
        } else {
            area.height = std::min(extent, space.height);
            if (side == DockSide::Top) space.y += area.height + kGap;
            else area.y = space.bottom() - area.height;
            space.height = std::max(0.f, space.height - area.height - kGap);
        }
        return area;
    };
    Size center{};
    for (const auto& pane : entries_) {
        if (pane.side == DockSide::Fill) {
            const auto size = pane.widget->minimumSize();
            center.width = std::max(center.width,size.width);
            center.height = std::max(center.height,size.height);
        }
    }
    for (auto& pane : entries_) {
        if (pane.side == DockSide::Fill) continue;
        if (pane.mode == DockMode::AutoHide) {
            pane.tab->setGeometry(edge(remaining, pane.side, 30));
        } else if (pane.mode == DockMode::Docked) {
            const bool horizontal = pane.side==DockSide::Left || pane.side==DockSide::Right;
            const auto minimum=pane.widget->minimumSize();
            float available = horizontal ? remaining.width-center.width : remaining.height-center.height;
            float extent = std::max(pane.extent,horizontal ? minimum.width : minimum.height);
            if ((horizontal ? center.width : center.height)>0)
                extent=std::min(extent,std::max(0.f,available-kGap));
            pane.widget->setGeometry(edge(remaining, pane.side, extent));
        }
    }
    for (auto& pane : entries_) {
        if (pane.side == DockSide::Fill) pane.widget->setGeometry(remaining);
        if (pane.mode == DockMode::AutoHide) {
            Rect overlay = remaining;
            pane.widget->setGeometry(edge(overlay, pane.side, pane.extent));
        }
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
        if (entry.widget == nullptr || entry.mode != DockMode::Docked) {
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

