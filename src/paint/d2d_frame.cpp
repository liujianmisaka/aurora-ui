// Aurora module implementation unit: batched Direct2D frame renderer.
//
// Painter batches Direct2D primitives into a WIC bitmap render target sized to
// the actual backbuffer, then composites once to the GDI+ HDC. This avoids the
// per-primitive BindDC/BeginDraw/EndDraw cost of the earlier opt-in path and
// keeps GDI+ as the default/fallback for gradients, paths and images.
module;

#include <windows.h>
#include <objidl.h>
#include <gdiplus.h>
#include <d2d1.h>
#include <d2d1helper.h>
#include <dwrite.h>
#include <wincodec.h>
#include <cstring>

module aurora.ui;

import std;
import :gpu_frame;

namespace aurora::detail {

namespace {

[[nodiscard]] std::string fontKey(const Font& font) {
    return font.family() + "|" + std::to_string(font.size()) + "|" +
           std::to_string(static_cast<int>(font.weight())) + "|" + (font.italic() ? "1" : "0");
}

[[nodiscard]] DWRITE_FONT_WEIGHT toDWriteWeight(FontWeight weight) {
    switch (weight) {
        case FontWeight::Thin:
            return DWRITE_FONT_WEIGHT_THIN;
        case FontWeight::Light:
            return DWRITE_FONT_WEIGHT_LIGHT;
        case FontWeight::Normal:
            return DWRITE_FONT_WEIGHT_NORMAL;
        case FontWeight::SemiBold:
            return DWRITE_FONT_WEIGHT_SEMI_BOLD;
        case FontWeight::Bold:
            return DWRITE_FONT_WEIGHT_BOLD;
        case FontWeight::Black:
            return DWRITE_FONT_WEIGHT_BLACK;
    }
    return DWRITE_FONT_WEIGHT_NORMAL;
}

}  // namespace

struct D2DFrameRenderer::Impl {
    struct Surface {
        IWICBitmap* bitmap = nullptr;
        ID2D1RenderTarget* target = nullptr;
        ID2D1SolidColorBrush* brush = nullptr;
        HDC dib_dc = nullptr;
        HBITMAP dib = nullptr;
        void* dib_bits = nullptr;
        HGDIOBJ old_bitmap = nullptr;
        int width = 0;
        int height = 0;
    };

    ID2D1Factory* d2d_factory = nullptr;
    IDWriteFactory* write_factory = nullptr;
    IWICImagingFactory* wic_factory = nullptr;
    IDWriteInlineObject* ellipsis = nullptr;
    std::array<Surface, 2> surfaces;
    int surface_index = 1;  // begin() toggles before first use
    bool active = false;
    bool clip_pushed = false;
    std::unordered_map<std::string, IDWriteTextFormat*> formats;
    std::unordered_map<std::string, IDWriteTextLayout*> layouts;

    ~Impl() {
        if (active && surface().target != nullptr) {
            (void)surface().target->EndDraw();
            active = false;
        }
        for (Surface& item : surfaces) {
            if (item.target != nullptr) {
                item.target->Release();
            }
            if (item.brush != nullptr) {
                item.brush->Release();
            }
            if (item.bitmap != nullptr) {
                item.bitmap->Release();
            }
            if (item.dib_dc != nullptr) {
                if (item.old_bitmap != nullptr) {
                    ::SelectObject(item.dib_dc, item.old_bitmap);
                }
                ::DeleteDC(item.dib_dc);
            }
            if (item.dib != nullptr) {
                ::DeleteObject(item.dib);
            }
        }
        for (auto& [key, layout] : layouts) {
            (void)key;
            if (layout != nullptr) {
                layout->Release();
            }
        }
        for (auto& [key, format] : formats) {
            (void)key;
            if (format != nullptr) {
                format->Release();
            }
        }
        if (ellipsis != nullptr) {
            ellipsis->Release();
        }
        if (d2d_factory != nullptr) {
            d2d_factory->Release();
        }
        if (write_factory != nullptr) {
            write_factory->Release();
        }
        if (wic_factory != nullptr) {
            wic_factory->Release();
        }
    }

