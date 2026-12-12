module;

#include <windows.h>
#include <objidl.h>
#include <gdiplus.h>

export module aurora.ui:gdi_cache;

import std;
import aurora.core;
import :paint;

export namespace aurora::detail::paint_cache {

void appendRoundedRect(Gdiplus::GraphicsPath& path, Rect rect, float radius);
[[nodiscard]] const std::wstring& toWideScratch(std::string_view text);
[[nodiscard]] bool paintCachesEnabled();
[[nodiscard]] std::string textRasterKey(std::string_view text, const Font& font, Color color,
                                        Gdiplus::RectF bounds, int pixel_width, int pixel_height,
                                        float scale, TextAlignment alignment, bool wrap,
                                        bool ellipsis);
[[nodiscard]] std::shared_ptr<Gdiplus::Bitmap> lookupTextRaster(const std::string& key);
void storeTextRaster(const std::string& key, std::shared_ptr<Gdiplus::Bitmap> bitmap,
                     std::size_t bytes);
void configureTextFormat(Gdiplus::StringFormat& format, TextAlignment alignment, bool wrap, bool ellipsis);
[[nodiscard]] const Gdiplus::StringFormat& cachedTextFormat(TextAlignment alignment, bool wrap, bool ellipsis);
[[nodiscard]] const Gdiplus::GraphicsPath& cachedRoundedRect(Rect rect, float radius);

}  // namespace aurora::detail::paint_cache
