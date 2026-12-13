module;

#include <windows.h>

module aurora.ui;

import std;
import :win_state;

namespace aurora {

void Window::dispatchMouseMove(Point position, Modifier modifiers) {
    detail::DispatchScope dispatch;
    mouseMove(position, modifiers);
}

void Window::dispatchMousePress(Point position, MouseButton button, Modifier modifiers) {
    detail::DispatchScope dispatch;
    mousePress(position, button, modifiers, 1);
}

void Window::dispatchMouseRelease(Point position, MouseButton button, Modifier modifiers) {
    detail::DispatchScope dispatch;
    mouseRelease(position, button, modifiers);
}

void Window::dispatchMouseDoubleClick(Point position, MouseButton button, Modifier modifiers) {
    detail::DispatchScope dispatch;
    mouseDoubleClick(position, button, modifiers);
}

void Window::dispatchWheel(Point position, float delta_y, Modifier modifiers) {
    detail::DispatchScope dispatch;
    wheel(position, 0.0f, delta_y, modifiers);
}

void Window::dispatchKeyPress(Key key, Modifier modifiers) {
    detail::DispatchScope dispatch;
    keyPress(key, modifiers, false);
}

void Window::dispatchKeyRelease(Key key, Modifier modifiers) {
    detail::DispatchScope dispatch;
    keyRelease(key, modifiers);
}

void Window::dispatchTextInput(std::string_view utf8_text) {
    detail::DispatchScope dispatch;
    textInput(utf8_text);
}

void Window::dispatchComposition(std::string_view utf8_text, int cursor) {
    detail::DispatchScope dispatch;
    compositionChanged(utf8_text, cursor);
}

Widget* Window::widgetAt(Point position) {
    ensureLayout();
    if (!impl_->content) {
        return nullptr;
    }
    return impl_->content->hitTest(position);
}

void Window::mouseMove(Point position, Modifier modifiers) {
    ensureLayout();
    if (!impl_->content) {
        return;
    }
    Widget* target = impl_->capture_widget;
    if (target == nullptr) {
        Widget* hit = impl_->content->hitTest(position);
        if (hit == impl_->hover_widget) {
            // No hover transition: the hit-test result cannot be invalidated by
            // mouse enter/leave handlers, so reuse it.
            target = hit;
        } else {
            updateHovered(position, hit);
            // Enter/leave handlers may mutate the tree; hit-test again before
            // dispatching the move event.
            target = impl_->content != nullptr ? impl_->content->hitTest(position) : nullptr;
        }
    }
    if (target == nullptr) {
        return;
    }
    MouseEvent event(MouseEvent::Type::MouseMove, position - target->boundsInWindow().position(), position,
                     MouseButton::None, modifiers);
    for (Widget* widget = target; widget != nullptr; widget = widget->parent_) {
        event.setPosition(position - widget->boundsInWindow().position());
        event.setTarget(target);
        widget->mouseMoveEvent(event);
        if (event.isAccepted()) {
            break;
        }
    }
}

void Window::mousePress(Point position, MouseButton button, Modifier modifiers, int click_count) {
    pointerPressed.emit(position);
    ensureLayout();
    if (!impl_->content) {
        return;
    }
    Widget* target = impl_->content->hitTest(position);
    if (target == nullptr) {
        target = impl_->content.get();
    }
    impl_->capture_widget = target;
    if (impl_->hwnd != nullptr && !impl_->background) {
        ::SetCapture(impl_->hwnd);
        ::SetFocus(impl_->hwnd);
    }
    MouseEvent event(MouseEvent::Type::MousePress, position - target->boundsInWindow().position(), position, button,
                     modifiers, click_count);
    for (Widget* widget = target; widget != nullptr; widget = widget->parent_) {
        event.setPosition(position - widget->boundsInWindow().position());
        event.setTarget(target);
        widget->mousePressEvent(event);
        if (event.isAccepted()) {
            break;
        }
    }
    // Re-hit-test after dispatch: handlers may have added/removed widgets.
    updateHovered(position);
}

void Window::mouseRelease(Point position, MouseButton button, Modifier modifiers) {
    ensureLayout();
    if (!impl_->content) {
        return;
    }
    Widget* target = impl_->capture_widget;
    if (target == nullptr) {
        target = impl_->content->hitTest(position);
    }
    impl_->capture_widget = nullptr;
    if (target != nullptr) {
        MouseEvent event(MouseEvent::Type::MouseRelease, position - target->boundsInWindow().position(), position,
                         button, modifiers);
        for (Widget* widget = target; widget != nullptr; widget = widget->parent_) {
            event.setPosition(position - widget->boundsInWindow().position());
            event.setTarget(target);
            widget->mouseReleaseEvent(event);
            if (event.isAccepted()) {
                break;
            }
        }
    }
    if (impl_->hwnd != nullptr && ::GetCapture() == impl_->hwnd) {
        ::ReleaseCapture();
    }
    updateHovered(position);
}

void Window::mouseDoubleClick(Point position, MouseButton button, Modifier modifiers) {
    ensureLayout();
    if (!impl_->content) {
        return;
    }
    Widget* target = impl_->content->hitTest(position);
    if (target == nullptr) {
        target = impl_->content.get();
    }
    impl_->capture_widget = target;
    MouseEvent event(MouseEvent::Type::MouseDoubleClick, position - target->boundsInWindow().position(), position,
                     button, modifiers, 2);
    for (Widget* widget = target; widget != nullptr; widget = widget->parent_) {
        event.setPosition(position - widget->boundsInWindow().position());
        event.setTarget(target);
        widget->mouseDoubleClickEvent(event);
        if (event.isAccepted()) {
            break;
        }
    }
}

void Window::wheel(Point position, float delta_x, float delta_y, Modifier modifiers) {
    ensureLayout();
    if (!impl_->content) {
        return;
    }
    Widget* target = impl_->content->hitTest(position);
    if (target == nullptr) {
        return;
    }
    WheelEvent event(position - target->boundsInWindow().position(), position, delta_x, delta_y, modifiers);
    for (Widget* widget = target; widget != nullptr; widget = widget->parent_) {
        event.setPosition(position - widget->boundsInWindow().position());
        event.setTarget(target);
        widget->wheelEvent(event);
        if (event.isAccepted()) {
            break;
        }
    }
}

void Window::keyPress(Key key, Modifier modifiers, bool auto_repeat) {
    ensureLayout();
    Widget* focus = impl_->focus_widget;
    bool handled = false;
    if (focus != nullptr) {
        KeyEvent event(Event::Type::KeyPress, key, modifiers, auto_repeat);
        for (Widget* widget = focus; widget != nullptr; widget = widget->parent_) {
            event.setTarget(focus);
            widget->keyPressEvent(event);
            if (event.isAccepted()) {
                handled = true;
                break;
            }
        }
    }
    if (handled) {
        return;
    }
    if (auto router = commands_; router && router->dispatch(key, modifiers)) return;
    keyPressed.emit(key, modifiers);
    if (key == Key::Tab) {
        requestFocusTraversal(hasModifier(modifiers, Modifier::Shift));
        return;
    }
    if (key == Key::Escape && impl_->modal) {
        reject();
    }
}

void Window::keyRelease(Key key, Modifier modifiers) {
    Widget* focus = impl_->focus_widget;
    if (focus == nullptr) {
        return;
    }
    KeyEvent event(Event::Type::KeyRelease, key, modifiers, false);
    for (Widget* widget = focus; widget != nullptr; widget = widget->parent_) {
        event.setTarget(focus);
        widget->keyReleaseEvent(event);
        if (event.isAccepted()) {
            break;
        }
    }
}

void Window::textInput(std::string_view utf8_text) {
    if (utf8_text.empty()) {
        return;
    }
    Widget* focus = impl_->focus_widget;
    if (focus == nullptr) {
        return;
    }
    TextInputEvent event{std::string(utf8_text)};
    for (Widget* widget = focus; widget != nullptr; widget = widget->parent_) {
        event.setTarget(focus);
        widget->textInputEvent(event);
        if (event.isAccepted()) {
            break;
        }
    }
}

void Window::compositionChanged(std::string_view utf8_text, int cursor) {
    Widget* focus = impl_->focus_widget;
    if (focus == nullptr) {
        return;
    }
    CompositionEvent event{std::string(utf8_text), cursor};
    for (Widget* widget = focus; widget != nullptr; widget = widget->parent_) {
        event.setTarget(focus);
        widget->compositionEvent(event);
        if (event.isAccepted()) {
            break;
        }
    }
    updateImeWindows();
}

}  // namespace aurora
