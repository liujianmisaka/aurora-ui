// Aurora UI: Direct2D direct vector/text renderer.
module;

#include <windows.h>
#include <d2d1.h>
#include <dwrite.h>
#include <wincodec.h>
#include <gdiplus.h>

module aurora.ui;

import std;
import :internal;

namespace aurora {

struct D2DRendererImpl {
    ID2D1Factory* factory = nullptr;
    ID2D1RenderTarget* target = nullptr;
    ID2D1HwndRenderTarget* hwnd_target = nullptr;
    IDWriteFactory* write_factory = nullptr;
    IWICImagingFactory* wic_factory = nullptr;
    IWICBitmap* wic_bitmap = nullptr;
    int width = 0;
    int height = 0;

    bool ensureFactories() {
        if (factory == nullptr &&
            FAILED(::D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, &factory))) {
            return false;
        }
        if (write_factory == nullptr &&
            FAILED(::DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED,
                                         __uuidof(IDWriteFactory),
                                         reinterpret_cast<IUnknown**>(&write_factory)))) {
            return false;
        }
        return true;
    }

    void releaseTarget() {
        if (target != nullptr) {
            target->Release();
            target = nullptr;
        }
        hwnd_target = nullptr;
    }

    void release() {
        releaseTarget();
        if (wic_bitmap != nullptr) {
            wic_bitmap->Release();
            wic_bitmap = nullptr;
        }
        if (wic_factory != nullptr) {
            wic_factory->Release();
            wic_factory = nullptr;
        }
        if (factory != nullptr) {
            factory->Release();
            factory = nullptr;
        }
        if (write_factory != nullptr) {
            write_factory->Release();
            write_factory = nullptr;
        }
        width = 0;
        height = 0;
    }

    void brush(Color color, ID2D1SolidColorBrush** out) {
        target->CreateSolidColorBrush(
            D2D1::ColorF(color.r / 255.0f, color.g / 255.0f, color.b / 255.0f,
                         color.a / 255.0f),
            out);
    }
};

D2DRenderer::D2DRenderer() : impl_(std::make_unique<D2DRendererImpl>()) {}

D2DRenderer::~D2DRenderer() {
    if (impl_ != nullptr) {
        impl_->release();
    }
}

bool D2DRenderer::begin(void* hwnd, Size pixel_size) {
    if (hwnd == nullptr || pixel_size.width <= 0.0f || pixel_size.height <= 0.0f) {
        return false;
    }
    if (!impl_->ensureFactories()) {
        return false;
    }
    const UINT32 width = static_cast<UINT32>(pixel_size.width);
    const UINT32 height = static_cast<UINT32>(pixel_size.height);
    if (impl_->target == nullptr || impl_->hwnd_target == nullptr) {
        impl_->releaseTarget();
        ID2D1HwndRenderTarget* hwnd_target = nullptr;
        if (FAILED(impl_->factory->CreateHwndRenderTarget(
                D2D1::RenderTargetProperties(),
                D2D1::HwndRenderTargetProperties(static_cast<HWND>(hwnd),
                                                 D2D1::SizeU(width, height)),
                &hwnd_target))) {
            impl_->release();
            return false;
        }
        impl_->hwnd_target = hwnd_target;
        impl_->target = hwnd_target;
        impl_->width = static_cast<int>(width);
        impl_->height = static_cast<int>(height);
    } else if (impl_->width != static_cast<int>(width) ||
               impl_->height != static_cast<int>(height)) {
        if (FAILED(impl_->hwnd_target->Resize(D2D1::SizeU(width, height)))) {
            impl_->release();
            return false;
        }
        impl_->width = static_cast<int>(width);
        impl_->height = static_cast<int>(height);
    }
    impl_->target->BeginDraw();
    return true;
}

bool D2DRenderer::beginOffscreen(Size pixel_size) {
    if (pixel_size.width <= 0.0f || pixel_size.height <= 0.0f) {
        return false;
    }
    if (!impl_->ensureFactories()) {
        return false;
    }
    if (impl_->wic_factory == nullptr &&
        FAILED(::CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                                  IID_PPV_ARGS(&impl_->wic_factory)))) {
        return false;
    }
    const UINT32 width = static_cast<UINT32>(pixel_size.width);
    const UINT32 height = static_cast<UINT32>(pixel_size.height);
    if (impl_->wic_bitmap == nullptr || impl_->width != static_cast<int>(width) ||
        impl_->height != static_cast<int>(height)) {
        impl_->releaseTarget();
        if (impl_->wic_bitmap != nullptr) {
            impl_->wic_bitmap->Release();
            impl_->wic_bitmap = nullptr;
        }
        if (FAILED(impl_->wic_factory->CreateBitmap(
                width, height, GUID_WICPixelFormat32bppPBGRA, WICBitmapCacheOnLoad,
                &impl_->wic_bitmap))) {
            return false;
        }
        D2D1_RENDER_TARGET_PROPERTIES properties = D2D1::RenderTargetProperties(
            D2D1_RENDER_TARGET_TYPE_DEFAULT,
            D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED));
        if (FAILED(impl_->factory->CreateWicBitmapRenderTarget(impl_->wic_bitmap, properties,
                                                               &impl_->target))) {
            impl_->releaseTarget();
            return false;
        }
        impl_->width = static_cast<int>(width);
        impl_->height = static_cast<int>(height);
    }
    impl_->target->BeginDraw();
    return true;
}

