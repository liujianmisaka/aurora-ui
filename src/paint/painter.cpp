module;

#include <windows.h>
#include <objidl.h>
#include <gdiplus.h>

module aurora.ui;

import std;
import :editing;
import :gdi_resources;
import :text_engine;
import :gpu_frame;
import :gdi_cache;

namespace aurora {

using namespace detail::paint_cache;

namespace {

constexpr float kClipInfinity = 1.0e7f;

[[nodiscard]] Gdiplus::Font* nativeFontOf(const Font& font) {
    return static_cast<Gdiplus::Font*>(font.nativeFontHandle());
}

void extractPathData(const Gdiplus::GraphicsPath& gdi_path, std::vector<Point>& points,
                     std::vector<std::uint8_t>& types) {
    const int count = gdi_path.GetPointCount();
    if (count <= 0) {
        return;
    }
    std::vector<Gdiplus::PointF> gdi_points(static_cast<std::size_t>(count));
    std::vector<BYTE> gdi_types(static_cast<std::size_t>(count));
    if (gdi_path.GetPathPoints(gdi_points.data(), count) != Gdiplus::Ok ||
        gdi_path.GetPathTypes(gdi_types.data(), count) != Gdiplus::Ok) {
        return;
    }
    points.reserve(gdi_points.size());
    types.reserve(gdi_types.size());
    for (std::size_t index = 0; index < gdi_points.size(); ++index) {
        points.push_back(Point{gdi_points[index].X, gdi_points[index].Y});
        types.push_back(static_cast<std::uint8_t>(gdi_types[index]));
    }
}

}  // namespace

struct Path::Impl {
    Gdiplus::GraphicsPath path;
};

Path::Path() : impl_(std::make_unique<Impl>()) {}

Path::~Path() = default;

Path::Path(Path&&) noexcept = default;

Path& Path::operator=(Path&&) noexcept = default;

Path& Path::moveTo(Point point) {
    impl_->path.StartFigure();
    impl_->path.AddLine(detail::toPointF(point), detail::toPointF(point));
    return *this;
}

Path& Path::lineTo(Point point) {
    impl_->path.AddLine(detail::toPointF(point), detail::toPointF(point));
    return *this;
}

Path& Path::quadraticTo(Point control, Point end) {
    const Gdiplus::PointF start = [&] {
        Gdiplus::PointF last{};
        int count = impl_->path.GetPointCount();
        if (count > 0) {
            impl_->path.GetLastPoint(&last);
        }
        return last;
    }();
    const Gdiplus::PointF control_f = detail::toPointF(control);
    const Gdiplus::PointF end_f = detail::toPointF(end);
    // Convert quadratic (start, control, end) to cubic control points.
    const Gdiplus::PointF cubic1{start.X + (control_f.X - start.X) * 2.0f / 3.0f,
                                 start.Y + (control_f.Y - start.Y) * 2.0f / 3.0f};
    const Gdiplus::PointF cubic2{end_f.X + (control_f.X - end_f.X) * 2.0f / 3.0f,
                                 end_f.Y + (control_f.Y - end_f.Y) * 2.0f / 3.0f};
    impl_->path.AddBezier(start, cubic1, cubic2, end_f);
    return *this;
}

Path& Path::cubicTo(Point control1, Point control2, Point end) {
    Gdiplus::PointF start{};
    if (impl_->path.GetPointCount() > 0) {
        impl_->path.GetLastPoint(&start);
    }
    impl_->path.AddBezier(start, detail::toPointF(control1), detail::toPointF(control2), detail::toPointF(end));
    return *this;
}

Path& Path::addRoundedRect(Rect rect, float radius) {
    appendRoundedRect(impl_->path, rect, radius);
    return *this;
}

Path& Path::addCircle(Point center, float radius) {
    impl_->path.StartFigure();
    impl_->path.AddEllipse(Gdiplus::RectF(center.x - radius, center.y - radius, radius * 2.0f, radius * 2.0f));
    return *this;
}

Path& Path::addEllipse(Rect rect) {
    impl_->path.StartFigure();
    impl_->path.AddEllipse(detail::toRectF(rect));
    return *this;
}

Path& Path::close() {
    impl_->path.CloseFigure();
    return *this;
}

struct Painter::Impl {
    struct SavedState {
        Gdiplus::GraphicsState native_state = 0;
        Rect clip;
    };

