module;

#include <windows.h>
#include <objidl.h>
#include <gdiplus.h>
#include <windowsx.h>
#include <shellapi.h>
#include <imm.h>
#include <uiautomationcore.h>
#include <uiautomationcoreapi.h>

module aurora.ui;

import std;
import :win_window;
import :win_state;
import :accessibility_events;

namespace aurora {

namespace {
[[nodiscard]] Modifier currentModifiers() {
    Modifier modifiers = Modifier::None;
    if ((::GetKeyState(VK_SHIFT) & 0x8000) != 0) {
        modifiers |= Modifier::Shift;
    }
    if ((::GetKeyState(VK_CONTROL) & 0x8000) != 0) {
        modifiers |= Modifier::Control;
    }
    if ((::GetKeyState(VK_MENU) & 0x8000) != 0) {
        modifiers |= Modifier::Alt;
    }
    if ((::GetKeyState(VK_LWIN) & 0x8000) != 0 || (::GetKeyState(VK_RWIN) & 0x8000) != 0) {
        modifiers |= Modifier::Super;
    }
    if ((::GetKeyState(VK_CAPITAL) & 0x0001) != 0) {
        modifiers |= Modifier::CapsLock;
    }
    if ((::GetKeyState(VK_NUMLOCK) & 0x0001) != 0) {
        modifiers |= Modifier::NumLock;
    }
    return modifiers;
}

[[nodiscard]] Point clientPixelsToDip(LPARAM lparam, float scale) {
    return {static_cast<float>(GET_X_LPARAM(lparam)) / scale, static_cast<float>(GET_Y_LPARAM(lparam)) / scale};
}

[[nodiscard]] HCURSOR cursorForShape(CursorShape shape) {
    LPCWSTR identifier = IDC_ARROW;
    switch (shape) {
        case CursorShape::Arrow:
            identifier = IDC_ARROW;
            break;
        case CursorShape::IBeam:
            identifier = IDC_IBEAM;
            break;
        case CursorShape::Hand:
            identifier = IDC_HAND;
            break;
        case CursorShape::SizeAll:
            identifier = IDC_SIZEALL;
            break;
        case CursorShape::SizeWE:
            identifier = IDC_SIZEWE;
            break;
        case CursorShape::SizeNS:
            identifier = IDC_SIZENS;
            break;
        case CursorShape::SizeNWSE:
            identifier = IDC_SIZENWSE;
            break;
        case CursorShape::SizeNESW:
            identifier = IDC_SIZENESW;
            break;
        case CursorShape::Wait:
            identifier = IDC_WAIT;
            break;
        case CursorShape::Cross:
            identifier = IDC_CROSS;
            break;
        case CursorShape::Forbidden:
            identifier = IDC_NO;
            break;
    }
    return ::LoadCursorW(nullptr, identifier);
}

}  // namespace

LRESULT CALLBACK detail::WindowPrivate::wndProc(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam) {
    if (message == WM_NCCREATE) {
        auto* create = reinterpret_cast<CREATESTRUCTW*>(lparam);
        auto* self = static_cast<Window*>(create->lpCreateParams);
        if (self == nullptr) {
            return FALSE;
        }
        ::SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        return static_cast<LRESULT>(
            self->nativeMessage(hwnd, message, static_cast<std::uintptr_t>(wparam), static_cast<std::intptr_t>(lparam)));
    }
    auto* self = reinterpret_cast<Window*>(::GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (self == nullptr) {
        return ::DefWindowProcW(hwnd, message, wparam, lparam);
    }
    return static_cast<LRESULT>(
        self->nativeMessage(hwnd, message, static_cast<std::uintptr_t>(wparam), static_cast<std::intptr_t>(lparam)));
}

std::intptr_t Window::nativeMessage(void* native_window, unsigned int message, std::uintptr_t wparam, std::intptr_t lparam) {
    detail::DispatchScope dispatch;
    HWND hwnd = impl_->hwnd;
    switch (message) {
        case WM_NCCREATE: {
            impl_->hwnd = static_cast<HWND>(native_window);
            return TRUE;
        }
        case WM_CREATE:
            return 0;
        case WM_GETOBJECT:
            if (static_cast<LONG>(lparam) == UiaRootObjectId) {
                if (impl_->uia_provider == nullptr) {
                    impl_->uia_provider = detail::createWindowUiaProvider(*this);
                }
                return detail::returnWindowUiaProvider(static_cast<void*>(impl_->hwnd),
                                                       static_cast<unsigned int>(wparam), lparam,
                                                       impl_->uia_provider);
            }
            break;
        case WM_DESTROY: {
            impl_->modal_owner.reset();
            if (impl_->uia_provider != nullptr) {
                if (impl_->content) {
                    widgetBeingDestroyed(*impl_->content);
                }
                detail::disconnectWindowUiaProvider(impl_->uia_provider);
                impl_->uia_provider = nullptr;
            }
            if (impl_->registered) {
                if (Application* application = Application::instance(); application != nullptr) {
                    application->unregisterWindow(*this);
                }
                impl_->registered = false;
            }
            impl_->modal_running = false;
            impl_->hover_widget = nullptr;
            impl_->capture_widget = nullptr;
            impl_->focus_widget = nullptr;
            impl_->backbuffer_graphics.reset();
            impl_->backbuffer.reset();
            impl_->presenter.reset();
            impl_->backbuffer_width = 0;
            impl_->backbuffer_height = 0;
            impl_->dirty_full = true;
            closed.emit();
            return 0;
        }
        case WM_NCDESTROY: {
            const LRESULT result = ::DefWindowProcW(hwnd, message, wparam, lparam);
            impl_->hwnd = nullptr;
            impl_->shown = false;
            return result;
        }
        case WM_PAINT: {
            PAINTSTRUCT paint{};
            HDC dc = ::BeginPaint(hwnd, &paint);
            // The system can invalidate regions independently of Widget::update()
            // (occlusion, restore). It must be merged into the tracked dirty
            // region or the blit below would leave stale pixels in the
            // already-cleared area.
            if (!impl_->dirty_full && paint.rcPaint.right > paint.rcPaint.left &&
                paint.rcPaint.bottom > paint.rcPaint.top) {
                const Rect system_dirty{
                    static_cast<float>(paint.rcPaint.left) / impl_->scale,
                    static_cast<float>(paint.rcPaint.top) / impl_->scale,
                    static_cast<float>(paint.rcPaint.right - paint.rcPaint.left) / impl_->scale,
                    static_cast<float>(paint.rcPaint.bottom - paint.rcPaint.top) / impl_->scale};
                impl_->dirty = impl_->dirty.united(system_dirty);
            }
            paintNative(dc);
            ::EndPaint(hwnd, &paint);
            if (impl_->focus_widget && impl_->focus_widget->wantsImeInput()) updateImeWindows();
            return 0;
        }
        case WM_ERASEBKGND:
            return 1;
        case WM_SIZE: {
            updateClientMetrics();
            impl_->layout_requested = true;
            impl_->dirty_full = true;
            ensureLayout();
            ::InvalidateRect(hwnd, nullptr, FALSE);
            if (impl_->content) {
                resized.emit(impl_->client_dip);
            }
            return 0;
        }
        case WM_DPICHANGED: {
            const UINT new_dpi = HIWORD(wparam);
            if (new_dpi > 0) {
                impl_->dpi = static_cast<int>(new_dpi);
                impl_->scale = detail::scaleForDpi(impl_->dpi);
            }
            auto* suggested = reinterpret_cast<RECT*>(lparam);
            if (suggested != nullptr) {
                ::SetWindowPos(hwnd, nullptr, suggested->left, suggested->top, suggested->right - suggested->left,
                               suggested->bottom - suggested->top, SWP_NOZORDER | SWP_NOACTIVATE);
            }
            updateClientMetrics();
            impl_->layout_requested = true;
            impl_->dirty_full = true;
            ::InvalidateRect(hwnd, nullptr, FALSE);
            updateDarkTitleBar();
            return 0;
        }
        case WM_GETMINMAXINFO: {
            if (impl_->options.frame == WindowFrame::Borderless) {
                break;
            }
            auto* info = reinterpret_cast<MINMAXINFO*>(lparam);
            if (info != nullptr) {
                const DWORD style = static_cast<DWORD>(::GetWindowLongPtrW(hwnd, GWL_STYLE));
                const DWORD ex_style = static_cast<DWORD>(::GetWindowLongPtrW(hwnd, GWL_EXSTYLE));
                const RECT rect = detail::windowRectForClient(impl_->options.minimumSize, style, ex_style, impl_->dpi);
                info->ptMinTrackSize.x = std::max<LONG>(info->ptMinTrackSize.x, rect.right - rect.left);
                info->ptMinTrackSize.y = std::max<LONG>(info->ptMinTrackSize.y, rect.bottom - rect.top);
            }
            return 0;
        }
        case WM_MOUSEMOVE: {
            const Point position = clientPixelsToDip(lparam, impl_->scale);
            mouseMove(position, currentModifiers());
            if (!impl_->tracking_mouse_leave) {
                TRACKMOUSEEVENT track{};
                track.cbSize = sizeof(track);
                track.dwFlags = TME_LEAVE;
                track.hwndTrack = hwnd;
                ::TrackMouseEvent(&track);
                impl_->tracking_mouse_leave = true;
            }
            return 0;
        }
        case WM_MOUSELEAVE: {
            impl_->tracking_mouse_leave = false;
            clearHovered();
            return 0;
        }
        case WM_LBUTTONDOWN:
        case WM_RBUTTONDOWN:
        case WM_MBUTTONDOWN:
        case WM_XBUTTONDOWN: {
            const MouseButton button = message == WM_LBUTTONDOWN   ? MouseButton::Left
                                       : message == WM_RBUTTONDOWN ? MouseButton::Right
                                       : message == WM_MBUTTONDOWN ? MouseButton::Middle
                                                                    : MouseButton::X1;
            mousePress(clientPixelsToDip(lparam, impl_->scale), button, currentModifiers(), 1);
            return 0;
        }
        case WM_LBUTTONUP:
        case WM_RBUTTONUP:
        case WM_MBUTTONUP:
        case WM_XBUTTONUP: {
            const MouseButton button = message == WM_LBUTTONUP   ? MouseButton::Left
                                       : message == WM_RBUTTONUP ? MouseButton::Right
                                       : message == WM_MBUTTONUP ? MouseButton::Middle
                                                                  : MouseButton::X1;
            mouseRelease(clientPixelsToDip(lparam, impl_->scale), button, currentModifiers());
            return 0;
        }
        case WM_LBUTTONDBLCLK:
        case WM_RBUTTONDBLCLK:
        case WM_MBUTTONDBLCLK: {
            const MouseButton button = message == WM_LBUTTONDBLCLK   ? MouseButton::Left
                                       : message == WM_RBUTTONDBLCLK ? MouseButton::Right
                                                                      : MouseButton::Middle;
            mouseDoubleClick(clientPixelsToDip(lparam, impl_->scale), button, currentModifiers());
            return 0;
        }
        case WM_MOUSEWHEEL:
        case WM_MOUSEHWHEEL: {
            POINT point{GET_X_LPARAM(lparam), GET_Y_LPARAM(lparam)};
            ::ScreenToClient(hwnd, &point);
            const float delta = static_cast<float>(GET_WHEEL_DELTA_WPARAM(wparam)) / static_cast<float>(WHEEL_DELTA);
            const Point position{static_cast<float>(point.x) / impl_->scale, static_cast<float>(point.y) / impl_->scale};
            if (message == WM_MOUSEWHEEL) {
                wheel(position, 0.0f, delta, currentModifiers());
            } else {
                wheel(position, delta, 0.0f, currentModifiers());
            }
            return 0;
        }
        case WM_KEYDOWN: {
            const Key key = detail::keyFromVirtualKey(wparam);
            const bool auto_repeat = (lparam & (1LL << 30)) != 0;
            keyPress(key, currentModifiers(), auto_repeat);
            return 0;
        }
        case WM_SYSKEYDOWN: {
            // Let DefWindowProc handle system keys (Alt+F4 => SC_CLOSE,
            // Alt+Space => system menu) after app-level dispatch.
            const Key key = detail::keyFromVirtualKey(wparam);
            const bool auto_repeat = (lparam & (1LL << 30)) != 0;
            keyPress(key, currentModifiers(), auto_repeat);
            return ::DefWindowProcW(hwnd, message, wparam, lparam);
        }
        case WM_KEYUP: {
            keyRelease(detail::keyFromVirtualKey(wparam), currentModifiers());
            return 0;
        }
        case WM_SYSKEYUP: {
            keyRelease(detail::keyFromVirtualKey(wparam), currentModifiers());
            return ::DefWindowProcW(hwnd, message, wparam, lparam);
        }
        case WM_SYSCHAR:
            // Alt+key combinations must not be inserted as text.
            return 0;
        case WM_IME_STARTCOMPOSITION:
            compositionChanged({}, 0);
            return 0;
        case WM_IME_COMPOSITION: {
            HIMC input_context = ::ImmGetContext(hwnd);
            if (input_context != nullptr) {
                const auto composition_string = [&](DWORD kind) {
                    const LONG bytes = ::ImmGetCompositionStringW(input_context, kind, nullptr, 0);
                    if (bytes <= 0 || bytes % sizeof(wchar_t) != 0) {
                        return std::wstring();
                    }
                    std::wstring text(static_cast<std::size_t>(bytes) / sizeof(wchar_t), L'\0');
                    const LONG actual = ::ImmGetCompositionStringW(input_context, kind, text.data(), bytes);
                    if (actual < 0 || actual > bytes) return std::wstring{};
                    text.resize(static_cast<std::size_t>(actual) / sizeof(wchar_t));
                    return text;
                };
                if ((lparam & GCS_RESULTSTR) != 0) {
                    const std::wstring result = composition_string(GCS_RESULTSTR);
                    compositionChanged({}, 0);
                    textInput(wideToUtf8(result));
                }
                if ((lparam & (GCS_COMPSTR | GCS_CURSORPOS)) != 0) {
                    const std::wstring composing = composition_string(GCS_COMPSTR);
                    const LONG cursor = ::ImmGetCompositionStringW(input_context, GCS_CURSORPOS, nullptr, 0);
                    compositionChanged(wideToUtf8(composing), static_cast<int>(std::max<LONG>(cursor, 0)));
                }
                ::ImmReleaseContext(hwnd, input_context);
            }
            return 0;
        }
        case WM_IME_ENDCOMPOSITION:
            compositionChanged({}, 0);
            return 0;
        case WM_CHAR: {
            const wchar_t character = static_cast<wchar_t>(wparam);
            // Filter C0 control characters. TranslateMessage turns Ctrl+A,
            // Ctrl+C, Ctrl+V, ... into WM_CHAR with control codes; those must
            // be handled by keyPressEvent, never inserted into an editor.
            if (character < 0x20 || character == 0x7F) {
                return 0;
            }
            std::wstring wide;
            if (character >= 0xD800 && character <= 0xDBFF) {
                impl_->pending_high_surrogate = character;
                return 0;
            }
            if (character >= 0xDC00 && character <= 0xDFFF) {
                if (impl_->pending_high_surrogate != 0) {
                    wide.push_back(impl_->pending_high_surrogate);
                }
                impl_->pending_high_surrogate = 0;
                wide.push_back(character);
            } else {
                impl_->pending_high_surrogate = 0;
                wide.push_back(character);
            }
            textInput(wideToUtf8(wide));
            return 0;
        }
        case WM_SETFOCUS: {
            setWindowActive(true);
            if (impl_->focus_widget != nullptr) {
                FocusEvent event(Event::Type::FocusIn);
                impl_->focus_widget->focusInEvent(event);
                impl_->focus_widget->update();
            }
            return 0;
        }
        case WM_KILLFOCUS: {
            setWindowActive(false);
            if (impl_->focus_widget != nullptr) {
                FocusEvent event(Event::Type::FocusOut);
                impl_->focus_widget->focusOutEvent(event);
                impl_->focus_widget->update();
            }
            return 0;
        }
        case WM_MOUSEACTIVATE:
            if (impl_->background) return MA_NOACTIVATEANDEAT;
            break;
        case WM_ACTIVATE: {
            const bool now_active = LOWORD(wparam) != WA_INACTIVE;
            const bool was_active = impl_->active;
            setWindowActive(now_active);
            if (!now_active) {
                clearHovered();
                if (was_active) {
                    deactivated.emit();
                }
            } else if (!was_active) {
                activated.emit();
            }
            return 0;
        }
        case WM_SETCURSOR: {
            if (LOWORD(lparam) == HTCLIENT) {
                POINT point{};
                ::GetCursorPos(&point);
                ::ScreenToClient(hwnd, &point);
                const Point position{static_cast<float>(point.x) / impl_->scale,
                                     static_cast<float>(point.y) / impl_->scale};
                Widget* target = widgetAt(position);
                const CursorShape shape = target != nullptr ? target->cursor() : CursorShape::Arrow;
                ::SetCursor(cursorForShape(shape));
                return TRUE;
            }
            break;
        }
        case WM_CLOSE: {
            CloseEvent event;
            closeEvent(event);
            if (event.isAccepted() || impl_->force_close) {
                impl_->force_close = false;
                ::DestroyWindow(hwnd);
            }
            return 0;
        }
        case WM_CONTEXTMENU: {
            POINT point{GET_X_LPARAM(lparam), GET_Y_LPARAM(lparam)};
            if (point.x == -1 && point.y == -1) {
                ::GetCursorPos(&point);
            }
            const Point global{static_cast<float>(point.x), static_cast<float>(point.y)};
            ::ScreenToClient(hwnd, &point);
            const Point position{static_cast<float>(point.x) / impl_->scale,
                                 static_cast<float>(point.y) / impl_->scale};
            Widget* target = widgetAt(position);
            if (target == nullptr) {
                target = impl_->content.get();
            }
            if (target != nullptr) {
                ContextMenuEvent event(position - target->boundsInWindow().position(), global);
                target->contextMenuEvent(event);
            }
            return 0;
        }
        case WM_CAPTURECHANGED: {
            if (impl_->capture_widget != nullptr && reinterpret_cast<HWND>(lparam) != hwnd) {
                Widget* target = impl_->capture_widget;
                impl_->capture_widget = nullptr;
                target->cancelInteraction();
                target->setPressed(false);
                target->update();
            }
            return 0;
        }
        default:
            break;
    }
    return ::DefWindowProcW(hwnd, message, wparam, lparam);
}

}  // namespace aurora
