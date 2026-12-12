module aurora.ui;

import std;

namespace aurora {
namespace {
class FloatingPane final : public Window {
public:
    FloatingPane(DockContainer& host, const std::string& id, Rect bounds)
        : Window(WindowOptions{.title = id, .size = bounds.size(), .minimumSize = {96, 72},
                               .centered = false, .toolWindow = true}), host_(host), id_(id) {
        content().setLayout<BoxLayout>(Orientation::Vertical, 0.f);
    }
    void closeEvent(CloseEvent& event) override {
        event.ignore();
        host_.setDockMode(id_, DockMode::Docked);
    }
private:
    DockContainer& host_;
    std::string id_;
};
}  // namespace

DockContainer::Entry* DockContainer::findDock(std::string_view id) {
    if (id.empty()) return nullptr;
    for (auto& pane : entries_) if (pane.id == id) return &pane;
    return nullptr;
}

Window* DockContainer::floatingWindow(std::string_view id) const {
    for (const auto& pane : entries_)
        if (pane.id == id && pane.mode == DockMode::Floating) return pane.floating.get();
    return nullptr;
}

Widget* DockContainer::dockWidget(std::string_view id) const {
    if (id.empty()) return nullptr;
    for (const auto& pane : entries_) if (pane.id == id) return pane.widget;
    return nullptr;
}

bool DockContainer::dockNamed(std::string id, std::unique_ptr<Widget> widget, DockSide side, float extent) {
    if (id.empty() || id.size() > 255 || id.find_first_of("\r\n") != std::string::npos ||
        findDock(id) || !widget || side >= DockSide::Fill || !std::isfinite(extent)) return false;
    dock(std::move(widget), side, std::clamp(extent, 40.f, 1200.f));
    entries_.back().id = std::move(id);
    return true;
}

void DockContainer::dismiss() {
    outside_press_.disconnect();
    deactivate_.disconnect();
    for (auto& pane : entries_) if (pane.mode == DockMode::AutoHide) pane.widget->hide();
}

bool DockContainer::reveal(std::string_view id) {
    auto* pane = findDock(id);
    if (!pane || pane->mode != DockMode::AutoHide) return false;
    dismiss();
    pane->widget->raise();
    pane->widget->show();
    if (auto* host = window()) {
        outside_press_ = host->pointerPressed.connect([this, key = pane->id](Point point) {
            auto* active = findDock(key);
            if (!active || !active->tab) return;
            if (!active->widget->boundsInWindow().contains(point) &&
                !active->tab->boundsInWindow().contains(point)) dismiss();
        });
        deactivate_ = host->deactivated.connect([this] { dismiss(); });
    }
    return true;
}

bool DockContainer::placeDock(std::string_view id, DockSide side, float extent) {
    auto* pane = findDock(id);
    if (!pane || side >= DockSide::Fill || !std::isfinite(extent)) return false;
    pane->side = side;
    pane->extent = std::clamp(extent, 40.f, 1200.f);
    return setDockMode(id, DockMode::Docked);
}

bool DockContainer::setDockMode(std::string_view id, DockMode mode) {
    auto* pane = findDock(id);
    if (!pane || mode > DockMode::Hidden) return false;
    dragging_entry_ = -1;
    dismiss();
    auto& widget = *pane->widget;
    if (pane->mode == DockMode::Floating && mode != DockMode::Floating) {
        auto& frame = *pane->floating;
        pane->bounds = {frame.position(), frame.size()};
        frame.hide();
        auto owned = frame.content().takeChild(widget);
        if (!owned) return false;
        addChild(std::move(owned));
    }
    if (mode == DockMode::Floating) {
        if (!pane->floating || !pane->floating->nativeHandle())
            pane->floating = std::make_shared<FloatingPane>(*this, pane->id, pane->bounds);
        auto& frame = *pane->floating;
        if (pane->mode != DockMode::Floating) {
            auto owned = takeChild(widget);
            if (!owned) return false;
            frame.content().addChild(std::move(owned));
        }
        frame.setToolOwner(window());
        frame.setCommandRouter(window() ? window()->commandRouter() : nullptr);
        frame.setPosition(pane->bounds.position());
        frame.setSize(pane->bounds.size());
        frame.ensureOnScreen();
        widget.setLayoutStretch(1);
        widget.show();
        frame.show();
    } else {
        widget.setVisible(mode == DockMode::Docked);
    }
    if (mode == DockMode::AutoHide && !pane->tab) {
        auto& button = emplaceChild<Button>();
        button.setName(pane->id);
        button.clicked.connect([this, key = pane->id] {
            auto* current = findDock(key);
            if (!current) return;
            if (current->widget->isVisible()) dismiss();
            else reveal(key);
        });
        pane->tab = &button;
    }
    if (pane->tab) {
        const auto side = pane->side;
        static_cast<Button*>(pane->tab)->setText(side == DockSide::Left ? ">" :
            side == DockSide::Right ? "<" : side == DockSide::Top ? "v" : "^");
        pane->tab->setVisible(mode == DockMode::AutoHide);
    }
    pane->mode = mode;
    arrangeDocks();
    update();
    return true;
}
}  // namespace aurora
