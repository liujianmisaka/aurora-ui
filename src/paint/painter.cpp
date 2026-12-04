#include "aurora/paint/painter.hpp"

#include <algorithm>
#include <cmath>
#include <utility>
#include <vector>

#include "detail/gdi_resources.hpp"

namespace aurora {

namespace {

constexpr float kClipInfinity = 1.0e7f;

void appendRoundedRect(Gdiplus::GraphicsPath& path, Rect rect, float radius) {
    const float max_radius = std::max(0.0f, std::min(rect.width, rect.height) * 0.5f);
    radius = std::max(0.0f, std::min(radius, max_radius));
    if (radius <= 0.0f) {
        path.AddRectangle(detail::toRectF(rect));
        return;
    }
    const float diameter = radius * 2.0f;
    path.AddArc(rect.x, rect.y, diameter, diameter, 180.0f, 90.0f);
    path.AddArc(rect.x + rect.width - diameter, rect.y, diameter, diameter, 270.0f, 90.0f);
    path.AddArc(rect.x + rect.width - diameter, rect.y + rect.height - diameter, diameter, diameter, 0.0f, 90.0f);
    path.AddArc(rect.x, rect.y + rect.height - diameter, diameter, diameter, 90.0f, 90.0f);
    path.CloseFigure();
}

[[nodiscard]] Gdiplus::Font* nativeFontOf(const Font& font) {
    return static_cast<Gdiplus::Font*>(font.nativeFontHandle());
}

[[nodiscard]] Gdiplus::StringAlignment horizontalAlignment(TextHAlign alignment) {
    switch (alignment) {
        case TextHAlign::Left:
            return Gdiplus::StringAlignmentNear;
        case TextHAlign::Center:
            return Gdiplus::StringAlignmentCenter;
        case TextHAlign::Right:
            return Gdiplus::StringAlignmentFar;
    }
    return Gdiplus::StringAlignmentNear;
}

[[nodiscard]] Gdiplus::StringAlignment verticalAlignment(TextVAlign alignment) {
    switch (alignment) {
        case TextVAlign::Top:
            return Gdiplus::StringAlignmentNear;
        case TextVAlign::Middle:
            return Gdiplus::StringAlignmentCenter;
        case TextVAlign::Bottom:
            return Gdiplus::StringAlignmentFar;
    }
    return Gdiplus::StringAlignmentCenter;
}

[[nodiscard]] std::unique_ptr<Gdiplus::SolidBrush> solidBrush(Color color) {
    return std::make_unique<Gdiplus::SolidBrush>(detail::toGdiColor(color));
}

[[nodiscard]] std::unique_ptr<Gdiplus::Pen> makePen(Color color, float width) {
    auto pen = std::make_unique<Gdiplus::Pen>(detail::toGdiColor(color), std::max(width, 0.01f));
    pen->SetLineJoin(Gdiplus::LineJoinRound);
    return pen;
}

// Measurement does not depend on the target Graphics transform (GDI+ ignores
// world transforms in MeasureString), so one process-wide scratch surface is
// enough. Leaked intentionally: it must outlive GdiplusShutdown.
[[nodiscard]] Gdiplus::Graphics* measurementGraphics() {
    static Gdiplus::Graphics* graphics = [] {
        auto* bitmap = new Gdiplus::Bitmap(2, 2, PixelFormat32bppPARGB);
        auto* gdi_graphics = new Gdiplus::Graphics(bitmap);
        gdi_graphics->SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAliasGridFit);
        return gdi_graphics;
    }();
    return graphics;
}

}  // namespace

Size measureText(std::string_view text, const Font& font, std::optional<float> max_width) {
    Gdiplus::Font* native = static_cast<Gdiplus::Font*>(font.nativeFontHandle());
    if (native == nullptr) {
        return {};
    }
    if (text.empty()) {
        return {0.0f, textLineHeight(font)};
    }
    const std::wstring wide = detail::toWide(text);
    Gdiplus::StringFormat format;
    format.SetHotkeyPrefix(Gdiplus::HotkeyPrefixNone);
    Gdiplus::RectF box;
    if (max_width.has_value()) {
        format.SetTrimming(Gdiplus::StringTrimmingNone);
        const Gdiplus::RectF layout(0.0f, 0.0f, std::max(*max_width, 1.0f), 1.0e7f);
        measurementGraphics()->MeasureString(wide.c_str(), static_cast<INT>(wide.size()), native, layout, &format,
                                             &box);
    } else {
        format.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap | Gdiplus::StringFormatFlagsNoClip);
        measurementGraphics()->MeasureString(wide.c_str(), static_cast<INT>(wide.size()), native,
                                             Gdiplus::PointF(0.0f, 0.0f), &format, &box);
    }
    return {box.Width, box.Height};
}