    Impl() { pen.SetLineJoin(Gdiplus::LineJoinRound); }

    Gdiplus::Graphics* graphics = nullptr;
    float scale = 1.0f;
    bool direct2d_text = false;
    Rect clip{-kClipInfinity, -kClipInfinity, kClipInfinity * 2.0f, kClipInfinity * 2.0f};
    std::vector<SavedState> stack;
    // Reused by every primitive draw; avoids a GDI+ object allocation per call.
    Gdiplus::SolidBrush brush{Gdiplus::Color(0, 0, 0, 0)};
    Gdiplus::Pen pen{Gdiplus::Color(0, 0, 0, 0), 1.0f};
    int target_width = 0;
    int target_height = 0;
    Rect frame_dirty{};
    bool d2d_frame_open = false;

    [[nodiscard]] bool ensureD2DFrame() {
        if (!direct2d_text || graphics == nullptr || target_width <= 0 || target_height <= 0) {
            return false;
        }
        if (d2d_frame_open) {
            return true;
        }
        if (!detail::D2DFrameRenderer::instance().begin(target_width, target_height)) {
            return false;
        }
        d2d_frame_open = true;
        return true;
    }

    [[nodiscard]] bool updateD2DFrameState() {
        if (!d2d_frame_open) {
            return false;
        }
        Gdiplus::Matrix matrix;
        if (graphics->GetTransform(&matrix) != Gdiplus::Ok) {
            return false;
        }
        float elements[6]{};
        matrix.GetElements(elements);
        return detail::D2DFrameRenderer::instance().setState(
            std::array<float, 6>{elements[0], elements[1], elements[2], elements[3], elements[4],
                                 elements[5]},
            clip);
    }