    [[nodiscard]] Surface& surface() { return surfaces[static_cast<std::size_t>(surface_index)]; }
};

namespace {
D2DFrameRenderer* g_frame_renderer = nullptr;
}

D2DFrameRenderer& D2DFrameRenderer::instance() {
    if (g_frame_renderer == nullptr) {
        g_frame_renderer = new D2DFrameRenderer();
    }
    return *g_frame_renderer;
}

void D2DFrameRenderer::shutdown() {
    delete g_frame_renderer;
    g_frame_renderer = nullptr;
}

D2DFrameRenderer::D2DFrameRenderer() : impl_(std::make_unique<Impl>()) {
    if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, &impl_->d2d_factory))) {
        impl_->d2d_factory = nullptr;
    }
    if (FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                                   reinterpret_cast<IUnknown**>(&impl_->write_factory)))) {
        impl_->write_factory = nullptr;
    }
    if (FAILED(::CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                                  IID_PPV_ARGS(&impl_->wic_factory)))) {
        impl_->wic_factory = nullptr;
    }
    if (impl_->write_factory != nullptr) {
        IDWriteTextFormat* format = nullptr;
        impl_->write_factory->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_NORMAL,
                                                DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL,
                                                14.0f, L"", &format);
        if (format != nullptr) {
            impl_->write_factory->CreateEllipsisTrimmingSign(format, &impl_->ellipsis);
            format->Release();
        }
    }
}

bool D2DFrameRenderer::begin(int width, int height) {
    if (impl_->active || impl_->d2d_factory == nullptr || impl_->wic_factory == nullptr ||
        width <= 0 || height <= 0) {
        return false;
    }
    if (impl_->surface().target == nullptr || impl_->surface().width != width || impl_->surface().height != height) {
        if (impl_->surface().target != nullptr) {
            impl_->surface().target->Release();
            impl_->surface().target = nullptr;
        }
        if (impl_->surface().bitmap != nullptr) {
            impl_->surface().bitmap->Release();
            impl_->surface().bitmap = nullptr;
        }
        if (impl_->surface().dib_dc != nullptr) {
            if (impl_->surface().old_bitmap != nullptr) {
                ::SelectObject(impl_->surface().dib_dc, impl_->surface().old_bitmap);
                impl_->surface().old_bitmap = nullptr;
            }
            ::DeleteDC(impl_->surface().dib_dc);
            impl_->surface().dib_dc = nullptr;
        }
        if (impl_->surface().dib != nullptr) {
            ::DeleteObject(impl_->surface().dib);
            impl_->surface().dib = nullptr;
            impl_->surface().dib_bits = nullptr;
        }
        if (FAILED(impl_->wic_factory->CreateBitmap(
                static_cast<UINT>(width), static_cast<UINT>(height), GUID_WICPixelFormat32bppPBGRA,
                WICBitmapCacheOnLoad, &impl_->surface().bitmap))) {
            return false;
        }
        const D2D1_RENDER_TARGET_PROPERTIES properties = D2D1::RenderTargetProperties(
            D2D1_RENDER_TARGET_TYPE_DEFAULT,
            D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED), 96.0f,
            96.0f);
        if (FAILED(impl_->d2d_factory->CreateWicBitmapRenderTarget(impl_->surface().bitmap, properties,
                                                                    &impl_->surface().target))) {
            return false;
        }
        impl_->surface().target->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
        if (impl_->surface().brush != nullptr) {
            impl_->surface().brush->Release();
            impl_->surface().brush = nullptr;
        }
        if (FAILED(impl_->surface().target->CreateSolidColorBrush(
                D2D1::ColorF(D2D1::ColorF::Black), &impl_->surface().brush))) {
            return false;
        }
        BITMAPINFO info{};
        info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        info.bmiHeader.biWidth = width;
        info.bmiHeader.biHeight = -height;
        info.bmiHeader.biPlanes = 1;
        info.bmiHeader.biBitCount = 32;
        info.bmiHeader.biCompression = BI_RGB;
        impl_->surface().dib = ::CreateDIBSection(nullptr, &info, DIB_RGB_COLORS, &impl_->surface().dib_bits, nullptr, 0);
        impl_->surface().dib_dc = ::CreateCompatibleDC(nullptr);
        if (impl_->surface().dib == nullptr || impl_->surface().dib_dc == nullptr) {
            return false;
        }
        impl_->surface().old_bitmap = ::SelectObject(impl_->surface().dib_dc, impl_->surface().dib);
        impl_->surface().width = width;
        impl_->surface().height = height;
    }
    impl_->surface().target->BeginDraw();
    impl_->surface().target->Clear(D2D1::ColorF(0.0f, 0.0f, 0.0f, 0.0f));
    impl_->active = true;
    impl_->clip_pushed = false;
    return true;
}

