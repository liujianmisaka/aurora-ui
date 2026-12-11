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

Widget::Widget() : type_name_("Widget") {}

Widget::Widget(std::string_view type_name) : type_name_(type_name) {}

Widget::~Widget() {
    if (window_ != nullptr) {
        window_->widgetBeingDestroyed(*this);
    }
    destroyed.emit();
    for (auto& child : children_) {
        child->detachFromWindow();
    }
    children_.clear();
    child_ptrs_.clear();
}

std::string_view Widget::name() const noexcept {
    return name_.empty() ? std::string_view(type_name_) : std::string_view(name_);
}

void Widget::setName(std::string name) {
    name_ = std::move(name);
    if (window_ != nullptr) {
        detail::notifyUiaNameChanged(window_, this);
    }
}

std::string Widget::debugString() const {
    return std::format("{}[{}] pos=({:.0f},{:.0f}) size=({:.0f},{:.0f})", type_name_, name_,
                       static_cast<double>(position().x), static_cast<double>(position().y),
                       static_cast<double>(size().width), static_cast<double>(size().height));
}

std::span<Widget* const> Widget::children() const noexcept {
    return child_ptrs_;
}

void Widget::rebuildChildPointers() {
    child_ptrs_.clear();
    child_ptrs_.reserve(children_.size());
    for (const auto& child : children_) {
        child_ptrs_.push_back(child.get());
    }
}

Widget& Widget::addChild(std::unique_ptr<Widget> child) {
    if (!child) {
        throw std::invalid_argument("Widget::addChild: null child");
    }
    if (child->parent_ != nullptr) {
        throw std::logic_error("Widget::addChild: child already has a parent");
    }
    if (child.get() == this) {
        throw std::logic_error("Widget::addChild: cannot add a widget to itself");
    }
    child->parent_ = this;
    child->window_ = window_;
    child->forEachPreorder([this](Widget& descendant) { descendant.window_ = window_; });
    children_.push_back(std::move(child));
    rebuildChildPointers();
    invalidateLayout();
    update();
    return *children_.back();
}

std::unique_ptr<Widget> Widget::takeChild(Widget& child) {
    const auto iterator = std::find_if(children_.begin(), children_.end(),
                                       [&child](const std::unique_ptr<Widget>& candidate) {
                                           return candidate.get() == &child;
                                       });
    if (iterator == children_.end()) {
        return nullptr;
    }
    // The child is about to leave the window tree; clear Window references to
    // it before window_ is detached, otherwise hover/focus/capture dangle.
    if (window_ != nullptr) {
        window_->widgetBeingDestroyed(child);
    }
    child.detachFromWindow();
    child.parent_ = nullptr;
    std::unique_ptr<Widget> owned = std::move(*iterator);
    children_.erase(iterator);
    rebuildChildPointers();
    invalidateLayout();
    update();
    return owned;
}

bool Widget::removeChild(Widget& child) {
    std::unique_ptr<Widget> owned = takeChild(child);
    return owned != nullptr;
}

void Widget::clearChildren() {
    while (!children_.empty()) {
        std::unique_ptr<Widget> owned = takeChild(*children_.back());
        owned.reset();
    }
}

void Widget::raise() {
    if (parent_ == nullptr) {
        return;
    }
    auto& siblings = parent_->children_;
    const auto iterator = std::find_if(siblings.begin(), siblings.end(), [this](const auto& candidate) {
        return candidate.get() == this;
    });
    if (iterator == siblings.end() || std::next(iterator) == siblings.end()) {
        return;
    }
    std::unique_ptr<Widget> owned = std::move(*iterator);
    siblings.erase(iterator);
    siblings.push_back(std::move(owned));
    parent_->rebuildChildPointers();
    parent_->update();
}

void Widget::lower() {
    if (parent_ == nullptr) {
        return;
    }
    auto& siblings = parent_->children_;
    if (!siblings.empty() && siblings.front().get() == this) {
        return;
    }
    auto iterator = std::find_if(siblings.begin(), siblings.end(), [this](const auto& candidate) {
        return candidate.get() == this;
    });
    if (iterator == siblings.end()) {
        return;
    }
    std::unique_ptr<Widget> owned = std::move(*iterator);
    siblings.erase(iterator);
    siblings.insert(siblings.begin(), std::move(owned));
    parent_->rebuildChildPointers();
    parent_->update();
}

