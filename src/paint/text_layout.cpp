module;

#include <windows.h>
#include <dwrite_2.h>
#include <wrl/client.h>

module aurora.ui;

import std;
import :editing;

namespace aurora {
namespace {
using Microsoft::WRL::ComPtr;

struct FontSystem {
    ComPtr<IDWriteFactory2> factory;
    ComPtr<IDWriteFontCollection> fonts;
    ComPtr<IDWriteFontFallback> fallback;
    FontSystem() {
        if (SUCCEEDED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory2),
                                          reinterpret_cast<IUnknown**>(factory.GetAddressOf())))) {
            factory->GetSystemFontCollection(&fonts);
            factory->GetSystemFontFallback(&fallback);
        }
    }
    std::wstring resolve(std::wstring family) const {
        UINT32 index = 0;
        BOOL exists = FALSE;
        if (fonts && SUCCEEDED(fonts->FindFamilyName(family.c_str(), &index, &exists)) && exists)
            return family;
        return L"Segoe UI";
    }
};
}  // namespace

struct TextLayout::Impl {
    ComPtr<IDWriteTextLayout2> layout;
    std::wstring text, family;
    std::vector<TextStyleRange> styles;
    Size size;
    bool fallback = false;
};

TextLayout::TextLayout(std::string_view text, const Font& font, float width, TextDirection direction,
                       bool wrap, TextHAlign alignment, std::span<const TextStyleRange> styles)
    : impl_(std::make_shared<Impl>()) {
    static FontSystem system;
    if (!system.factory || !std::isfinite(width) || width <= 0 || text.size() > INT_MAX) return;
    impl_->family = system.resolve(utf8ToWide(font.family()));
    impl_->text = utf8ToWide(text);
    ComPtr<IDWriteTextFormat> format;
    if (FAILED(system.factory->CreateTextFormat(impl_->family.c_str(), nullptr,
            static_cast<DWRITE_FONT_WEIGHT>(font.weight()),
            font.italic() ? DWRITE_FONT_STYLE_ITALIC : DWRITE_FONT_STYLE_NORMAL,
            DWRITE_FONT_STRETCH_NORMAL, font.size(), L"", &format))) return;
    if (direction == TextDirection::Auto) direction = detectTextDirection(text);
    const bool rtl = direction == TextDirection::RightToLeft;
    format->SetReadingDirection(rtl ? DWRITE_READING_DIRECTION_RIGHT_TO_LEFT :
                                      DWRITE_READING_DIRECTION_LEFT_TO_RIGHT);
    format->SetTextAlignment(alignment == TextHAlign::Center ? DWRITE_TEXT_ALIGNMENT_CENTER :
        (alignment == TextHAlign::Right) == rtl ? DWRITE_TEXT_ALIGNMENT_LEADING : DWRITE_TEXT_ALIGNMENT_TRAILING);
    format->SetWordWrapping(wrap ? DWRITE_WORD_WRAPPING_WRAP : DWRITE_WORD_WRAPPING_NO_WRAP);
    ComPtr<IDWriteTextLayout> base;
    const int length = static_cast<int>(impl_->text.size());
    if (FAILED(system.factory->CreateTextLayout(impl_->text.data(), static_cast<UINT32>(length),
        format.Get(), width, 1000000.f, &base)) || FAILED(base.As(&impl_->layout))) return;
    auto& layout = impl_->layout;
    impl_->fallback = system.fallback && SUCCEEDED(layout->SetFontFallback(system.fallback.Get()));
    for (const auto& run : styles) {
        if (run.start < 0 || run.start >= length || run.length <= 0 || run.length > length - run.start) continue;
        impl_->styles.push_back(run);
        const DWRITE_TEXT_RANGE range{static_cast<UINT32>(run.start), static_cast<UINT32>(run.length)};
        if (run.bold) layout->SetFontWeight(DWRITE_FONT_WEIGHT_BOLD, range);
        if (run.italic) layout->SetFontStyle(DWRITE_FONT_STYLE_ITALIC, range);
    }
    DWRITE_TEXT_METRICS metrics{};
    if (SUCCEEDED(base->GetMetrics(&metrics)))
        impl_->size = {metrics.widthIncludingTrailingWhitespace, metrics.height};
}