bool D2DFrameRenderer::setState(std::array<float, 6> transform, Rect clip) {
    if (!impl_->active) {
        return false;
    }
    const D2D1_MATRIX_3X2_F d2d_transform{transform[0], transform[1], transform[2],
                                          transform[3], transform[4], transform[5]};
    impl_->surface().target->SetTransform(&d2d_transform);
    if (impl_->clip_pushed) {
        impl_->surface().target->PopAxisAlignedClip();
    }
    impl_->surface().target->PushAxisAlignedClip(
        D2D1::RectF(clip.x, clip.y, clip.right(), clip.bottom()), D2D1_ANTIALIAS_MODE_ALIASED);
    impl_->clip_pushed = true;
    return true;
}

bool D2DFrameRenderer::end(void* native_dc, Rect dirty) {
    if (!impl_->active || native_dc == nullptr) {
        return false;
    }
    if (impl_->clip_pushed) {
        impl_->surface().target->PopAxisAlignedClip();
        impl_->clip_pushed = false;
    }
    impl_->active = false;
    if (FAILED(impl_->surface().target->EndDraw())) {
        return false;
    }
    IWICBitmapLock* lock = nullptr;
    if (FAILED(impl_->surface().bitmap->Lock(nullptr, WICBitmapLockRead, &lock)) || lock == nullptr) {
        return false;
    }
    UINT width = 0;
    UINT height = 0;
    UINT stride = 0;
    UINT buffer_size = 0;
    BYTE* pixels = nullptr;
    lock->GetSize(&width, &height);
    lock->GetStride(&stride);
    lock->GetDataPointer(&buffer_size, &pixels);
    (void)buffer_size;

    int left = static_cast<int>(std::floor(dirty.x));
    int top = static_cast<int>(std::floor(dirty.y));
    int right = static_cast<int>(std::ceil(dirty.right()));
    int bottom = static_cast<int>(std::ceil(dirty.bottom()));
    left = std::clamp(left, 0, static_cast<int>(width));
    top = std::clamp(top, 0, static_cast<int>(height));
    right = std::clamp(right, left, static_cast<int>(width));
    bottom = std::clamp(bottom, top, static_cast<int>(height));
    const UINT dirty_width = static_cast<UINT>(right - left);
    const UINT dirty_height = static_cast<UINT>(bottom - top);
    if (dirty_width == 0 || dirty_height == 0) {
        lock->Release();
        return false;
    }

    auto* destination = static_cast<BYTE*>(impl_->surface().dib_bits);
    const UINT destination_stride = width * 4U;
    const UINT source_x_bytes = static_cast<UINT>(left) * 4U;
    const UINT copy_bytes = dirty_width * 4U;
    for (UINT row = 0; row < dirty_height; ++row) {
        std::memcpy(destination + static_cast<std::size_t>(top + row) * destination_stride +
                        source_x_bytes,
                    pixels + static_cast<std::size_t>(top + row) * stride + source_x_bytes,
                    copy_bytes);
    }
    lock->Release();
    BLENDFUNCTION blend{};
    blend.BlendOp = AC_SRC_OVER;
    blend.SourceConstantAlpha = 255;
    blend.AlphaFormat = AC_SRC_ALPHA;
    const BOOL blended = ::AlphaBlend(static_cast<HDC>(native_dc), left, top,
                                      static_cast<int>(dirty_width),
                                      static_cast<int>(dirty_height), impl_->surface().dib_dc, left, top,
                                      static_cast<int>(dirty_width),
                                      static_cast<int>(dirty_height), blend);
    return blended != FALSE;
}