int Widget::indexOfChild(const Widget& child) const {
    for (std::size_t index = 0; index < children_.size(); ++index) {
        if (children_[index].get() == &child) {
            return static_cast<int>(index);
        }
    }
    return -1;
}

bool Widget::isAncestorOf(const Widget& other) const noexcept {
    for (const Widget* current = other.parent_; current != nullptr; current = current->parent_) {
        if (current == this) {
            return true;
        }
    }
    return false;
}

Widget* Widget::findByName(std::string_view target_name) {
    Widget* found = nullptr;
    forEachPreorder([&](Widget& widget) {
        if (found == nullptr && widget.name() == target_name) {
            found = &widget;
        }
    });
    return found;
}

void Widget::setPosition(Point position) {
    setGeometry({position, size()});
}

void Widget::setSize(Size size) {
    setGeometry({position(), size});
}

void Widget::setGeometry(Rect geometry) {
    if (geometry_ == geometry) {
        return;
    }
    const Size old_size = size();
    geometry_ = geometry;
    if (!nearlyEqual(old_size.width, geometry.width) || !nearlyEqual(old_size.height, geometry.height)) {
        ResizeEvent event(old_size, size());
        resizeEvent(event);
        layout_dirty_ = false;  // resizeEvent() runs layoutEvent() for containers
    }
    update();
    if (parent_ != nullptr) {
        parent_->update();
    }
}

std::unique_ptr<Animation> Widget::animateGeometry(Rect target,
                                                  std::chrono::milliseconds duration,
                                                  Easing easing) {
    const Rect start = geometry();
    auto animation = std::make_unique<Animation>(0.0f, 1.0f, duration, easing);
    animation_connections_.emplace_back(animation->valueChanged.connect(
        [this, start, target](float t) {
            const float clamped = std::clamp(t, 0.0f, 1.0f);
            setGeometry(Rect{std::lerp(start.x, target.x, clamped),
                             std::lerp(start.y, target.y, clamped),
                             std::lerp(start.width, target.width, clamped),
                             std::lerp(start.height, target.height, clamped)});
        }));
    animation->start();
    return animation;
}

Point Widget::mapToWindow(Point point) const noexcept {
    Point result = point;
    for (const Widget* current = this; current != nullptr; current = current->parent_) {
        result += current->position();
    }
    return result;
}

Rect Widget::mapToWindow(Rect rect) const noexcept {
    return rect.movedTo(mapToWindow(rect.position()));
}

Point Widget::mapFromWindow(Point point) const noexcept {
    Point result = point;
    for (const Widget* current = this; current != nullptr; current = current->parent_) {
        result -= current->position();
    }
    return result;
}

Rect Widget::boundsInWindow() const noexcept {
    return {mapToWindow(Point{0.0f, 0.0f}), size()};
}

Widget* Widget::hitTest(Point point_in_parent_space) {
    if (!isVisible() || !isEnabled()) {
        return nullptr;
    }
    const Point local = point_in_parent_space - position();
    if (!rect().contains(local)) {
        return nullptr;
    }
    for (auto iterator = children_.rbegin(); iterator != children_.rend(); ++iterator) {
        if (Widget* hit = (*iterator)->hitTest(local)) {
            return hit;
        }
    }
    return this;
}

void Widget::update() {
    if (window_ != nullptr) {
        window_->invalidateWidget(boundsInWindow());
    }
}

void Widget::update(Rect dirty) {
    if (window_ != nullptr) {
        const Rect absolute = dirty.translated(boundsInWindow().position());
        window_->invalidateWidget(absolute.intersected(boundsInWindow()));
    }
}

