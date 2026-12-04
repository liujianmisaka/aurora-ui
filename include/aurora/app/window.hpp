#pragma once

#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>

#include "aurora/core/error.hpp"
#include "aurora/core/event.hpp"
#include "aurora/core/signal.hpp"
#include "aurora/core/types.hpp"
#include "aurora/paint/image.hpp"

namespace aurora {

class Application;
class Painter;
struct Theme;
class Widget;

namespace detail {
struct WindowPrivate;
}

enum class WindowFrame : std::uint8_t {
    Standard,    // WS_OVERLAPPEDWINDOW with system title bar
    Borderless,  // WS_POPUP, used by combo boxes, menus and custom chrome
};

struct WindowOptions {
    std::string title = "Aurora UI";
    Size size{960.0f, 640.0f};          // client area, DIPs
    Size minimumSize{320.0f, 240.0f};   // client area, DIPs
    bool resizable = true;
    bool centered = true;
    bool startMaximized = false;
    bool darkTitleBar = true;           // follow the active theme
    WindowFrame frame = WindowFrame::Standard;
    bool topMost = false;
    bool toolWindow = false;            // true: no taskbar button
};

// Top-level native window. A Window owns a Widget tree (see content()) but is
// itself not a Widget: native lifetime and widget lifetime stay decoupled.
class Window {
public:
    explicit Window(WindowOptions options = {});
    virtual ~Window();

    Window(const Window&) = delete;
    Window& operator=(const Window&) = delete;
    Window(Window&&) = delete;
    Window& operator=(Window&&) = delete;

    // -- Native window ------------------------------------------------------
    void show();
    void hide();
    void close();
    [[nodiscard]] bool isVisible() const noexcept;
    // True for tool/popup windows (borderless combo/menu popups). Used by
    // Application to decide when the last "real" window has been closed.
    [[nodiscard]] bool isPopupWindow() const noexcept;
    // Win32 HWND. The public API is platform neutral; this is an escape hatch.
    [[nodiscard]] void* nativeHandle() const noexcept;

    // -- Content ------------------------------------------------------------
    [[nodiscard]] Widget& content();
    [[nodiscard]] const Widget& content() const;
    void setContent(std::unique_ptr<Widget> content);

    // -- Properties ---------------------------------------------------------
    [[nodiscard]] std::string title() const;
    void setTitle(std::string title);
    // Client area in DIPs.
    [[nodiscard]] Size size() const noexcept;
    void setSize(Size size);
    [[nodiscard]] Size minimumSize() const noexcept;
    void setMinimumSize(Size size);
    [[nodiscard]] Rect clientRect() const noexcept;
    void centerOnScreen();
    // Outer top-left corner in screen DIPs (for Borderless windows this is the
    // client origin). Used to place popups / menus.
    void setPosition(Point screen_position);
    [[nodiscard]] Point position() const;
    // Content (DIP) <-> screen (DIP) coordinate conversion.
    [[nodiscard]] Point contentToScreen(Point content_point) const;
    [[nodiscard]] Point screenToContent(Point screen_point) const;

    [[nodiscard]] int dpi() const noexcept;
    [[nodiscard]] float scale() const noexcept;
    [[nodiscard]] const Theme& theme() const;
    // Called by Application when the theme changes.
    void applyTheme();

    // -- Rendering / capture ------------------------------------------------
    // Renders the widget tree into an image. Works whether or not the window
    // is shown. `scale_override` <= 0 uses the window's current DPI scale.
    [[nodiscard]] Image renderToImage(float scale_override = 0.0f);
    // Renders into an existing image. `target` must already have the exact
    // pixel size implied by scale_override (or window scale when 0). This
    // avoids per-frame bitmap allocation for benchmarks/recording.
    [[nodiscard]] Status renderInto(Image& target, float scale_override = 0.0f);
    // Renders only `dirty` (content DIP coordinates) into an existing image.
    // Useful for incremental capture and for benchmarking partial repaints;
    // the target size must match the full window at the given scale.
    [[nodiscard]] Status renderInto(Image& target, Rect dirty, float scale_override = 0.0f);
    [[nodiscard]] Status saveScreenshot(const std::filesystem::path& file, float scale_override = 0.0f);