float textLineHeight(const Font& font) {
    return measureText("Ag", font).height;
}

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

    Gdiplus::Graphics* graphics = nullptr;
    float scale = 1.0f;
    Rect clip{-kClipInfinity, -kClipInfinity, kClipInfinity * 2.0f, kClipInfinity * 2.0f};
    std::vector<SavedState> stack;
};

Painter::Painter(void* native_graphics, float scale)
    : impl_(std::make_unique<Impl>()) {
    impl_->graphics = static_cast<Gdiplus::Graphics*>(native_graphics);
    impl_->scale = scale;
}

Painter::~Painter() = default;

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
    const auto brush = solidBrush(color);
    impl_->graphics->FillRectangle(brush.get(), detail::toRectF(rect));
}

void Painter::fillRoundedRect(Rect rect, float radius, Color color) {
    if (rect.isEmpty() || color.a == 0) {
        return;
    }
    if (radius <= 0.0f) {
        fillRect(rect, color);
        return;
    }
    Gdiplus::GraphicsPath path;
    appendRoundedRect(path, rect, radius);
    const auto brush = solidBrush(color);
    impl_->graphics->FillPath(brush.get(), &path);
}

void Painter::fillLinearGradient(Rect rect, Color from, Color to, Orientation orientation, float radius) {
    if (rect.isEmpty()) {
        return;
    }
    const auto mode = orientation == Orientation::Vertical ? Gdiplus::LinearGradientModeVertical
                                                           : Gdiplus::LinearGradientModeHorizontal;
    Gdiplus::LinearGradientBrush brush(detail::toRectF(rect), detail::toGdiColor(from), detail::toGdiColor(to), mode);
    if (radius <= 0.0f) {
        impl_->graphics->FillRectangle(&brush, detail::toRectF(rect));
        return;
    }
    Gdiplus::GraphicsPath path;
    appendRoundedRect(path, rect, radius);
    impl_->graphics->FillPath(&brush, &path);
}

void Painter::drawRect(Rect rect, Color color, float width) {
    if (rect.isEmpty() || color.a == 0) {
        return;
    }
    const auto pen = makePen(color, width);
    impl_->graphics->DrawRectangle(pen.get(), detail::toRectF(rect));
}

void Painter::drawRoundedRect(Rect rect, float radius, Color color, float width) {
    if (rect.isEmpty() || color.a == 0) {
        return;
    }
    Gdiplus::GraphicsPath path;
    appendRoundedRect(path, rect, radius);
    const auto pen = makePen(color, width);
    impl_->graphics->DrawPath(pen.get(), &path);
}

void Painter::drawLine(Point from, Point to, Color color, float width) {
    if (color.a == 0) {
        return;
    }
    const auto pen = makePen(color, width);
    impl_->graphics->DrawLine(pen.get(), detail::toPointF(from), detail::toPointF(to));
}

void Painter::fillCircle(Point center, float radius, Color color) {
    if (radius <= 0.0f || color.a == 0) {
        return;
    }
    const auto brush = solidBrush(color);
    impl_->graphics->FillEllipse(brush.get(), center.x - radius, center.y - radius, radius * 2.0f, radius * 2.0f);
}

void Painter::fillEllipse(Rect rect, Color color) {
    if (rect.isEmpty() || color.a == 0) {
        return;
    }
    const auto brush = solidBrush(color);
    impl_->graphics->FillEllipse(brush.get(), detail::toRectF(rect));
}

void Painter::drawEllipse(Rect rect, Color color, float width) {
    if (rect.isEmpty() || color.a == 0) {
        return;
    }
    const auto pen = makePen(color, width);
    impl_->graphics->DrawEllipse(pen.get(), detail::toRectF(rect));
}