void Widget::deleteLater() {
    if (delete_later_) {
        return;
    }
    delete_later_ = true;
    Application* application = Application::instance();
    if (application == nullptr) {
        return;
    }
    // The token is owned by this widget. If the widget (or its window) is
    // destroyed before the posted task runs, the weak reference expires and the
    // raw `this` capture is never dereferenced.
    std::weak_ptr<int> token = alive_token_;
    application->post([this, token] {
        if (token.expired() || parent_ == nullptr) {
            return;
        }
        parent_->removeChild(*this);
    });
}

Rect Widget::caretRect() const {
    return boundsInWindow();
}

void Widget::paintEvent(PaintEvent& /*event*/) {}

void Widget::paintD2D(D2DRenderer& /*renderer*/, Rect /*pixel_bounds*/) {}

void Widget::paintOverlayEvent(PaintEvent& /*event*/) {}

bool Widget::isVisible() const {
    if (!visible_) {
        return false;
    }
    return parent_ == nullptr || parent_->isVisible();
}

void Widget::setVisible(bool visible) {
    if (visible_ == visible) {
        return;
    }
    visible_ = visible;
    if (!visible_) {
        hovered_ = false;
        pressed_ = false;
        if (has_focus_) {
            clearFocus();
        }
        if (window_ != nullptr) {
            window_->widgetHidden(*this);
        }
    }
    invalidateLayout();
    update();
    if (parent_ != nullptr) {
        parent_->update();
    }
}

void Widget::show() {
    setVisible(true);
}

void Widget::hide() {
    setVisible(false);
}

bool Widget::isEnabled() const {
    if (!enabled_) {
        return false;
    }
    return parent_ == nullptr || parent_->isEnabled();
}

void Widget::setEnabled(bool enabled) {
    if (enabled_ == enabled) {
        return;
    }
    enabled_ = enabled;
    if (!enabled_) {
        hovered_ = false;
        pressed_ = false;
        if (window_ != nullptr) {
            window_->widgetDisabled(*this);
        }
    }
    update();
}

void Widget::setFocusPolicy(FocusPolicy policy) {
    focus_policy_ = policy;
    if (focus_policy_ == FocusPolicy::None && has_focus_) {
        clearFocus();
    }
}

void Widget::setFocus() {
    if (!isVisible() || !isEnabled()) {
        return;
    }
    if (window_ != nullptr) {
        window_->focusWidget(this);
    } else {
        has_focus_ = true;
    }
}

void Widget::clearFocus() {
    if (!has_focus_) {
        return;
    }
    if (window_ != nullptr) {
        window_->clearFocusWidget();
    }
    has_focus_ = false;
}

bool Widget::isFocusWithin() const {
    bool found = false;
    forEachPreorder([&found](const Widget& widget) {
        if (widget.hasFocus()) {
            found = true;
        }
    });
    return found;
}

Size Widget::sizeHint() const {
    return {};
}

float Widget::heightForWidth(float /*width*/) const {
    return sizeHint().height;
}

Size Widget::measure(Constraints constraints) const {
    if (size_hint_dirty_) {
        cached_size_hint_ = sizeHint();
        size_hint_dirty_ = false;
    }
    Size hint = cached_size_hint_;
    hint.width = clampf(hint.width, minimum_size_.width, maximum_size_.width);
    hint.height = clampf(hint.height, minimum_size_.height, maximum_size_.height);
    return constraints.constrain(hint);
}

void Widget::setMinimumSize(Size size) {
    minimum_size_ = size;
    if (maximum_size_.width < size.width) {
        maximum_size_.width = size.width;
    }
    if (maximum_size_.height < size.height) {
        maximum_size_.height = size.height;
    }
    invalidateLayout();
}

void Widget::setMaximumSize(Size size) {
    maximum_size_ = size;
    if (minimum_size_.width > size.width) {
        minimum_size_.width = size.width;
    }
    if (minimum_size_.height > size.height) {
        minimum_size_.height = size.height;
    }
    invalidateLayout();
}

void Widget::setFixedSize(Size size) {
    setMinimumSize(size);
    setMaximumSize(size);
}

void Widget::setLayoutStretch(int stretch) {
    layout_stretch_ = stretch;
    invalidateLayout();
}

void Widget::setLayoutAlignment(Align alignment) {
    layout_alignment_ = alignment;
    invalidateLayout();
}

