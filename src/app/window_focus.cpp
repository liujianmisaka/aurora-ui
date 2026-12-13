module;

#include <windows.h>
#include <imm.h>

module aurora.ui;

import std;
import :win_state;
import :accessibility_events;

namespace aurora {

void Window::updateImeWindows() {
    Widget* focused = impl_->focus_widget;
    if (focused == nullptr || impl_->hwnd == nullptr || !focused->wantsImeInput()) {
        return;
    }
    HIMC context = ::ImmGetContext(impl_->hwnd);
    if (context == nullptr) {
        return;
    }
    const Rect caret = focused->caretRect();
    const float current_scale = scale();
    POINT client_point{static_cast<LONG>(std::lround(caret.x * current_scale)),
                       static_cast<LONG>(std::lround((caret.y + caret.height) * current_scale))};
    COMPOSITIONFORM composition{};
    composition.dwStyle = CFS_POINT;
    composition.ptCurrentPos = client_point;
    ::ImmSetCompositionWindow(context, &composition);

    // Both IMM positions are relative to the client origin.
    CANDIDATEFORM candidate{};
    candidate.dwIndex = 0;
    candidate.dwStyle = CFS_CANDIDATEPOS;
    candidate.ptCurrentPos = client_point;
    ::ImmSetCandidateWindow(context, &candidate);
    ::ImmReleaseContext(impl_->hwnd, context);
}

Widget* Window::focusWidget() const noexcept {
    return impl_->focus_widget;
}

void Window::updateHovered(Point position) {
    if (!impl_->content) {
        return;
    }
    updateHovered(position, impl_->content->hitTest(position));
}

void Window::updateHovered(Point position, Widget* hovered) {
    if (!impl_->content) {
        return;
    }
    if (hovered == impl_->hover_widget) {
        return;
    }
    if (impl_->hover_widget != nullptr) {
        Widget* previous = impl_->hover_widget;
        impl_->hover_widget = nullptr;
        previous->hovered_ = false;
        previous->update();
        MouseEvent event(MouseEvent::Type::MouseLeave, position - previous->boundsInWindow().position(), position,
                         MouseButton::None, Modifier::None);
        previous->mouseLeaveEvent(event);
    }
    if (hovered != nullptr) {
        impl_->hover_widget = hovered;
        hovered->hovered_ = true;
        hovered->update();
        MouseEvent event(MouseEvent::Type::MouseEnter, position - hovered->boundsInWindow().position(), position,
                         MouseButton::None, Modifier::None);
        hovered->mouseEnterEvent(event);
    }
}

void Window::clearHovered() {
    if (!impl_->content) {
        return;
    }
    updateHovered(Point{-100000.0f, -100000.0f});
}

void Window::focusWidget(Widget* widget) {
    if (widget == impl_->focus_widget) {
        return;
    }
    if (widget != nullptr && (!widget->isVisible() || !widget->isEnabled() || widget->window_ != this)) {
        return;
    }
    if (impl_->focus_widget != nullptr) {
        Widget* previous = impl_->focus_widget;
        impl_->focus_widget = nullptr;
        previous->has_focus_ = false;
        previous->update();
        FocusEvent event(Event::Type::FocusOut);
        previous->focusOutEvent(event);
    }
    if (widget != nullptr) {
        impl_->focus_widget = widget;
        widget->has_focus_ = true;
        widget->update();
        FocusEvent event(Event::Type::FocusIn);
        widget->focusInEvent(event);
        if (impl_->uia_provider != nullptr && !impl_->background) {
            detail::notifyUiaFocusChanged(impl_->uia_provider, widget);
        }
    }
}

void Window::clearFocusWidget() {
    focusWidget(nullptr);
}

void Window::widgetHidden(Widget& widget) {
    if (impl_->hover_widget != nullptr &&
        (&widget == impl_->hover_widget || widget.isAncestorOf(*impl_->hover_widget))) {
        clearHovered();
    }
    if (impl_->focus_widget != nullptr &&
        (&widget == impl_->focus_widget || widget.isAncestorOf(*impl_->focus_widget))) {
        clearFocusWidget();
    }
    if (impl_->capture_widget != nullptr &&
        (&widget == impl_->capture_widget || widget.isAncestorOf(*impl_->capture_widget))) {
        impl_->capture_widget->cancelInteraction();
        impl_->capture_widget->setPressed(false);
        impl_->capture_widget = nullptr;
        if (impl_->hwnd != nullptr && ::GetCapture() == impl_->hwnd) {
            ::ReleaseCapture();
        }
    }
}

void Window::widgetDisabled(Widget& widget) {
    widgetHidden(widget);
}

void Window::widgetBeingDestroyed(Widget& widget) {
    if (impl_->uia_provider != nullptr) {
        widget.forEachPreorder([this](Widget& item) {
            item.uia_attachment_.reset();
            detail::invalidateWidgetUiaProvider(this, &item);
        });
    }
    const auto refers_to_widget = [&widget](const Widget* candidate) {
        return candidate != nullptr && (candidate == &widget || widget.isAncestorOf(*candidate));
    };
    if (refers_to_widget(impl_->hover_widget)) {
        impl_->hover_widget = nullptr;
    }
    if (refers_to_widget(impl_->capture_widget)) {
        impl_->capture_widget = nullptr;
        if (impl_->hwnd != nullptr && ::GetCapture() == impl_->hwnd) {
            ::ReleaseCapture();
        }
    }
    if (refers_to_widget(impl_->focus_widget)) {
        impl_->focus_widget = nullptr;
    }
}

void Window::requestFocusTraversal(bool backwards) {
    if (!impl_->content) {
        return;
    }
    std::vector<Widget*> chain;
    impl_->content->forEachPreorder([&chain](Widget& widget) {
        if (hasFocusPolicy(widget.focusPolicy(), FocusPolicy::Tab) && widget.isVisible() && widget.isEnabled()) {
            chain.push_back(&widget);
        }
    });
    std::ranges::stable_sort(chain, {}, &Widget::tabIndex);
    if (chain.empty()) {
        return;
    }
    int index = -1;
    if (const auto iterator = std::ranges::find(chain, impl_->focus_widget); iterator != chain.end()) {
        index = static_cast<int>(std::distance(chain.begin(), iterator));
    }
    int next = 0;
    if (backwards) {
        next = index <= 0 ? static_cast<int>(chain.size()) - 1 : index - 1;
    } else {
        next = (index + 1) % static_cast<int>(chain.size());
    }
    chain[static_cast<std::size_t>(next)]->setFocus();
}

}  // namespace aurora