bool D2DFrameRenderer::fillRect(Rect rect, Color color) {
    if (!impl_->active) {
        return false;
    }
    impl_->surface().brush->SetColor(D2D1::ColorF(color.r / 255.0f, color.g / 255.0f, color.b / 255.0f,
                                         color.a / 255.0f));
    impl_->surface().target->FillRectangle(D2D1::RectF(rect.x, rect.y, rect.right(), rect.bottom()),
                                 impl_->surface().brush);
    return true;
}

bool D2DFrameRenderer::drawRect(Rect rect, Color color, float width) {
    if (!impl_->active) {
        return false;
    }
    impl_->surface().brush->SetColor(D2D1::ColorF(color.r / 255.0f, color.g / 255.0f, color.b / 255.0f,
                                         color.a / 255.0f));
    impl_->surface().target->DrawRectangle(D2D1::RectF(rect.x, rect.y, rect.right(), rect.bottom()),
                                 impl_->surface().brush, std::max(width, 0.01f));
    return true;
}

bool D2DFrameRenderer::fillRoundedRect(Rect rect, float radius, Color color) {
    if (!impl_->active) {
        return false;
    }
    const float r = std::max(0.0f, std::min(radius, std::min(rect.width, rect.height) * 0.5f));
    impl_->surface().brush->SetColor(D2D1::ColorF(color.r / 255.0f, color.g / 255.0f, color.b / 255.0f,
                                         color.a / 255.0f));
    impl_->surface().target->FillRoundedRectangle(
        D2D1::RoundedRect(D2D1::RectF(rect.x, rect.y, rect.right(), rect.bottom()), r, r),
        impl_->surface().brush);
    return true;
}

bool D2DFrameRenderer::drawRoundedRect(Rect rect, float radius, Color color, float width) {
    if (!impl_->active) {
        return false;
    }
    const float r = std::max(0.0f, std::min(radius, std::min(rect.width, rect.height) * 0.5f));
    impl_->surface().brush->SetColor(D2D1::ColorF(color.r / 255.0f, color.g / 255.0f, color.b / 255.0f,
                                         color.a / 255.0f));
    impl_->surface().target->DrawRoundedRectangle(
        D2D1::RoundedRect(D2D1::RectF(rect.x, rect.y, rect.right(), rect.bottom()), r, r),
        impl_->surface().brush, std::max(width, 0.01f));
    return true;
}

bool D2DFrameRenderer::drawLine(Point from, Point to, Color color, float width) {
    if (!impl_->active) {
        return false;
    }
    impl_->surface().brush->SetColor(D2D1::ColorF(color.r / 255.0f, color.g / 255.0f, color.b / 255.0f,
                                         color.a / 255.0f));
    impl_->surface().target->DrawLine(D2D1::Point2F(from.x, from.y), D2D1::Point2F(to.x, to.y), impl_->surface().brush,
                            std::max(width, 0.01f));
    return true;
}

bool D2DFrameRenderer::fillEllipse(Rect rect, Color color) {
    if (!impl_->active) {
        return false;
    }
    impl_->surface().brush->SetColor(D2D1::ColorF(color.r / 255.0f, color.g / 255.0f, color.b / 255.0f,
                                         color.a / 255.0f));
    impl_->surface().target->FillEllipse(
        D2D1::Ellipse(D2D1::Point2F(rect.x + rect.width * 0.5f, rect.y + rect.height * 0.5f),
                      rect.width * 0.5f, rect.height * 0.5f),
        impl_->surface().brush);
    return true;
}

