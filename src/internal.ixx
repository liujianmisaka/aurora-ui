// Aurora private module partition: implementation-only Win32/GDI+ helpers.
//
// This partition is imported by module implementation units as
// `import :internal;`. It is NOT imported/exported by the primary module
// interface, so consumers of `import aurora.core;` never see these entities.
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

export module aurora.ui:internal;

import std;
import aurora.core;
import :paint;
import :theme;
import :layout;
import :widget;
import :controls;
import :model_view;
import :app;

export {
// ===== native.hpp (migrated to private partition) =====
// Generated internal header (includes stripped).

// Internal platform/drawing helpers. Never installed into the public include
// directory; only Aurora sources may include this header.

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif





namespace aurora::detail {

[[nodiscard]] inline Gdiplus::Color toGdiColor(Color color) {
    return Gdiplus::Color(color.a, color.r, color.g, color.b);
}

[[nodiscard]] inline Gdiplus::RectF toRectF(Rect rect) {
    return Gdiplus::RectF(rect.x, rect.y, rect.width, rect.height);
}

[[nodiscard]] inline Gdiplus::PointF toPointF(Point point) {
    return Gdiplus::PointF(point.x, point.y);
}

[[nodiscard]] inline Rect fromRectF(const Gdiplus::RectF& rect) {
    return {rect.X, rect.Y, rect.Width, rect.Height};
}

[[nodiscard]] inline std::wstring toWide(std::string_view text) {
    return utf8ToWide(text);
}

// Finds the GDI+ encoder CLSID for a MIME type ("image/png").
[[nodiscard]] bool findEncoderClsid(const wchar_t* mime_type, CLSID& clsid);

// Converts a Win32 virtual-key code to the public Key enum (values are
// intentionally identical; unknown codes map to Key::Unknown).
[[nodiscard]] Key keyFromVirtualKey(WPARAM virtual_key);

}  // namespace aurora::detail

// ===== gdi_resources.hpp (migrated to private partition) =====
// Generated internal header (includes stripped).


// Internal GDI+ font resource. Defined outside the public headers so that
// <windows.h>/<gdiplus.h> never leak to library consumers.



namespace aurora::detail {

struct FontData {
    std::string family;
    float size_dip = 14.0f;
    FontWeight weight = FontWeight::Normal;
    bool italic = false;
    // Lazily created on first use and cached. Must be destroyed before
    // GdiplusShutdown; all Font instances in user code must not outlive
    // Application.
    mutable std::unique_ptr<Gdiplus::Font> native;

    [[nodiscard]] Gdiplus::Font* nativeFont() const;
};

struct ImageData {
    std::unique_ptr<Gdiplus::Bitmap> bitmap;
};

// Releases painter caches (measurement surface, rounded-rect paths, text cache)
// that own GDI+ objects. Must be called before GdiplusShutdown().
void clearPainterCaches() noexcept;

}  // namespace aurora::detail

// ===== control_style.hpp (migrated to private partition) =====
// Generated internal header (includes stripped).

// Shared painting helpers for built-in controls. Internal header.
//
// Goal: every control paints hover/pressed/focus/disabled states the same way.
// Controls should prefer these helpers over ad-hoc brushes so that light/dark
// themes stay consistent.



namespace aurora::detail {

struct ControlVisualState {
    bool hovered = false;
    bool pressed = false;
    bool focused = false;
    bool enabled = true;
};

// Source-over blend of `layer` on top of `base` (both usually opaque).
[[nodiscard]] inline Color overlay(Color base, Color layer) {
    if (layer.a == 0) {
        return base;
    }
    const float alpha = static_cast<float>(layer.a) / 255.0f;
    const auto blend = [alpha](std::uint8_t bottom, std::uint8_t top) {
        return static_cast<std::uint8_t>(static_cast<float>(bottom) * (1.0f - alpha) +
                                         static_cast<float>(top) * alpha);
    };
    return Color{blend(base.r, layer.r), blend(base.g, layer.g), blend(base.b, layer.b), base.a};
}

// Applies hover/pressed overlays for an enabled control.
[[nodiscard]] inline Color interactiveFill(Color base, const Theme& theme, const ControlVisualState& state) {
    if (!state.enabled) {
        return base;
    }
    if (state.pressed) {
        return overlay(base, theme.palette.pressedOverlay);
    }
    if (state.hovered) {
        return overlay(base, theme.palette.hoverOverlay);
    }
    return base;
}

inline void paintFocusRing(Painter& painter, Rect rect, float radius, const Theme& theme) {
    const float width = theme.metrics.focusRingWidth;
    if (width <= 0.0f) {
        return;
    }
    painter.drawRoundedRect(rect.deflated(Insets::all(width * 0.5f)), radius, theme.palette.focusRing, width);
}

inline void paintSurface(Painter& painter, Rect rect, float radius, Color fill, std::optional<Color> border,
                         const Theme& theme) {
    painter.fillRoundedRect(rect, radius, fill);
    if (border.has_value() && border->a > 0) {
        const float width = theme.metrics.borderWidth;
        painter.drawRoundedRect(rect.deflated(Insets::all(width * 0.5f)), radius, *border, width);
    }
}

// A crisp check mark inside `box`.
inline void drawCheckMark(Painter& painter, Rect box, Color color, float width = 2.0f) {
    Path path;
    path.moveTo({box.x + box.width * 0.20f, box.y + box.height * 0.52f});
    path.lineTo({box.x + box.width * 0.42f, box.y + box.height * 0.74f});
    path.lineTo({box.x + box.width * 0.80f, box.y + box.height * 0.28f});
    painter.drawPath(path, color, width);
}

inline void drawChevron(Painter& painter, Point center, float size, Color color, bool pointing_up = false,
                        float width = 1.6f) {
    Path path;
    const float half = size * 0.5f;
    const float quarter = size * 0.25f;
    if (pointing_up) {
        path.moveTo({center.x - half, center.y + quarter});
        path.lineTo({center.x, center.y - quarter});
        path.lineTo({center.x + half, center.y + quarter});
    } else {
        path.moveTo({center.x - half, center.y - quarter});
        path.lineTo({center.x, center.y + quarter});
        path.lineTo({center.x + half, center.y - quarter});
    }
    painter.drawPath(path, color, width);
}

// Filled circle used by radio buttons / slider thumbs.
inline void drawDot(Painter& painter, Point center, float radius, Color color) {
    painter.fillCircle(center, radius, color);
}

// Clamps a value to [low, high].
[[nodiscard]] inline float clampValue(float value, float low, float high) {
    return std::clamp(value, low, high);
}

}  // namespace aurora::detail

// ===== window_private.hpp (migrated to private partition) =====
// Generated internal header (includes stripped).


namespace aurora {

class Window;

namespace detail {

// Window class name shared by Application (registration) and Window (creation).
inline constexpr wchar_t kTopLevelWindowClass[] = L"AuroraUI.TopLevelWindow";

// Limit the bypass to the current editor paint, including IME overlays.
struct EditableTextScope {
    static inline thread_local bool active = false;
    bool previous = std::exchange(active, true);
    ~EditableTextScope() { active = previous; }
};

// Native trampoline and access to implementation details shared by UIA providers.
struct WindowPrivate {
    static Rect propertyRowRect(PropertyGrid& grid, int row) {
        return grid.rowRect(row);
    }
    static std::weak_ptr<int> uiaAttachment(Widget* widget) {
        if (!widget->uia_attachment_) {
            widget->uia_attachment_ = std::make_shared<int>(0);
        }
        return widget->uia_attachment_;
    }
    static LRESULT CALLBACK wndProc(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam);
};

}  // namespace detail
}  // namespace aurora

// ===== DirectWrite text engine =====
namespace aurora::detail {

// Windows-native text layout/rendering engine used by Painter. It owns the
// DirectWrite factory and uses a Direct2D DC render target to composite text
// onto the painter's HDC. Returns nullopt from measure() when DirectWrite is
// unavailable so Painter can fall back to GDI+.
class TextEngine {
public:
    static TextEngine& instance();

    [[nodiscard]] bool available() const noexcept;
    [[nodiscard]] std::optional<Size> measure(std::string_view utf8_text, const Font& font,
                                              std::optional<float> max_width);
    [[nodiscard]] std::optional<float> lineHeight(const Font& font);
    [[nodiscard]] bool draw(void* native_dc, std::array<float, 6> transform, Rect clip,
                            Rect bounds, std::string_view utf8_text, const Font& font,
                            Color color, TextAlignment alignment, bool wrap, bool ellipsis);
    [[nodiscard]] bool fillRect(void* native_dc, std::array<float, 6> transform, Rect clip,
                                Rect rect, Color color);
    [[nodiscard]] bool drawRect(void* native_dc, std::array<float, 6> transform, Rect clip,
                                Rect rect, Color color, float width);
    [[nodiscard]] bool fillRoundedRect(void* native_dc, std::array<float, 6> transform, Rect clip,
                                       Rect rect, float radius, Color color);
    [[nodiscard]] bool drawRoundedRect(void* native_dc, std::array<float, 6> transform, Rect clip,
                                       Rect rect, float radius, Color color, float width);
    [[nodiscard]] bool drawLine(void* native_dc, std::array<float, 6> transform, Rect clip,
                                Point from, Point to, Color color, float width);
    [[nodiscard]] bool fillEllipse(void* native_dc, std::array<float, 6> transform, Rect clip,
                                   Rect rect, Color color);
    [[nodiscard]] bool drawEllipse(void* native_dc, std::array<float, 6> transform, Rect clip,
                                   Rect rect, Color color, float width);

private:
    TextEngine();
    ~TextEngine() = default;
    TextEngine(const TextEngine&) = delete;
    TextEngine& operator=(const TextEngine&) = delete;

    [[nodiscard]] std::wstring familyFor(const std::string& requested);
    [[nodiscard]] void* formatFor(const Font& font);
    [[nodiscard]] bool beginD2D(void* native_dc, std::array<float, 6> transform, Rect clip);
    [[nodiscard]] bool endD2D();

    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace aurora::detail

// ===== Batched Direct2D frame renderer =====
namespace aurora::detail {

class D2DFrameRenderer {
public:
    static D2DFrameRenderer& instance();
    // Releases D2D/DWrite/WIC resources; must run before GDI+/COM shutdown.
    static void shutdown();

    [[nodiscard]] bool begin(int width, int height);
    [[nodiscard]] bool setState(std::array<float, 6> transform, Rect clip);
    [[nodiscard]] bool end(void* native_dc, Rect dirty);
    [[nodiscard]] bool fillRect(Rect rect, Color color);
    [[nodiscard]] bool drawRect(Rect rect, Color color, float width);
    [[nodiscard]] bool fillRoundedRect(Rect rect, float radius, Color color);
    [[nodiscard]] bool drawRoundedRect(Rect rect, float radius, Color color, float width);
    [[nodiscard]] bool drawLine(Point from, Point to, Color color, float width);
    [[nodiscard]] bool fillEllipse(Rect rect, Color color);
    [[nodiscard]] bool drawEllipse(Rect rect, Color color, float width);
    [[nodiscard]] bool drawText(Rect bounds, std::string_view utf8_text, const Font& font,
                                Color color, TextAlignment alignment, bool wrap, bool ellipsis);
    [[nodiscard]] bool fillLinearGradient(Rect rect, Color from, Color to,
                                          Orientation orientation, float radius);
    [[nodiscard]] bool fillPath(std::span<const Point> points,
                                std::span<const std::uint8_t> types, Color color);
    [[nodiscard]] bool drawPath(std::span<const Point> points,
                                std::span<const std::uint8_t> types, Color color, float width);
    [[nodiscard]] bool drawImage(Rect bounds, int width, int height, const void* pixels,
                                 int stride, bool smooth);

private:
    D2DFrameRenderer();
    ~D2DFrameRenderer() = default;
    D2DFrameRenderer(const D2DFrameRenderer&) = delete;
    D2DFrameRenderer& operator=(const D2DFrameRenderer&) = delete;

    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace aurora::detail

// ===== UI Automation =====
namespace aurora::detail {

[[nodiscard]] void* createWindowUiaProvider(Window& window);
[[nodiscard]] std::intptr_t returnWindowUiaProvider(void* hwnd, unsigned int wparam,
                                                    std::intptr_t lparam, void* provider);
void disconnectWindowUiaProvider(void* provider);
void invalidateWidgetUiaProvider(Window* window, Widget* widget);
void notifyUiaNameChanged(Window* window, Widget* widget);
void notifyUiaFocusChanged(void* provider, Widget* widget);

// UIA pattern provider factories live in accessibility_patterns.cpp.
IUnknown* createInvokePatternProvider(Window& window, Widget* widget);
IUnknown* createTogglePatternProvider(Widget* widget);
IUnknown* createRangeValuePatternProvider(Widget* widget);
IUnknown* createExpandCollapsePatternProvider(Widget* widget);
IUnknown* createValuePatternProvider(Widget* widget);
IUnknown* createScrollPatternProvider(Widget* widget);

// Host boundary for providers split out of accessibility.cpp.
class UiaProviderHost {
public:
    virtual ~UiaProviderHost() = default;
    [[nodiscard]] virtual void* widgetFragment(Widget* widget) = 0;
    [[nodiscard]] virtual void* fragmentRootAddRef() = 0;
};

IUnknown* createTextProvider(Window& window, UiaProviderHost& root, Widget* widget);
IUnknown* createListBoxSelectionProvider(Window& window, UiaProviderHost& root, ListBox* list);
IUnknown* createTableSelectionProvider(Window& window, UiaProviderHost& root, TableView* table);
IUnknown* createTableGridProvider(Window& window, UiaProviderHost& root, TableView* table);
IUnknown* createTableGridProvider(Window& window, UiaProviderHost& root, PropertyGrid* table);
IUnknown* createTreeSelectionProvider(Window& window, UiaProviderHost& root, TreeView* tree);

[[nodiscard]] std::wstring textOfWidget(Widget* widget);

}  // namespace aurora::detail

}  // export