    // -- Programmatic input (automation, tests, deterministic screenshots) ---
    void dispatchMouseMove(Point position, Modifier modifiers = Modifier::None);
    void dispatchMousePress(Point position, MouseButton button = MouseButton::Left,
                            Modifier modifiers = Modifier::None);
    void dispatchMouseRelease(Point position, MouseButton button = MouseButton::Left,
                              Modifier modifiers = Modifier::None);
    void dispatchMouseDoubleClick(Point position, MouseButton button = MouseButton::Left,
                                  Modifier modifiers = Modifier::None);
    void dispatchWheel(Point position, float delta_y, Modifier modifiers = Modifier::None);
    void dispatchKeyPress(Key key, Modifier modifiers = Modifier::None);
    void dispatchKeyRelease(Key key, Modifier modifiers = Modifier::None);
    void dispatchTextInput(std::string_view utf8_text);

    [[nodiscard]] Widget* widgetAt(Point position);
    [[nodiscard]] Widget* focusWidget() const noexcept;

    // -- Repaint requests ---------------------------------------------------
    void update();
    void update(Rect dirty);

    // -- Modal support (Dialogs) --------------------------------------------
    // Shows the window, disables `owner` (defaults to the active window), runs
    // a nested message loop and returns the dialog result. close() without an
    // explicit result reports Rejected.
    [[nodiscard]] DialogResult showModal(Window* owner = nullptr);
    void accept();
    void reject();
    void setDialogResult(DialogResult result) noexcept;
    [[nodiscard]] DialogResult dialogResult() const noexcept;
    [[nodiscard]] bool isModal() const noexcept;

    Signal<void()> closed;
    Signal<void(Size)> resized;
    Signal<void()> activated;
    Signal<void()> deactivated;
    // Unhandled key press; used by popup windows (combo boxes, menus) to close
    // on Escape. Widgets get first chance to consume the key.
    Signal<void(Key, Modifier)> keyPressed;

protected:
    // Called when the user requests a close (WM_CLOSE / close()). Accepting
    // destroys the native window; ignoring keeps it open.
    virtual void closeEvent(CloseEvent& event);

private:
    friend struct detail::WindowPrivate;
    friend class Application;
    friend class Widget;
    friend class Timer;

    struct Impl;
    std::unique_ptr<Impl> impl_;

    // Single native message entrance (Win32 values; see window.cpp).
    std::intptr_t nativeMessage(void* native_window, unsigned int message, std::uintptr_t wparam,
                                std::intptr_t lparam);

    // Paints the widget tree into a Gdiplus::Graphics (passed as void*).
    void paintScene(void* native_graphics, float render_scale, Rect dirty);
    [[nodiscard]] Status renderIntoRegion(Image& target, Rect dirty, float scale_override);

    // Widget notifications.
    void requestLayout();
    void invalidateWidget(Rect content_rect);
    void focusWidget(Widget* widget);
    void clearFocusWidget();
    void widgetHidden(Widget& widget);
    void widgetDisabled(Widget& widget);
    // Clears hover/capture/focus references when a widget is being destroyed
    // (no virtual calls / repaints on the dying widget).
    void widgetBeingDestroyed(Widget& widget);

    // Painting / layout.
    void ensureLayout();
    void paintContent(Painter& painter, Rect dirty);
    void paintWidgetTree(Widget& widget, Painter& painter, Rect dirty);
    void paintNative(void* native_dc);
    void ensureBackbuffer(int pixel_width, int pixel_height);
    void updateClientMetrics();
    void resizeWindowToClient(Size client_size);
    void updateHovered(Point position);
    // Overload used by mouse dispatch when the hit-test result is already known.
    void updateHovered(Point position, Widget* hovered);
    void clearHovered();
    void requestFocusTraversal(bool backwards);

    // Input dispatch (shared by native and synthetic paths).
    void mouseMove(Point position, Modifier modifiers);
    void mousePress(Point position, MouseButton button, Modifier modifiers, int click_count);
    void mouseRelease(Point position, MouseButton button, Modifier modifiers);
    void mouseDoubleClick(Point position, MouseButton button, Modifier modifiers);
    void wheel(Point position, float delta_x, float delta_y, Modifier modifiers);
    void keyPress(Key key, Modifier modifiers, bool auto_repeat);
    void keyRelease(Key key, Modifier modifiers);
    void textInput(std::string_view utf8_text);

    void setWindowActive(bool active);
    void destroyNative();
    void updateDarkTitleBar();
    [[nodiscard]] bool isActiveWindow() const noexcept;
};
}  // namespace aurora




