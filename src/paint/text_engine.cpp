// Aurora module implementation unit: DirectWrite text layout + Direct2D DC text
// rendering used by Painter. Falls back to GDI+ when unavailable.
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
#include <dwrite.h>
#include <d2d1.h>
#include <d2d1helper.h>

module aurora;

import std;
import :internal;

namespace aurora::detail {

namespace {

template <typename T>
void releaseCom(T*& value) noexcept {
    if (value != nullptr) {
        value->Release();
        value = nullptr;
    }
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

[[nodiscard]] bool hasFamily(IDWriteFactory* factory, const wchar_t* family) {
    if (factory == nullptr || family == nullptr || family[0] == L'\0') {
        return false;
    }
    IDWriteFontCollection* collection = nullptr;
    if (FAILED(factory->GetSystemFontCollection(&collection, FALSE))) {
        return false;
    }
    UINT32 index = 0;
    BOOL exists = FALSE;
    const HRESULT result = collection->FindFamilyName(family, &index, &exists);
    collection->Release();
    return SUCCEEDED(result) && exists;
}

[[nodiscard]] std::wstring pickFamily(IDWriteFactory* factory, const std::string& requested) {
    const std::wstring wide = utf8ToWide(requested);
    if (hasFamily(factory, wide.c_str())) {
        return wide;
    }
    for (const wchar_t* fallback : {L"Segoe UI", L"Microsoft YaHei UI", L"Arial"}) {
        if (hasFamily(factory, fallback)) {
            return fallback;
        }
    }
    return L"Segoe UI";
}

}  // namespace

struct TextEngine::Impl {
    IDWriteFactory* write_factory = nullptr;
    IDWriteTextFormat* base_format = nullptr;
    IDWriteTextFormat* strong_format = nullptr;
    ID2D1Factory* d2d_factory = nullptr;
    ID2D1DCRenderTarget* dc_target = nullptr;
    ID2D1SolidColorBrush* brush = nullptr;
    IDWriteInlineObject* ellipsis = nullptr;
};

TextEngine& TextEngine::instance() {
    static TextEngine engine;
    return engine;
}

TextEngine::TextEngine() : impl_(std::make_unique<Impl>()) {
    if (FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                                   reinterpret_cast<IUnknown**>(&impl_->write_factory)))) {
        impl_->write_factory = nullptr;
    }
    if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, &impl_->d2d_factory))) {
        impl_->d2d_factory = nullptr;
    }
    if (impl_->write_factory != nullptr) {
        const std::wstring family = pickFamily(impl_->write_factory, "Segoe UI");
        impl_->write_factory->CreateTextFormat(family.c_str(), nullptr, DWRITE_FONT_WEIGHT_NORMAL,
                                                DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 14.0f,
                                                L"", &impl_->base_format);
        impl_->write_factory->CreateTextFormat(family.c_str(), nullptr, DWRITE_FONT_WEIGHT_SEMI_BOLD,
                                                DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 14.0f,
                                                L"", &impl_->strong_format);
        if (impl_->base_format != nullptr) {
            impl_->base_format->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
            impl_->base_format->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);
            impl_->write_factory->CreateEllipsisTrimmingSign(impl_->base_format, &impl_->ellipsis);
        }
    }
    if (impl_->d2d_factory != nullptr) {
        const D2D1_RENDER_TARGET_PROPERTIES properties = D2D1::RenderTargetProperties(
            D2D1_RENDER_TARGET_TYPE_DEFAULT,
            D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED),
            96.0f, 96.0f, D2D1_RENDER_TARGET_USAGE_NONE, D2D1_FEATURE_LEVEL_DEFAULT);
        impl_->d2d_factory->CreateDCRenderTarget(&properties, &impl_->dc_target);
        if (impl_->dc_target != nullptr) {
            impl_->dc_target->CreateSolidColorBrush(D2D1::ColorF(D2D1::ColorF::Black), &impl_->brush);
            impl_->dc_target->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
        }
    }
}

bool TextEngine::available() const noexcept {
    return impl_ != nullptr && impl_->write_factory != nullptr;
}

std::optional<float> TextEngine::lineHeight(const Font& font) {
    return measure("Ag", font, std::nullopt).transform([](Size size) { return size.height; });
}

