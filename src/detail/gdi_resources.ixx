module;
#include <windows.h>
#include <objidl.h>
#include <gdiplus.h>

export module aurora.ui:gdi_resources;

import std;
import aurora.core;
import :paint;

export namespace aurora::detail {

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
// Finds the GDI+ encoder CLSID for a MIME type ("image/png").
[[nodiscard]] bool findEncoderClsid(const wchar_t* mime_type, CLSID& clsid);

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