    void flushD2DFrame() {
        if (!d2d_frame_open) {
            return;
        }
        HDC dc = graphics->GetHDC();
        (void)detail::D2DFrameRenderer::instance().end(dc, frame_dirty);
        graphics->ReleaseHDC(dc);
        d2d_frame_open = false;
    }
};

Painter::Painter(void* native_graphics, float scale, bool direct2d_text, int target_width,
                 int target_height, Rect dirty)
    : impl_(std::make_unique<Impl>()) {
    impl_->graphics = static_cast<Gdiplus::Graphics*>(native_graphics);
    impl_->scale = scale;
    impl_->direct2d_text = direct2d_text;
    impl_->target_width = target_width;
    impl_->target_height = target_height;
    if (!dirty.isEmpty() && target_width > 0 && target_height > 0) {
        const int left = std::clamp(static_cast<int>(std::floor(dirty.x * scale)), 0, target_width);
        const int top = std::clamp(static_cast<int>(std::floor(dirty.y * scale)), 0, target_height);
        const int right =
            std::clamp(static_cast<int>(std::ceil(dirty.right() * scale)), left, target_width);
        const int bottom =
            std::clamp(static_cast<int>(std::ceil(dirty.bottom() * scale)), top, target_height);
        impl_->frame_dirty = Rect{static_cast<float>(left), static_cast<float>(top),
                                  static_cast<float>(right - left),
                                  static_cast<float>(bottom - top)};
    } else {
        impl_->frame_dirty = Rect{0.0f, 0.0f, static_cast<float>(target_width),
                                  static_cast<float>(target_height)};
    }
}

Painter::~Painter() {
    if (impl_ != nullptr) {
        impl_->flushD2DFrame();
    }
}

void Painter::save() {
    impl_->stack.push_back(Impl::SavedState{impl_->graphics->Save(), impl_->clip});
}

void Painter::restore() {
    if (impl_->stack.empty()) {
        return;
    }
    const Impl::SavedState saved = impl_->stack.back();
    impl_->stack.pop_back();
    impl_->graphics->Restore(saved.native_state);
    impl_->clip = saved.clip;
}

void Painter::translate(Point offset) {
    translate(offset.x, offset.y);
}

void Painter::translate(float dx, float dy) {
    // Prepend so translation happens in DIP space *before* the DPI scale:
    // GDI+ uses row vectors, so appending would translate in device pixels and
    // child widget positions would not scale on high-DPI monitors.
    impl_->graphics->TranslateTransform(dx, dy, Gdiplus::MatrixOrderPrepend);
}

void Painter::clipRect(Rect rect) {
    impl_->graphics->SetClip(detail::toRectF(rect), Gdiplus::CombineModeIntersect);
    impl_->clip = impl_->clip.intersected(rect);
}

Rect Painter::clipBounds() const {
    return impl_->clip;
}

float Painter::scale() const noexcept {
    return impl_->scale;
}

void Painter::fillRect(Rect rect, Color color) {
    if (rect.isEmpty() || color.a == 0) {
        return;
    }
    if (impl_->ensureD2DFrame() && impl_->updateD2DFrameState()) { (void)detail::D2DFrameRenderer::instance().fillRect(rect, color); return; }
    impl_->brush.SetColor(detail::toGdiColor(color));
    impl_->graphics->FillRectangle(&impl_->brush, detail::toRectF(rect));
}

void Painter::fillRoundedRect(Rect rect, float radius, Color color) {
    if (rect.isEmpty() || color.a == 0) {
        return;
    }
    if (impl_->ensureD2DFrame() && impl_->updateD2DFrameState()) { (void)detail::D2DFrameRenderer::instance().fillRoundedRect(rect,
                                                                           radius, color); return; }
    if (radius <= 0.0f) {
        fillRect(rect, color);
        return;
    }
    impl_->brush.SetColor(detail::toGdiColor(color));
    if (paintCachesEnabled()) {
        impl_->graphics->FillPath(&impl_->brush, &cachedRoundedRect(rect, radius));
    } else {
        Gdiplus::GraphicsPath path;
        appendRoundedRect(path, rect, radius);
        impl_->graphics->FillPath(&impl_->brush, &path);
    }
}

void Painter::fillLinearGradient(Rect rect, Color from, Color to, Orientation orientation, float radius) {
    if (rect.isEmpty()) {
        return;
    }
    if (impl_->ensureD2DFrame() && impl_->updateD2DFrameState() &&
        detail::D2DFrameRenderer::instance().fillLinearGradient(rect, from, to, orientation, radius)) {
        return;
    }
    impl_->flushD2DFrame();
    const auto mode = orientation == Orientation::Vertical ? Gdiplus::LinearGradientModeVertical
                                                           : Gdiplus::LinearGradientModeHorizontal;
    Gdiplus::LinearGradientBrush brush(detail::toRectF(rect), detail::toGdiColor(from), detail::toGdiColor(to), mode);
    if (radius <= 0.0f) {
        impl_->graphics->FillRectangle(&brush, detail::toRectF(rect));
        return;
    }
    if (paintCachesEnabled()) {
        impl_->graphics->FillPath(&brush, &cachedRoundedRect(rect, radius));
    } else {
        Gdiplus::GraphicsPath path;
        appendRoundedRect(path, rect, radius);
        impl_->graphics->FillPath(&brush, &path);
    }
}

void Painter::drawRect(Rect rect, Color color, float width) {
    if (rect.isEmpty() || color.a == 0) {
        return;
    }
    if (impl_->ensureD2DFrame() && impl_->updateD2DFrameState()) { (void)detail::D2DFrameRenderer::instance().drawRect(rect, color,
                                                                    width); return; }
    impl_->pen.SetColor(detail::toGdiColor(color));
    impl_->pen.SetWidth(std::max(width, 0.01f));
    impl_->graphics->DrawRectangle(&impl_->pen, detail::toRectF(rect));
}

void Painter::drawRoundedRect(Rect rect, float radius, Color color, float width) {
    if (rect.isEmpty() || color.a == 0) {
        return;
    }
    if (impl_->ensureD2DFrame() && impl_->updateD2DFrameState()) { (void)detail::D2DFrameRenderer::instance().drawRoundedRect(rect,
                                                                           radius, color, width); return; }
    impl_->pen.SetColor(detail::toGdiColor(color));
    impl_->pen.SetWidth(std::max(width, 0.01f));
    if (paintCachesEnabled()) {
        impl_->graphics->DrawPath(&impl_->pen, &cachedRoundedRect(rect, radius));
    } else {
        Gdiplus::GraphicsPath path;
        appendRoundedRect(path, rect, radius);
        impl_->graphics->DrawPath(&impl_->pen, &path);
    }
}

void Painter::drawLine(Point from, Point to, Color color, float width) {
    if (color.a == 0) {
        return;
    }
    if (impl_->ensureD2DFrame() && impl_->updateD2DFrameState()) { (void)detail::D2DFrameRenderer::instance().drawLine(from, to,
                                                                    color, width); return; }
    impl_->pen.SetColor(detail::toGdiColor(color));
    impl_->pen.SetWidth(std::max(width, 0.01f));
    impl_->graphics->DrawLine(&impl_->pen, detail::toPointF(from), detail::toPointF(to));
}

void Painter::fillCircle(Point center, float radius, Color color) {
    if (radius <= 0.0f || color.a == 0) {
        return;
    }
    if (impl_->ensureD2DFrame() && impl_->updateD2DFrameState()) {
        const Rect rect{center.x - radius, center.y - radius, radius * 2.0f, radius * 2.0f};
        (void)detail::D2DFrameRenderer::instance().fillEllipse(rect, color);
        return;
    }
    impl_->brush.SetColor(detail::toGdiColor(color));
    impl_->graphics->FillEllipse(&impl_->brush, center.x - radius, center.y - radius, radius * 2.0f, radius * 2.0f);
}

void Painter::fillEllipse(Rect rect, Color color) {
    if (rect.isEmpty() || color.a == 0) {
        return;
    }
    if (impl_->ensureD2DFrame() && impl_->updateD2DFrameState()) { (void)detail::D2DFrameRenderer::instance().fillEllipse(rect, color); return; }
    impl_->brush.SetColor(detail::toGdiColor(color));
    impl_->graphics->FillEllipse(&impl_->brush, detail::toRectF(rect));
}

void Painter::drawEllipse(Rect rect, Color color, float width) {
    if (rect.isEmpty() || color.a == 0) {
        return;
    }
    if (impl_->ensureD2DFrame() && impl_->updateD2DFrameState()) { (void)detail::D2DFrameRenderer::instance().drawEllipse(rect, color,
                                                                       width); return; }
    impl_->pen.SetColor(detail::toGdiColor(color));
    impl_->pen.SetWidth(std::max(width, 0.01f));
    impl_->graphics->DrawEllipse(&impl_->pen, detail::toRectF(rect));
}

void Painter::fillPath(const Path& path, Color color) {
    if (color.a == 0) {
        return;
    }
    if (impl_->ensureD2DFrame() && impl_->updateD2DFrameState()) {
        std::vector<Point> points;
        std::vector<std::uint8_t> types;
        extractPathData(path.impl_->path, points, types);
        if (!points.empty() && detail::D2DFrameRenderer::instance().fillPath(points, types, color)) {
            return;
        }
        impl_->flushD2DFrame();
    }
    impl_->brush.SetColor(detail::toGdiColor(color));
    impl_->graphics->FillPath(&impl_->brush, &path.impl_->path);
}

void Painter::drawPath(const Path& path, Color color, float width) {
    if (color.a == 0) {
        return;
    }
    if (impl_->ensureD2DFrame() && impl_->updateD2DFrameState()) {
        std::vector<Point> points;
        std::vector<std::uint8_t> types;
        extractPathData(path.impl_->path, points, types);
        if (!points.empty() &&
            detail::D2DFrameRenderer::instance().drawPath(points, types, color, width)) {
            return;
        }
        impl_->flushD2DFrame();
    }
    impl_->pen.SetColor(detail::toGdiColor(color));
    impl_->pen.SetWidth(std::max(width, 0.01f));
    impl_->graphics->DrawPath(&impl_->pen, &path.impl_->path);
}

bool Painter::drawLayout(Point origin, const TextLayout& layout, Color color) {
    if (!layout.valid() || !impl_->graphics) return false;
    impl_->flushD2DFrame();
    Gdiplus::Matrix matrix;
    if (impl_->graphics->GetTransform(&matrix) != Gdiplus::Ok) return false;
    std::array<float, 6> transform{};
    matrix.GetElements(transform.data());
    HDC dc = impl_->graphics->GetHDC();
    if (!dc) return false;
    const bool drawn = detail::TextEngine::instance().drawLayout(
        dc, transform, impl_->clip, origin, layout.native(), color, layout.styles());
    impl_->graphics->ReleaseHDC(dc);
    return drawn;
}

void Painter::drawText(Rect bounds, std::string_view text, const Font& font, Color color, TextAlignment alignment,
                       bool wrap, bool ellipsis) {
    if (bounds.isEmpty() || text.empty() || color.a == 0) {
        return;
    }
    const bool right_to_left = alignment.direction == TextDirection::RightToLeft;
    if (right_to_left) {
        // RTL text uses the GDI+ fallback below; flush any pending D2D frame so
        // it cannot be composited over the text afterwards.
        impl_->flushD2DFrame();
    }
    if (!right_to_left && impl_->ensureD2DFrame() && impl_->updateD2DFrameState()) {
        if (detail::D2DFrameRenderer::instance().drawText(bounds, text, font, color, alignment, wrap,
                                                           ellipsis)) {
            return;
        }
        impl_->flushD2DFrame();
    }
    if (!right_to_left && impl_->direct2d_text && detail::TextEngine::instance().available()) {
        Gdiplus::Matrix matrix;
        if (impl_->graphics->GetTransform(&matrix) == Gdiplus::Ok) {
            float elements[6]{};
            matrix.GetElements(elements);
            HDC dc = impl_->graphics->GetHDC();
            const bool drawn = detail::TextEngine::instance().draw(
                dc, std::array<float, 6>{elements[0], elements[1], elements[2], elements[3],
                                        elements[4], elements[5]},
                impl_->clip, bounds, text, font, color, alignment, wrap, ellipsis);
            impl_->graphics->ReleaseHDC(dc);
            if (drawn) {
                return;
            }
        }
    }
    // Cached raster path: only for translation/scale transforms, which is what
    // the widget paint walk produces. Rotation/skew falls back to DrawString.
    // A smaller bitmap would clip text laid out against the original bounds.
    const float width = std::ceil(bounds.width * impl_->scale);
    const float height = std::ceil(bounds.height * impl_->scale);
    const bool fits = width >= 1 && width <= 4096 && height >= 1 && height <= 4096;
    const int pixel_width = fits ? static_cast<int>(width) : 0;
    const int pixel_height = fits ? static_cast<int>(height) : 0;
    Gdiplus::Matrix transform;
    Gdiplus::PointF corner(bounds.x, bounds.y);
    bool cacheable = fits && !detail::EditableTextScope::active && paintCachesEnabled() && text.size() <= 1024 &&
                     static_cast<std::size_t>(pixel_width) * static_cast<std::size_t>(pixel_height) <=
                         8U * 1024U * 1024U &&
                     impl_->graphics->GetTransform(&transform) == Gdiplus::Ok;
    if (cacheable) {
        float elements[6]{};
        transform.GetElements(elements);
        cacheable = std::abs(elements[1]) < 0.001f && std::abs(elements[2]) < 0.001f &&
                    std::abs(elements[0] - impl_->scale) < 0.001f &&
                    std::abs(elements[3] - impl_->scale) < 0.001f;
        if (cacheable) {
            transform.TransformPoints(&corner, 1);
        }
    }
    const auto blit = [&](Gdiplus::Bitmap* raster) {
        const Gdiplus::GraphicsState state = impl_->graphics->Save();
        impl_->graphics->ResetTransform();
        impl_->graphics->SetInterpolationMode(Gdiplus::InterpolationModeNearestNeighbor);
        impl_->graphics->SetPixelOffsetMode(Gdiplus::PixelOffsetModeHighQuality);
        impl_->graphics->DrawImage(
            raster,
            Gdiplus::RectF(static_cast<float>(std::lround(corner.X)),
                           static_cast<float>(std::lround(corner.Y)),
                           static_cast<float>(pixel_width), static_cast<float>(pixel_height)));
        impl_->graphics->Restore(state);
    };
    std::string key;
    if (cacheable) {
        key = textRasterKey(text, font, color,
                            Gdiplus::RectF(0.0f, 0.0f, bounds.width, bounds.height),
                            pixel_width, pixel_height, impl_->scale, alignment, wrap, ellipsis);
        if (auto cached = lookupTextRaster(key)) {
            blit(cached.get());
            return;
        }
    }

    // UTF-16 conversion and native objects are only needed on misses or bypass.
    Gdiplus::Font* native = nativeFontOf(font);
    if (native == nullptr) {
        return;
    }
    const std::wstring& wide = toWideScratch(text);
    std::optional<Gdiplus::StringFormat> local_format;
    const Gdiplus::StringFormat* format = nullptr;
    if (paintCachesEnabled()) {
        format = &cachedTextFormat(alignment, wrap, ellipsis);
    } else {
        configureTextFormat(local_format.emplace(), alignment, wrap, ellipsis);
        format = &*local_format;
    }

    if (cacheable) {
        auto bitmap = std::make_shared<Gdiplus::Bitmap>(pixel_width, pixel_height, PixelFormat32bppARGB);
        if (bitmap->GetLastStatus() == Gdiplus::Ok) {
            Gdiplus::Graphics cache_graphics(bitmap.get());
            cache_graphics.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
            cache_graphics.SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAliasGridFit);
            cache_graphics.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHighQuality);
            cache_graphics.SetCompositingMode(Gdiplus::CompositingModeSourceOver);
            cache_graphics.ScaleTransform(impl_->scale, impl_->scale);
            Gdiplus::SolidBrush brush(detail::toGdiColor(color));
            cache_graphics.DrawString(wide.c_str(), static_cast<INT>(wide.size()), native,
                                      Gdiplus::RectF(0.0f, 0.0f, bounds.width, bounds.height),
                                      format, &brush);
            storeTextRaster(key, bitmap,
                            static_cast<std::size_t>(pixel_width) *
                                static_cast<std::size_t>(pixel_height) * 4U);
            blit(bitmap.get());
            return;
        }
    }

    impl_->brush.SetColor(detail::toGdiColor(color));
    impl_->graphics->DrawString(wide.c_str(), static_cast<INT>(wide.size()), native, detail::toRectF(bounds), format,
                                &impl_->brush);
}