bool D2DFrameRenderer::drawEllipse(Rect rect, Color color, float width) {
    if (!impl_->active) {
        return false;
    }
    impl_->surface().brush->SetColor(D2D1::ColorF(color.r / 255.0f, color.g / 255.0f, color.b / 255.0f,
                                         color.a / 255.0f));
    impl_->surface().target->DrawEllipse(
        D2D1::Ellipse(D2D1::Point2F(rect.x + rect.width * 0.5f, rect.y + rect.height * 0.5f),
                      rect.width * 0.5f, rect.height * 0.5f),
        impl_->surface().brush, std::max(width, 0.01f));
    return true;
}

bool D2DFrameRenderer::drawText(Rect bounds, std::string_view utf8_text, const Font& font,
                                Color color, TextAlignment alignment, bool wrap, bool ellipsis) {
    if (!impl_->active) {
        return false;
    }
    const std::string key = fontKey(font) + "|" +
                            std::to_string(static_cast<int>(std::max(bounds.width, 1.0f))) + "|" +
                            (wrap ? "w" : "n") + (ellipsis ? "e" : "d") + "|" +
                            std::string(utf8_text);
    IDWriteTextLayout* layout = nullptr;
    const auto cached = impl_->layouts.find(key);
    if (cached != impl_->layouts.end()) {
        layout = cached->second;
    } else {
        auto format_iterator = impl_->formats.find(fontKey(font));
        IDWriteTextFormat* format = nullptr;
        if (format_iterator == impl_->formats.end()) {
            const std::wstring family = utf8ToWide(font.family());
            if (FAILED(impl_->write_factory->CreateTextFormat(
                    family.c_str(), nullptr, toDWriteWeight(font.weight()),
                    font.italic() ? DWRITE_FONT_STYLE_ITALIC : DWRITE_FONT_STYLE_NORMAL,
                    DWRITE_FONT_STRETCH_NORMAL, font.size(), L"", &format))) {
                return false;
            }
            impl_->formats.emplace(fontKey(font), format);
        } else {
            format = format_iterator->second;
        }
        format->SetWordWrapping(wrap ? DWRITE_WORD_WRAPPING_WRAP : DWRITE_WORD_WRAPPING_NO_WRAP);
        const std::wstring wide = utf8ToWide(utf8_text);
        if (FAILED(impl_->write_factory->CreateTextLayout(
                wide.c_str(), static_cast<UINT32>(wide.size()), format, std::max(bounds.width, 1.0f),
                1.0e7f, &layout))) {
            return false;
        }
        if (!wrap && ellipsis && impl_->ellipsis != nullptr) {
            DWRITE_TRIMMING trimming{};
            trimming.granularity = DWRITE_TRIMMING_GRANULARITY_CHARACTER;
            layout->SetTrimming(&trimming, impl_->ellipsis);
        }
        impl_->layouts.emplace(key, layout);
        if (impl_->layouts.size() > 512U) {
            auto oldest = impl_->layouts.begin();
            if (oldest->second != nullptr) {
                oldest->second->Release();
            }
            impl_->layouts.erase(oldest);
        }
    }
    DWRITE_TEXT_METRICS metrics{};
    layout->GetMetrics(&metrics);
    float x = bounds.x;
    switch (alignment.horizontal) {
        case TextHAlign::Left:
            break;
        case TextHAlign::Center:
            x = bounds.x + (bounds.width - metrics.width) * 0.5f;
            break;
        case TextHAlign::Right:
            x = bounds.x + bounds.width - metrics.width;
            break;
    }
    float y = bounds.y;
    switch (alignment.vertical) {
        case TextVAlign::Top:
            break;
        case TextVAlign::Middle:
            y = bounds.y + (bounds.height - metrics.height) * 0.5f;
            break;
        case TextVAlign::Bottom:
            y = bounds.y + bounds.height - metrics.height;
            break;
    }
    impl_->surface().brush->SetColor(D2D1::ColorF(color.r / 255.0f, color.g / 255.0f, color.b / 255.0f,
                                         color.a / 255.0f));
    impl_->surface().target->DrawTextLayout(D2D1::Point2F(x, y), layout, impl_->surface().brush,
                                  D2D1_DRAW_TEXT_OPTIONS_NONE);
    return true;
}