Image D2DRenderer::toImage() {
    if (impl_->wic_bitmap == nullptr || impl_->width <= 0 || impl_->height <= 0) {
        return {};
    }
    Image image = Image::create(impl_->width, impl_->height);
    auto* bitmap = static_cast<Gdiplus::Bitmap*>(image.nativeBitmapHandle());
    if (bitmap == nullptr) {
        return {};
    }
    Gdiplus::Rect lock_rect(0, 0, impl_->width, impl_->height);
    Gdiplus::BitmapData destination{};
    if (bitmap->LockBits(&lock_rect, Gdiplus::ImageLockModeWrite, PixelFormat32bppPARGB,
                         &destination) != Gdiplus::Ok) {
        return {};
    }
    IWICBitmapLock* source_lock = nullptr;
    WICRect source_rect{0, 0, impl_->width, impl_->height};
    if (FAILED(impl_->wic_bitmap->Lock(&source_rect, WICBitmapLockRead, &source_lock)) ||
        source_lock == nullptr) {
        bitmap->UnlockBits(&destination);
        return {};
    }
    UINT stride = 0;
    UINT size = 0;
    BYTE* source = nullptr;
    const bool readable = SUCCEEDED(source_lock->GetStride(&stride)) &&
                          SUCCEEDED(source_lock->GetDataPointer(&size, &source)) &&
                          source != nullptr;
    if (readable) {
        for (int row = 0; row < impl_->height; ++row) {
            std::memcpy(static_cast<BYTE*>(destination.Scan0) +
                            static_cast<std::size_t>(row) * destination.Stride,
                        source + static_cast<std::size_t>(row) * stride,
                        std::min<std::size_t>(stride,
                                              static_cast<std::size_t>(impl_->width) * 4U));
        }
    }
    source_lock->Release();
    bitmap->UnlockBits(&destination);
    return readable ? image : Image{};
}

void D2DRenderer::end() {
    if (impl_->target == nullptr) {
        return;
    }
    if (impl_->target->EndDraw() == D2DERR_RECREATE_TARGET) {
        impl_->release();
    }
}

bool D2DRenderer::isValid() const noexcept {
    return impl_ != nullptr && impl_->target != nullptr;
}

void D2DRenderer::clear(Color color) {
    if (impl_->target == nullptr) {
        return;
    }
    impl_->target->Clear(D2D1::ColorF(color.r / 255.0f, color.g / 255.0f, color.b / 255.0f,
                                      color.a / 255.0f));
}

void D2DRenderer::fillRect(Rect rect, Color color) {
    if (impl_->target == nullptr) {
        return;
    }
    ID2D1SolidColorBrush* brush = nullptr;
    impl_->brush(color, &brush);
    if (brush != nullptr) {
        impl_->target->FillRectangle(
            D2D1::RectF(rect.x, rect.y, rect.x + rect.width, rect.y + rect.height), brush);
        brush->Release();
    }
}

void D2DRenderer::drawRect(Rect rect, Color color, float width) {
    if (impl_->target == nullptr) {
        return;
    }
    ID2D1SolidColorBrush* brush = nullptr;
    impl_->brush(color, &brush);
    if (brush != nullptr) {
        impl_->target->DrawRectangle(
            D2D1::RectF(rect.x, rect.y, rect.x + rect.width, rect.y + rect.height), brush,
            std::max(0.5f, width));
        brush->Release();
    }
}

void D2DRenderer::drawLine(Point from, Point to, Color color, float width) {
    if (impl_->target == nullptr) {
        return;
    }
    ID2D1SolidColorBrush* brush = nullptr;
    impl_->brush(color, &brush);
    if (brush != nullptr) {
        impl_->target->DrawLine(D2D1::Point2F(from.x, from.y), D2D1::Point2F(to.x, to.y), brush,
                                std::max(0.5f, width));
        brush->Release();
    }
}