bool TextLayout::valid() const noexcept { return impl_ && impl_->layout; }
Size TextLayout::size() const noexcept { return impl_ ? impl_->size : Size{}; }
std::string TextLayout::family() const { return impl_ ? wideToUtf8(impl_->family) : std::string{}; }
bool TextLayout::systemFallback() const noexcept { return impl_ && impl_->fallback; }
void* TextLayout::native() const { return static_cast<IDWriteTextLayout*>(impl_->layout.Get()); }
std::span<const TextStyleRange> TextLayout::styles() const { return impl_->styles; }

int TextLayout::hitTest(Point local) const {
    if (!valid()) return 0;
    BOOL trailing = FALSE, inside = FALSE;
    DWRITE_HIT_TEST_METRICS hit{};
    if (FAILED(impl_->layout->HitTestPoint(local.x, local.y, &trailing, &inside, &hit))) return 0;
    const int at = static_cast<int>(hit.textPosition + (trailing ? hit.length : 0));
    const int floor = detail::clusterStart(impl_->text, at);
    return trailing && floor < at ? detail::nextGrapheme(impl_->text, floor) : floor;
}

Rect TextLayout::caretRect(int offset) const {
    if (!valid()) return {};
    int at = detail::clusterStart(impl_->text, offset);
    const bool trailing = at > 0 && at == static_cast<int>(impl_->text.size()) && impl_->text.back() != L'\n';
    if (trailing) at = detail::previousGrapheme(impl_->text, at);
    DWRITE_HIT_TEST_METRICS hit{};
    float x = 0, y = 0;
    if (FAILED(impl_->layout->HitTestTextPosition(at, trailing, &x, &y, &hit))) return {};
    return {x, y, 1.5f, hit.height};
}

int TextLayout::visualNeighbor(int offset, bool right) const {
    if (!valid()) return offset;
    const auto origin = caretRect(offset);
    int nearest = offset;
    float shortest = std::numeric_limits<float>::max();
    for (int stop : detail::clusterStops(impl_->text)) {
        if (stop == offset) continue;
        const bool trailing = stop && stop == static_cast<int>(impl_->text.size());
        const int at = trailing ? detail::previousGrapheme(impl_->text, stop) : stop;
        float x = 0, y = 0;
        DWRITE_HIT_TEST_METRICS box{};
        if (FAILED(impl_->layout->HitTestTextPosition(at, trailing, &x, &y, &box))) continue;
        if (std::abs(y - origin.y) > 0.5f) continue;
        const float distance = right ? x - origin.x : origin.x - x;
        if (distance > 0.01f && distance < shortest) {
            nearest = stop;
            shortest = distance;
        }
    }
    return nearest;
}

std::vector<Rect> TextLayout::selectionRects(int start, int end) const {
    if (!valid()) return {};
    if (end < start) std::swap(start, end);
    start = detail::clusterStart(impl_->text, start);
    end = detail::clusterStart(impl_->text, end);
    if (end <= start) return {};
    UINT32 count = 0;
    impl_->layout->HitTestTextRange(start, end - start, 0, 0, nullptr, 0, &count);
    if (!count) return {};
    std::vector<DWRITE_HIT_TEST_METRICS> boxes(count);
    if (FAILED(impl_->layout->HitTestTextRange(start, end - start, 0, 0, boxes.data(), count, &count)))
        return {};
    std::vector<Rect> result;
    for (UINT32 i = 0; i < count; ++i) {
        const auto& b = boxes[i];
        result.emplace_back(b.left, b.top, b.width, b.height);
    }
    return result;
}

}  // namespace aurora
