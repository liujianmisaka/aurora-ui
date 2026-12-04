// Internal platform/drawing helpers. Never installed into the public include
// directory; only Aurora sources may include this header.
#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include <windows.h>
#include <windowsx.h>

#include <objbase.h>
#include <gdiplus.h>

#include <string>
#include <string_view>

#include "aurora/core/strings.hpp"
#include "aurora/core/types.hpp"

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