void Widget::setLayout(std::unique_ptr<Layout> layout) {
    layout_ = std::move(layout);
    invalidateLayout();
    update();
}

void Widget::invalidateSizeHintChain() {
    for (Widget* current = this; current != nullptr; current = current->parent_) {
        current->size_hint_dirty_ = true;
        current->layout_dirty_ = true;
    }
}

void Widget::invalidateLayout() {
    invalidateSizeHintChain();
    if (window_ != nullptr) {
        window_->requestLayout();
    }
}

void Widget::invalidateLayoutTree() {
    forEachPreorder([](Widget& widget) {
        widget.size_hint_dirty_ = true;
        widget.layout_dirty_ = true;
    });
    if (window_ != nullptr) {
        window_->requestLayout();
    }
    update();
}

const Theme& Widget::theme() const {
    if (window_ != nullptr) {
        return window_->theme();
    }
    return defaultTheme();
}

float Widget::scale() const noexcept {
    return window_ != nullptr ? window_->scale() : 1.0f;
}

const Font& Widget::font() const {
    if (font_.has_value()) {
        return *font_;
    }
    return theme().fonts.body;
}

void Widget::setFont(const Font& font) {
    font_ = font;
    invalidateLayout();
    update();
}

void Widget::setStyle(StyleProperties style) {
    style_ = std::move(style);
    invalidateLayout();
    update();
}

void Widget::clearStyle() {
    style_.reset();
    invalidateLayout();
    update();
}

void Widget::setTextKey(std::string key) {
    text_key_ = std::move(key);
    retranslate();
}

void Widget::retranslate() {}

StyleProperties Widget::resolvedStyle() const {
    if (style_) {
        return *style_;
    }
    StyleState state = StyleState::Normal;
    if (!isEnabled()) {
        state = StyleState::Disabled;
    } else if (isPressed()) {
        state = StyleState::Pressed;
    } else if (hasFocus()) {
        state = StyleState::Focused;
    } else if (isHovered()) {
        state = StyleState::Hover;
    }
    return globalStyleSheet().resolve(className(), state);
}

void Widget::attachToWindow(Window* window) {
    window_ = window;
    forEachPreorder([window](Widget& widget) { widget.window_ = window; });
}

void Widget::detachFromWindow() {
    window_ = nullptr;
    for (const auto& child : children_) {
        child->detachFromWindow();
    }
}

void Widget::mousePressEvent(MouseEvent& /*event*/) {
    if (hasFocusPolicy(focus_policy_, FocusPolicy::Click)) {
        setFocus();
    }
}

void Widget::mouseReleaseEvent(MouseEvent& /*event*/) {}

void Widget::mouseMoveEvent(MouseEvent& /*event*/) {}

void Widget::mouseDoubleClickEvent(MouseEvent& /*event*/) {}

void Widget::mouseEnterEvent(MouseEvent& /*event*/) {}

void Widget::mouseLeaveEvent(MouseEvent& /*event*/) {}

void Widget::wheelEvent(WheelEvent& /*event*/) {}

void Widget::keyPressEvent(KeyEvent& /*event*/) {}

void Widget::keyReleaseEvent(KeyEvent& /*event*/) {}

void Widget::textInputEvent(TextInputEvent& /*event*/) {}

void Widget::compositionEvent(CompositionEvent& /*event*/) {}

void Widget::focusInEvent(FocusEvent& /*event*/) {}

void Widget::focusOutEvent(FocusEvent& /*event*/) {}

void Widget::resizeEvent(ResizeEvent& /*event*/) {
    layoutEvent();
}

void Widget::layoutEvent() {
    if (layout_ != nullptr) {
        layout_->arrange(*this, rect());
    }
}

void Widget::setPressed(bool pressed) {
    if (pressed_ == pressed) {
        return;
    }
    pressed_ = pressed;
    update();
}

void Widget::scheduleRepaint() {
    update();
}

void Widget::cancelInteraction() {}

void Widget::contextMenuEvent(ContextMenuEvent& /*event*/) {}

}  // namespace aurora