std::optional<Size> TextEngine::measure(std::string_view utf8_text, const Font& font,
                                        std::optional<float> max_width) {
    if (!available() || impl_->base_format == nullptr) {
        return std::nullopt;
    }
    const std::wstring wide = utf8ToWide(utf8_text);
    IDWriteTextFormat* format = nullptr;
    const std::wstring family = pickFamily(impl_->write_factory, font.family());
    if (FAILED(impl_->write_factory->CreateTextFormat(
            family.c_str(), nullptr, toDWriteWeight(font.weight()),
            font.italic() ? DWRITE_FONT_STYLE_ITALIC : DWRITE_FONT_STYLE_NORMAL,
            DWRITE_FONT_STRETCH_NORMAL, font.size(), L"", &format))) {
        return std::nullopt;
    }
    format->SetWordWrapping(max_width.has_value() ? DWRITE_WORD_WRAPPING_WRAP
                                                  : DWRITE_WORD_WRAPPING_NO_WRAP);
    const float layout_width = max_width.value_or(1.0e7f);
    IDWriteTextLayout* layout = nullptr;
    const HRESULT result = impl_->write_factory->CreateTextLayout(
        wide.c_str(), static_cast<UINT32>(wide.size()), format, std::max(layout_width, 1.0f),
        1.0e7f, &layout);
    format->Release();
    if (FAILED(result) || layout == nullptr) {
        return std::nullopt;
    }
    DWRITE_TEXT_METRICS metrics{};
    layout->GetMetrics(&metrics);
    layout->Release();
    return Size{metrics.width, metrics.height};
}

bool TextEngine::draw(void* native_dc, float scale, Rect bounds, std::string_view utf8_text,
                      const Font& font, Color color, TextAlignment alignment, bool wrap,
                      bool ellipsis) {
    if (!available() || impl_->dc_target == nullptr || impl_->brush == nullptr ||
        native_dc == nullptr) {
        return false;
    }
    auto* hdc = static_cast<HDC>(native_dc);
    const int pixel_width = GetDeviceCaps(hdc, HORZRES);
    const int pixel_height = GetDeviceCaps(hdc, VERTRES);
    if (pixel_width <= 0 || pixel_height <= 0) {
        return false;
    }
    RECT target_rect{0, 0, pixel_width, pixel_height};
    if (FAILED(impl_->dc_target->BindDC(hdc, &target_rect))) {
        return false;
    }

    const std::wstring wide = utf8ToWide(utf8_text);
    IDWriteTextFormat* format = nullptr;
    const std::wstring family = pickFamily(impl_->write_factory, font.family());
    if (FAILED(impl_->write_factory->CreateTextFormat(
            family.c_str(), nullptr, toDWriteWeight(font.weight()),
            font.italic() ? DWRITE_FONT_STYLE_ITALIC : DWRITE_FONT_STYLE_NORMAL,
            DWRITE_FONT_STRETCH_NORMAL, font.size(), L"", &format))) {
        return false;
    }
    format->SetWordWrapping(wrap ? DWRITE_WORD_WRAPPING_WRAP : DWRITE_WORD_WRAPPING_NO_WRAP);
    IDWriteTextLayout* layout = nullptr;
    const HRESULT layout_result = impl_->write_factory->CreateTextLayout(
        wide.c_str(), static_cast<UINT32>(wide.size()), format, std::max(bounds.width, 1.0f),
        1.0e7f, &layout);
    if (FAILED(layout_result) || layout == nullptr) {
        format->Release();
        return false;
    }
    if (!wrap && ellipsis && impl_->ellipsis != nullptr) {
        DWRITE_TRIMMING trimming{};
        trimming.granularity = DWRITE_TRIMMING_GRANULARITY_CHARACTER;
        layout->SetTrimming(&trimming, impl_->ellipsis);
    }
    DWRITE_TEXT_METRICS metrics{};
    layout->GetMetrics(&metrics);

    float origin_x = bounds.x;
    switch (alignment.horizontal) {
        case TextHAlign::Left:
            break;
        case TextHAlign::Center:
            origin_x = bounds.x + (bounds.width - metrics.width) * 0.5f;
            break;
        case TextHAlign::Right:
            origin_x = bounds.x + bounds.width - metrics.width;
            break;
    }
    float origin_y = bounds.y;
    switch (alignment.vertical) {
        case TextVAlign::Top:
            break;
        case TextVAlign::Middle:
            origin_y = bounds.y + (bounds.height - metrics.height) * 0.5f;
            break;
        case TextVAlign::Bottom:
            origin_y = bounds.y + bounds.height - metrics.height;
            break;
    }

    const D2D1_MATRIX_3X2_F transform = D2D1::Matrix3x2F::Scale(scale, scale);

    impl_->dc_target->BeginDraw();
    impl_->dc_target->SetTransform(&transform);
    impl_->brush->SetColor(D2D1::ColorF(color.r / 255.0f, color.g / 255.0f, color.b / 255.0f,
                                         color.a / 255.0f));
    impl_->dc_target->DrawTextLayout(D2D1::Point2F(origin_x, origin_y), layout, impl_->brush,
                                     D2D1_DRAW_TEXT_OPTIONS_NONE);
    const HRESULT draw_result = impl_->dc_target->EndDraw();
    layout->Release();
    format->Release();
    return SUCCEEDED(draw_result);
}

}  // namespace aurora::detail