Size Painter::measureText(std::string_view text, const Font& font, std::optional<float> max_width) const {
    return aurora::measureText(text, font, max_width);
}

float Painter::lineHeight(const Font& font) const {
    return aurora::textLineHeight(font);
}

void Painter::drawImage(Rect bounds, const Image& image, bool smooth) {
    if (bounds.isEmpty() || image.isNull()) {
        return;
    }
    Gdiplus::Bitmap* bitmap = image.data_->bitmap.get();
    if (impl_->ensureD2DFrame() && impl_->updateD2DFrameState()) {
        Gdiplus::Rect lock_rect(0, 0, bitmap->GetWidth(), bitmap->GetHeight());
        Gdiplus::BitmapData data{};
        if (bitmap->LockBits(&lock_rect, Gdiplus::ImageLockModeRead, PixelFormat32bppPARGB,
                             &data) == Gdiplus::Ok) {
            const bool drawn = detail::D2DFrameRenderer::instance().drawImage(
                bounds, static_cast<int>(data.Width), static_cast<int>(data.Height), data.Scan0,
                static_cast<int>(data.Stride), smooth);
            bitmap->UnlockBits(&data);
            if (drawn) {
                return;
            }
        }
        impl_->flushD2DFrame();
    }
    impl_->graphics->SetInterpolationMode(smooth ? Gdiplus::InterpolationModeHighQualityBicubic
                                                 : Gdiplus::InterpolationModeNearestNeighbor);
    impl_->graphics->DrawImage(bitmap, detail::toRectF(bounds));
}

