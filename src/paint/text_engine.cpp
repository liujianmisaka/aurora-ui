// Aurora module implementation unit: DirectWrite text layout + Direct2D DC text
// rendering used by Painter. Falls back to GDI+ when unavailable.
module;

#include <windows.h>
#include <dwrite.h>
#include <d2d1.h>
#include <d2d1helper.h>

module aurora.ui;

import std;
import :text_engine;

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

[[nodiscard]] bool hasFamily(IDWriteFontCollection* collection, const wchar_t* family) {
    if (collection == nullptr || family == nullptr || family[0] == L'\0') {
        return false;
    }
    UINT32 index = 0;
    BOOL exists = FALSE;
    const HRESULT result = collection->FindFamilyName(family, &index, &exists);
    return SUCCEEDED(result) && exists;
}

[[nodiscard]] std::string formatKey(const Font& font) {
    return font.family() + "|" + std::to_string(font.size()) + "|" +
           std::to_string(static_cast<int>(font.weight())) + "|" + (font.italic() ? "1" : "0");
}

}  // namespace

struct TextEngine::Impl {
    IDWriteFactory* write_factory = nullptr;
    IDWriteFontCollection* font_collection = nullptr;
    IDWriteTextFormat* base_format = nullptr;
    IDWriteTextFormat* strong_format = nullptr;
    ID2D1Factory* d2d_factory = nullptr;
    ID2D1DCRenderTarget* dc_target = nullptr;
    ID2D1SolidColorBrush* brush = nullptr;
    IDWriteInlineObject* ellipsis = nullptr;
    std::unordered_map<std::string, IDWriteTextFormat*> formats;
    std::unordered_map<std::string, std::wstring> families;
    std::unordered_map<std::string, Size> measures;
    std::unordered_map<std::string, IDWriteTextLayout*> layouts;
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
        impl_->write_factory->GetSystemFontCollection(&impl_->font_collection, FALSE);
        const std::wstring family = L"Segoe UI";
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

std::wstring TextEngine::familyFor(const std::string& requested) {
    const auto cached = impl_->families.find(requested);
    if (cached != impl_->families.end()) {
        return cached->second;
    }
    std::wstring wide = utf8ToWide(requested);
    if (!hasFamily(impl_->font_collection, wide.c_str())) {
        wide = L"Segoe UI";
        for (const wchar_t* fallback : {L"Segoe UI", L"Microsoft YaHei UI", L"Arial"}) {
            if (hasFamily(impl_->font_collection, fallback)) {
                wide = fallback;
                break;
            }
        }
    }
    impl_->families.emplace(requested, wide);
    return wide;
}

void* TextEngine::formatFor(const Font& font) {
    const std::string key = formatKey(font);
    const auto cached = impl_->formats.find(key);
    if (cached != impl_->formats.end()) {
        return cached->second;
    }
    const std::wstring family = familyFor(font.family());
    IDWriteTextFormat* format = nullptr;
    if (FAILED(impl_->write_factory->CreateTextFormat(
            family.c_str(), nullptr, toDWriteWeight(font.weight()),
            font.italic() ? DWRITE_FONT_STYLE_ITALIC : DWRITE_FONT_STYLE_NORMAL,
            DWRITE_FONT_STRETCH_NORMAL, font.size(), L"", &format))) {
        return nullptr;
    }
    format->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
    format->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);
    impl_->formats.emplace(key, format);
    return format;
}

std::optional<float> TextEngine::lineHeight(const Font& font) {
    return measure("Ag", font, std::nullopt).transform([](Size size) { return size.height; });
}