void D2DRenderer::drawText(Rect rect, std::string_view text, Color color, float font_size,
                           TextAlignment alignment) {
    if (impl_->target == nullptr || impl_->write_factory == nullptr || text.empty()) {
        return;
    }
    IDWriteTextFormat* format = nullptr;
    if (FAILED(impl_->write_factory->CreateTextFormat(
            L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL,
            DWRITE_FONT_STRETCH_NORMAL, font_size, L"zh-CN", &format))) {
        return;
    }
    switch (alignment.horizontal) {
        case TextHAlign::Center:
            format->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
            break;
        case TextHAlign::Right:
            format->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_TRAILING);
            break;
        case TextHAlign::Left:
        default:
            format->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);
            break;
    }
    switch (alignment.vertical) {
        case TextVAlign::Top:
            format->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_NEAR);
            break;
        case TextVAlign::Bottom:
            format->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_FAR);
            break;
        case TextVAlign::Middle:
        default:
            format->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
            break;
    }
    const std::wstring wide = utf8ToWide(text);
    IDWriteTextLayout* layout = nullptr;
    if (SUCCEEDED(impl_->write_factory->CreateTextLayout(
            wide.c_str(), static_cast<UINT32>(wide.size()), format, rect.width, rect.height,
            &layout)) &&
        layout != nullptr) {
        ID2D1SolidColorBrush* brush = nullptr;
        impl_->brush(color, &brush);
        if (brush != nullptr) {
            impl_->target->DrawTextLayout(D2D1::Point2F(rect.x, rect.y), layout, brush);
            brush->Release();
        }
        layout->Release();
    }
    format->Release();
}

void D2DRenderer::drawRichText(Rect rect, std::span<const TextDrawRun> runs,
                               TextDirection direction, float font_size) {
    if (impl_->target == nullptr || impl_->write_factory == nullptr || runs.empty() ||
        rect.isEmpty()) {
        return;
    }
    IDWriteTextFormat* format = nullptr;
    if (FAILED(impl_->write_factory->CreateTextFormat(
            L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL,
            DWRITE_FONT_STRETCH_NORMAL, font_size, L"zh-CN", &format))) {
        return;
    }
    format->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);
    format->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    if (direction == TextDirection::RightToLeft) {
        format->SetReadingDirection(DWRITE_READING_DIRECTION_RIGHT_TO_LEFT);
    }
    std::wstring wide;
    struct Range {
        UINT32 start = 0;
        UINT32 length = 0;
        bool bold = false;
        bool italic = false;
        Color color;
    };
    std::vector<Range> ranges;
    for (const TextDrawRun& run : runs) {
        const std::wstring converted = utf8ToWide(run.text);
        Range range;
        range.start = static_cast<UINT32>(wide.size());
        range.length = static_cast<UINT32>(converted.size());
        range.bold = run.bold;
        range.italic = run.italic;
        range.color = run.color;
        ranges.push_back(range);
        wide += converted;
    }
    IDWriteTextLayout* layout = nullptr;
    if (SUCCEEDED(impl_->write_factory->CreateTextLayout(
            wide.c_str(), static_cast<UINT32>(wide.size()), format, rect.width, rect.height,
            &layout)) &&
        layout != nullptr) {
        std::vector<ID2D1SolidColorBrush*> brushes;
        brushes.reserve(ranges.size());
        for (const Range& range : ranges) {
            if (range.length == 0) {
                continue;
            }
            const DWRITE_TEXT_RANGE text_range{range.start, range.length};
            layout->SetFontWeight(range.bold ? DWRITE_FONT_WEIGHT_BOLD : DWRITE_FONT_WEIGHT_NORMAL,
                                  text_range);
            layout->SetFontStyle(range.italic ? DWRITE_FONT_STYLE_ITALIC : DWRITE_FONT_STYLE_NORMAL,
                                 text_range);
            ID2D1SolidColorBrush* brush = nullptr;
            impl_->brush(range.color, &brush);
            if (brush != nullptr) {
                layout->SetDrawingEffect(brush, text_range);
                brushes.push_back(brush);
            }
        }
        ID2D1SolidColorBrush* fallback = nullptr;
        impl_->brush(Color{255, 255, 255, 255}, &fallback);
        if (fallback != nullptr) {
            impl_->target->DrawTextLayout(D2D1::Point2F(rect.x, rect.y), layout, fallback);
            fallback->Release();
        }
        for (ID2D1SolidColorBrush* brush : brushes) {
            brush->Release();
        }
        layout->Release();
    }
    format->Release();
}

}  // namespace aurora