void Painter::drawImage(Rect bounds, const Image& image, float opacity, bool smooth) {
    if (bounds.isEmpty() || image.isNull() || opacity <= 0.0f) {
        return;
    }
    if (opacity >= 1.0f) {
        drawImage(bounds, image, smooth);
        return;
    }
    Gdiplus::Bitmap* bitmap = image.data_->bitmap.get();
    Gdiplus::ImageAttributes attributes;
    Gdiplus::ColorMatrix matrix{};
    matrix.m[0][0] = 1.0f;
    matrix.m[1][1] = 1.0f;
    matrix.m[2][2] = 1.0f;
    matrix.m[3][3] = std::clamp(opacity, 0.0f, 1.0f);
    matrix.m[4][4] = 1.0f;
    attributes.SetColorMatrix(&matrix, Gdiplus::ColorMatrixFlagsDefault,
                              Gdiplus::ColorAdjustTypeBitmap);
    impl_->graphics->SetInterpolationMode(smooth ? Gdiplus::InterpolationModeHighQualityBicubic
                                                 : Gdiplus::InterpolationModeNearestNeighbor);
    impl_->graphics->DrawImage(bitmap, detail::toRectF(bounds), 0.0f, 0.0f,
                               static_cast<float>(bitmap->GetWidth()),
                               static_cast<float>(bitmap->GetHeight()), Gdiplus::UnitPixel,
                               &attributes);
}