std::optional<Size> TextEngine::measure(std::string_view utf8_text, const Font& font,
                                        std::optional<float> max_width) {
    if (!available() || impl_->base_format == nullptr) {
        return std::nullopt;
    }
    const std::string key = formatKey(font) + "|" +
                            (max_width.has_value() ? std::to_string(*max_width) : "n") + "|" +
                            std::string(utf8_text);
    if (const auto cached = impl_->measures.find(key); cached != impl_->measures.end()) {
        return cached->second;
    }
    const std::wstring wide = utf8ToWide(utf8_text);
    auto* format = static_cast<IDWriteTextFormat*>(formatFor(font));
    if (format == nullptr) {
        return std::nullopt;
    }
    format->SetWordWrapping(max_width.has_value() ? DWRITE_WORD_WRAPPING_WRAP
                                                  : DWRITE_WORD_WRAPPING_NO_WRAP);
    const float layout_width = max_width.value_or(1.0e7f);
    IDWriteTextLayout* layout = nullptr;
    const HRESULT result = impl_->write_factory->CreateTextLayout(
        wide.c_str(), static_cast<UINT32>(wide.size()), format, std::max(layout_width, 1.0f),
        1.0e7f, &layout);
    if (FAILED(result) || layout == nullptr) {
        return std::nullopt;
    }
    DWRITE_TEXT_METRICS metrics{};
    layout->GetMetrics(&metrics);
    layout->Release();
    const Size size{metrics.width, metrics.height};
    if (impl_->measures.size() > 4096) {
        impl_->measures.clear();
    }
    impl_->measures.emplace(key, size);
    return size;
}