bool D2DFrameRenderer::fillLinearGradient(Rect rect, Color from, Color to,
                                          Orientation orientation, float radius) {
    if (!impl_->active || impl_->d2d_factory == nullptr) {
        return false;
    }
    const D2D1_GRADIENT_STOP stops[2] = {
        {0.0f, D2D1::ColorF(from.r / 255.0f, from.g / 255.0f, from.b / 255.0f, from.a / 255.0f)},
        {1.0f, D2D1::ColorF(to.r / 255.0f, to.g / 255.0f, to.b / 255.0f, to.a / 255.0f)}};
    ID2D1GradientStopCollection* collection = nullptr;
    if (FAILED(impl_->surface().target->CreateGradientStopCollection(stops, 2, &collection)) ||
        collection == nullptr) {
        return false;
    }
    const D2D1_POINT_2F start =
        orientation == Orientation::Vertical
            ? D2D1::Point2F(rect.x, rect.y)
            : D2D1::Point2F(rect.x, rect.y);
    const D2D1_POINT_2F end =
        orientation == Orientation::Vertical
            ? D2D1::Point2F(rect.x, rect.bottom())
            : D2D1::Point2F(rect.right(), rect.y);
    ID2D1LinearGradientBrush* brush = nullptr;
    if (FAILED(impl_->surface().target->CreateLinearGradientBrush(
            D2D1::LinearGradientBrushProperties(start, end), collection, &brush)) ||
        brush == nullptr) {
        collection->Release();
        return false;
    }
    if (radius <= 0.0f) {
        impl_->surface().target->FillRectangle(D2D1::RectF(rect.x, rect.y, rect.right(), rect.bottom()),
                                     brush);
    } else {
        const float r = std::max(0.0f, std::min(radius, std::min(rect.width, rect.height) * 0.5f));
        ID2D1RoundedRectangleGeometry* geometry = nullptr;
        if (FAILED(impl_->d2d_factory->CreateRoundedRectangleGeometry(
                D2D1::RoundedRect(D2D1::RectF(rect.x, rect.y, rect.right(), rect.bottom()), r, r),
                &geometry)) ||
            geometry == nullptr) {
            brush->Release();
            collection->Release();
            return false;
        }
        impl_->surface().target->FillGeometry(geometry, brush);
        geometry->Release();
    }
    brush->Release();
    collection->Release();
    return true;
}
namespace {

[[nodiscard]] ID2D1PathGeometry* buildGeometry(ID2D1Factory* factory,
                                               std::span<const Point> points,
                                               std::span<const std::uint8_t> types) {
    if (factory == nullptr || points.empty() || points.size() != types.size()) {
        return nullptr;
    }
    ID2D1PathGeometry* geometry = nullptr;
    if (FAILED(factory->CreatePathGeometry(&geometry)) || geometry == nullptr) {
        return nullptr;
    }
    ID2D1GeometrySink* sink = nullptr;
    if (FAILED(geometry->Open(&sink)) || sink == nullptr) {
        geometry->Release();
        return nullptr;
    }
    std::size_t index = 0;
    bool figure_open = false;
    while (index < points.size()) {
        const std::uint8_t type = types[index];
        if ((type & Gdiplus::PathPointTypePathTypeMask) == Gdiplus::PathPointTypeStart) {
            if (figure_open) {
                sink->EndFigure(D2D1_FIGURE_END_OPEN);
                figure_open = false;
            }
            sink->BeginFigure(D2D1::Point2F(points[index].x, points[index].y),
                              D2D1_FIGURE_BEGIN_FILLED);
            figure_open = true;
            ++index;
            continue;
        }
        if (!figure_open) {
            ++index;
            continue;
        }
        const bool closed = (type & Gdiplus::PathPointTypeCloseSubpath) != 0;
        if (closed) {
            sink->EndFigure(D2D1_FIGURE_END_CLOSED);
            figure_open = false;
            ++index;
            continue;
        }
        switch (type & Gdiplus::PathPointTypePathTypeMask) {
            case Gdiplus::PathPointTypeLine:
                if (index < points.size()) {
                    sink->AddLine(D2D1::Point2F(points[index].x, points[index].y));
                }
                ++index;
                break;
            case Gdiplus::PathPointTypeBezier:
                if (index + 2 < points.size()) {
                    sink->AddBezier(D2D1::BezierSegment(
                        D2D1::Point2F(points[index].x, points[index].y),
                        D2D1::Point2F(points[index + 1].x, points[index + 1].y),
                        D2D1::Point2F(points[index + 2].x, points[index + 2].y)));
                    index += 3;
                } else {
                    index = points.size();
                }
                break;
            default:
                ++index;
                break;
        }
    }
    if (figure_open) {
        sink->EndFigure(D2D1_FIGURE_END_OPEN);
    }
    const HRESULT close_result = sink->Close();
    sink->Release();
    if (FAILED(close_result)) {
        geometry->Release();
        return nullptr;
    }
    return geometry;
}

}  // namespace