void Painter::drawImage(Rect bounds, const Image& image, Rect source, bool smooth) {
    if (bounds.isEmpty() || source.isEmpty() || image.isNull()) {
        return;
    }
    Gdiplus::Bitmap* bitmap = image.data_->bitmap.get();
    if (impl_->ensureD2DFrame() && impl_->updateD2DFrameState()) {
        Gdiplus::Rect lock_rect(static_cast<INT>(source.x), static_cast<INT>(source.y),
                                static_cast<INT>(source.width), static_cast<INT>(source.height));
        Gdiplus::BitmapData data{};
        if (bitmap->LockBits(&lock_rect, Gdiplus::ImageLockModeRead, PixelFormat32bppPARGB,
                             &data) == Gdiplus::Ok) {
            const bool drawn = detail::D2DFrameRenderer::instance().drawImage(
                bounds, static_cast<int>(data.Width), static_cast<int>(data.Height), data.Scan0,
                static_cast<int>(data.Stride), smooth);
            bitmap->UnlockBits(&data);
            if (drawn) {
                return;
            }
        }
        impl_->flushD2DFrame();
    }
    impl_->graphics->SetInterpolationMode(smooth ? Gdiplus::InterpolationModeHighQualityBicubic
                                                 : Gdiplus::InterpolationModeNearestNeighbor);
    impl_->graphics->DrawImage(bitmap, detail::toRectF(bounds), source.x, source.y, source.width,
                               source.height, Gdiplus::UnitPixel);
}

}  // namespace aurora
