// Generated internal header (includes stripped).
#pragma once

#include "native.hpp"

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