bool TextEngine::draw(void* native_dc, std::array<float, 6> transform, Rect clip, Rect bounds,
                      std::string_view utf8_text, const Font& font, Color color,
                      TextAlignment alignment, bool wrap, bool ellipsis) {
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

    const std::string layout_key =
        formatKey(font) + "|" + std::to_string(static_cast<int>(std::max(bounds.width, 1.0f))) + "|" +
        (wrap ? "w" : "n") + (ellipsis ? "e" : "d") + "|" + std::string(utf8_text);
    IDWriteTextLayout* layout = nullptr;
    const auto cached = impl_->layouts.find(layout_key);
    if (cached != impl_->layouts.end()) {
        layout = cached->second;
    } else {
        const std::wstring wide = utf8ToWide(utf8_text);
        auto* format = static_cast<IDWriteTextFormat*>(formatFor(font));
        if (format == nullptr) {
            return false;
        }
        format->SetWordWrapping(wrap ? DWRITE_WORD_WRAPPING_WRAP : DWRITE_WORD_WRAPPING_NO_WRAP);
        const HRESULT layout_result = impl_->write_factory->CreateTextLayout(
            wide.c_str(), static_cast<UINT32>(wide.size()), format, std::max(bounds.width, 1.0f),
            1.0e7f, &layout);
        if (FAILED(layout_result) || layout == nullptr) {
            return false;
        }
        if (!wrap && ellipsis && impl_->ellipsis != nullptr) {
            DWRITE_TRIMMING trimming{};
            trimming.granularity = DWRITE_TRIMMING_GRANULARITY_CHARACTER;
            layout->SetTrimming(&trimming, impl_->ellipsis);
        }
        if (impl_->layouts.size() > 4096) {
            impl_->layouts.clear();
        }
        impl_->layouts.emplace(layout_key, layout);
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

    // Painter draws in widget-local DIPs and applies a GDI+ world transform
    // (scale + widget translation). GDI+ does not expose that transform on the
    // HDC, so replicate it for Direct2D.
    const D2D1_MATRIX_3X2_F d2d_transform{transform[0], transform[1], transform[2],
                                          transform[3], transform[4], transform[5]};
    impl_->dc_target->BeginDraw();
    impl_->dc_target->SetTransform(&d2d_transform);
    impl_->dc_target->PushAxisAlignedClip(
        D2D1::RectF(clip.x, clip.y, clip.right(), clip.bottom()), D2D1_ANTIALIAS_MODE_ALIASED);
    impl_->brush->SetColor(D2D1::ColorF(color.r / 255.0f, color.g / 255.0f, color.b / 255.0f,
                                         color.a / 255.0f));
    impl_->dc_target->DrawTextLayout(D2D1::Point2F(origin_x, origin_y), layout, impl_->brush,
                                     D2D1_DRAW_TEXT_OPTIONS_NONE);
    impl_->dc_target->PopAxisAlignedClip();
    const HRESULT draw_result = impl_->dc_target->EndDraw();
    return SUCCEEDED(draw_result);
}

bool TextEngine::drawLayout(void* native_dc, std::array<float, 6> transform, Rect clip, Point origin,
                            void* native_layout, Color color, std::span<const TextStyleRange> styles) {
    if (!native_layout || !beginD2D(native_dc, transform, clip)) return false;
    auto* layout = static_cast<IDWriteTextLayout*>(native_layout);
    const auto rgba = [](Color c) {
        return D2D1::ColorF(c.r / 255.f, c.g / 255.f, c.b / 255.f, c.a / 255.f);
    };
    for (const auto& run : styles) {
        if (!run.color) continue;
        ID2D1SolidColorBrush* brush = nullptr;
        if (SUCCEEDED(impl_->dc_target->CreateSolidColorBrush(rgba(*run.color), &brush))) {
            layout->SetDrawingEffect(brush, {static_cast<UINT32>(run.start), static_cast<UINT32>(run.length)});
            brush->Release();
        }
    }
    impl_->brush->SetColor(rgba(color));
    impl_->dc_target->DrawTextLayout(D2D1::Point2F(origin.x, origin.y), layout, impl_->brush,
                                     D2D1_DRAW_TEXT_OPTIONS_ENABLE_COLOR_FONT);
    // Drop all target-bound brushes, including on device loss.
    if (!styles.empty()) layout->SetDrawingEffect(nullptr, {0, std::numeric_limits<UINT32>::max()});
    return endD2D();
}

bool TextEngine::beginD2D(void* native_dc, std::array<float, 6> transform, Rect clip) {
    if (!available() || impl_->dc_target == nullptr || impl_->brush == nullptr ||
        native_dc == nullptr) {
        return false;
    }
    auto* hdc = static_cast<HDC>(native_dc);
    RECT clip_box{};
    if (::GetClipBox(hdc, &clip_box) == ERROR || clip_box.right <= clip_box.left ||
        clip_box.bottom <= clip_box.top) {
        return false;
    }
    const RECT target_rect{0, 0, clip_box.right - clip_box.left, clip_box.bottom - clip_box.top};
    if (FAILED(impl_->dc_target->BindDC(hdc, &target_rect))) {
        return false;
    }
    const D2D1_MATRIX_3X2_F d2d_transform{transform[0], transform[1], transform[2],
                                          transform[3], transform[4], transform[5]};
    impl_->dc_target->BeginDraw();
    impl_->dc_target->SetTransform(&d2d_transform);
    impl_->dc_target->PushAxisAlignedClip(
        D2D1::RectF(clip.x, clip.y, clip.right(), clip.bottom()), D2D1_ANTIALIAS_MODE_ALIASED);
    return true;
}

bool TextEngine::endD2D() {
    impl_->dc_target->PopAxisAlignedClip();
    return SUCCEEDED(impl_->dc_target->EndDraw());
}

bool TextEngine::fillRect(void* native_dc, std::array<float, 6> transform, Rect clip, Rect rect,
                          Color color) {
    if (!beginD2D(native_dc, transform, clip)) {
        return false;
    }
    impl_->brush->SetColor(D2D1::ColorF(color.r / 255.0f, color.g / 255.0f, color.b / 255.0f,
                                        color.a / 255.0f));
    impl_->dc_target->FillRectangle(D2D1::RectF(rect.x, rect.y, rect.right(), rect.bottom()),
                                    impl_->brush);
    return endD2D();
}

bool TextEngine::drawRect(void* native_dc, std::array<float, 6> transform, Rect clip, Rect rect,
                          Color color, float width) {
    if (!beginD2D(native_dc, transform, clip)) {
        return false;
    }
    impl_->brush->SetColor(D2D1::ColorF(color.r / 255.0f, color.g / 255.0f, color.b / 255.0f,
                                        color.a / 255.0f));
    impl_->dc_target->DrawRectangle(D2D1::RectF(rect.x, rect.y, rect.right(), rect.bottom()),
                                    impl_->brush, std::max(width, 0.01f));
    return endD2D();
}
bool TextEngine::fillRoundedRect(void* native_dc, std::array<float, 6> transform, Rect clip,
                                 Rect rect, float radius, Color color) {
    if (!beginD2D(native_dc, transform, clip)) {
        return false;
    }
    const float r = std::max(0.0f, std::min(radius, std::min(rect.width, rect.height) * 0.5f));
    impl_->brush->SetColor(D2D1::ColorF(color.r / 255.0f, color.g / 255.0f, color.b / 255.0f,
                                        color.a / 255.0f));
    impl_->dc_target->FillRoundedRectangle(
        D2D1::RoundedRect(D2D1::RectF(rect.x, rect.y, rect.right(), rect.bottom()), r, r),
        impl_->brush);
    return endD2D();
}

bool TextEngine::drawRoundedRect(void* native_dc, std::array<float, 6> transform, Rect clip,
                                 Rect rect, float radius, Color color, float width) {
    if (!beginD2D(native_dc, transform, clip)) {
        return false;
    }
    const float r = std::max(0.0f, std::min(radius, std::min(rect.width, rect.height) * 0.5f));
    impl_->brush->SetColor(D2D1::ColorF(color.r / 255.0f, color.g / 255.0f, color.b / 255.0f,
                                        color.a / 255.0f));
    impl_->dc_target->DrawRoundedRectangle(
        D2D1::RoundedRect(D2D1::RectF(rect.x, rect.y, rect.right(), rect.bottom()), r, r),
        impl_->brush, std::max(width, 0.01f));
    return endD2D();
}

bool TextEngine::drawLine(void* native_dc, std::array<float, 6> transform, Rect clip, Point from,
                          Point to, Color color, float width) {
    if (!beginD2D(native_dc, transform, clip)) {
        return false;
    }
    impl_->brush->SetColor(D2D1::ColorF(color.r / 255.0f, color.g / 255.0f, color.b / 255.0f,
                                        color.a / 255.0f));
    impl_->dc_target->DrawLine(D2D1::Point2F(from.x, from.y), D2D1::Point2F(to.x, to.y),
                               impl_->brush, std::max(width, 0.01f));
    return endD2D();
}

bool TextEngine::fillEllipse(void* native_dc, std::array<float, 6> transform, Rect clip, Rect rect,
                             Color color) {
    if (!beginD2D(native_dc, transform, clip)) {
        return false;
    }
    impl_->brush->SetColor(D2D1::ColorF(color.r / 255.0f, color.g / 255.0f, color.b / 255.0f,
                                        color.a / 255.0f));
    impl_->dc_target->FillEllipse(
        D2D1::Ellipse(D2D1::Point2F(rect.x + rect.width * 0.5f, rect.y + rect.height * 0.5f),
                      rect.width * 0.5f, rect.height * 0.5f),
        impl_->brush);
    return endD2D();
}

bool TextEngine::drawEllipse(void* native_dc, std::array<float, 6> transform, Rect clip, Rect rect,
                             Color color, float width) {
    if (!beginD2D(native_dc, transform, clip)) {
        return false;
    }
    impl_->brush->SetColor(D2D1::ColorF(color.r / 255.0f, color.g / 255.0f, color.b / 255.0f,
                                        color.a / 255.0f));
    impl_->dc_target->DrawEllipse(
        D2D1::Ellipse(D2D1::Point2F(rect.x + rect.width * 0.5f, rect.y + rect.height * 0.5f),
                      rect.width * 0.5f, rect.height * 0.5f),
        impl_->brush, std::max(width, 0.01f));
    return endD2D();
}
}  // namespace aurora::detail