void Painter::fillPath(const Path& path, Color color) {
    if (color.a == 0) {
        return;
    }
    const auto brush = solidBrush(color);
    impl_->graphics->FillPath(brush.get(), &path.impl_->path);
}

void Painter::drawPath(const Path& path, Color color, float width) {
    if (color.a == 0) {
        return;
    }
    const auto pen = makePen(color, width);
    impl_->graphics->DrawPath(pen.get(), &path.impl_->path);
}

void Painter::drawText(Rect bounds, std::string_view text, const Font& font, Color color, TextAlignment alignment,
                       bool wrap, bool ellipsis) {
    if (bounds.isEmpty() || text.empty() || color.a == 0) {
        return;
    }
    Gdiplus::Font* native = nativeFontOf(font);
    if (native == nullptr) {
        return;
    }
    const std::wstring wide = detail::toWide(text);
    Gdiplus::StringFormat format;
    format.SetAlignment(horizontalAlignment(alignment.horizontal));
    format.SetLineAlignment(verticalAlignment(alignment.vertical));
    format.SetHotkeyPrefix(Gdiplus::HotkeyPrefixNone);
    if (!wrap) {
        format.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
        format.SetTrimming(ellipsis ? Gdiplus::StringTrimmingEllipsisCharacter : Gdiplus::StringTrimmingNone);
    } else {
        format.SetTrimming(Gdiplus::StringTrimmingNone);
    }
    const auto brush = solidBrush(color);
    impl_->graphics->DrawString(wide.c_str(), static_cast<INT>(wide.size()), native, detail::toRectF(bounds), &format,
                                brush.get());
}

Size Painter::measureText(std::string_view text, const Font& font, std::optional<float> max_width) const {
    Gdiplus::Font* native = nativeFontOf(font);
    if (native == nullptr) {
        return {};
    }
    if (text.empty()) {
        return {0.0f, lineHeight(font)};
    }
    const std::wstring wide = detail::toWide(text);
    Gdiplus::StringFormat format;
    format.SetHotkeyPrefix(Gdiplus::HotkeyPrefixNone);
    Gdiplus::RectF box;
    if (max_width.has_value()) {
        format.SetTrimming(Gdiplus::StringTrimmingNone);
        const Gdiplus::RectF layout(0.0f, 0.0f, std::max(*max_width, 1.0f), 1.0e7f);
        impl_->graphics->MeasureString(wide.c_str(), static_cast<INT>(wide.size()), native, layout, &format, &box);
    } else {
        format.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap | Gdiplus::StringFormatFlagsNoClip);
        impl_->graphics->MeasureString(wide.c_str(), static_cast<INT>(wide.size()), native, Gdiplus::PointF(0.0f, 0.0f),
                                       &format, &box);
    }
    return {box.Width, box.Height};
}

float Painter::lineHeight(const Font& font) const {
    const Size measured = measureText("Ag", font);
    return measured.height;
}

void Painter::drawImage(Rect bounds, const Image& image, bool smooth) {
    if (bounds.isEmpty() || image.isNull()) {
        return;
    }
    Gdiplus::Bitmap* bitmap = image.data_->bitmap.get();
    impl_->graphics->SetInterpolationMode(smooth ? Gdiplus::InterpolationModeHighQualityBicubic
                                                 : Gdiplus::InterpolationModeNearestNeighbor);
    impl_->graphics->DrawImage(bitmap, detail::toRectF(bounds));
}

void Painter::drawImage(Rect bounds, const Image& image, Rect source, bool smooth) {
    if (bounds.isEmpty() || source.isEmpty() || image.isNull()) {
        return;
    }
    Gdiplus::Bitmap* bitmap = image.data_->bitmap.get();
    impl_->graphics->SetInterpolationMode(smooth ? Gdiplus::InterpolationModeHighQualityBicubic
                                                 : Gdiplus::InterpolationModeNearestNeighbor);
    impl_->graphics->DrawImage(bitmap, detail::toRectF(bounds), source.x, source.y, source.width, source.height,
                               Gdiplus::UnitPixel);
}

}  // namespace aurora