bool D2DFrameRenderer::fillPath(std::span<const Point> points,
                                std::span<const std::uint8_t> types, Color color) {
    if (!impl_->active) {
        return false;
    }
    ID2D1PathGeometry* geometry = buildGeometry(impl_->d2d_factory, points, types);
    if (geometry == nullptr) {
        return false;
    }
    impl_->surface().brush->SetColor(D2D1::ColorF(color.r / 255.0f, color.g / 255.0f, color.b / 255.0f,
                                         color.a / 255.0f));
    impl_->surface().target->FillGeometry(geometry, impl_->surface().brush);
    geometry->Release();
    return true;
}

bool D2DFrameRenderer::drawPath(std::span<const Point> points,
                                std::span<const std::uint8_t> types, Color color, float width) {
    if (!impl_->active) {
        return false;
    }
    ID2D1PathGeometry* geometry = buildGeometry(impl_->d2d_factory, points, types);
    if (geometry == nullptr) {
        return false;
    }
    impl_->surface().brush->SetColor(D2D1::ColorF(color.r / 255.0f, color.g / 255.0f, color.b / 255.0f,
                                         color.a / 255.0f));
    impl_->surface().target->DrawGeometry(geometry, impl_->surface().brush, std::max(width, 0.01f));
    geometry->Release();
    return true;
}
bool D2DFrameRenderer::drawImage(Rect bounds, int width, int height, const void* pixels,
                                 int stride, bool smooth) {
    if (!impl_->active || pixels == nullptr || width <= 0 || height <= 0 || stride <= 0) {
        return false;
    }
    D2D1_BITMAP_PROPERTIES properties = D2D1::BitmapProperties(
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED), 96.0f,
        96.0f);
    ID2D1Bitmap* bitmap = nullptr;
    if (FAILED(impl_->surface().target->CreateBitmap(D2D1::SizeU(static_cast<UINT32>(width),
                                                        static_cast<UINT32>(height)),
                                           pixels, static_cast<UINT32>(stride), &properties,
                                           &bitmap)) ||
        bitmap == nullptr) {
        return false;
    }
    impl_->surface().target->DrawBitmap(
        bitmap, D2D1::RectF(bounds.x, bounds.y, bounds.right(), bounds.bottom()), 1.0f,
        smooth ? D2D1_BITMAP_INTERPOLATION_MODE_LINEAR : D2D1_BITMAP_INTERPOLATION_MODE_NEAREST_NEIGHBOR,
        D2D1::RectF(0.0f, 0.0f, static_cast<float>(width), static_cast<float>(height)));
    bitmap->Release();
    return true;
}
}  // namespace aurora::detail






