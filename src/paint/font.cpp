// Aurora module implementation unit: defines exported entities of module aurora.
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

module aurora.ui;

import std;
import :internal;


namespace aurora {

Font::Font() : data_(std::make_shared<detail::FontData>()) {}

Font::Font(std::string family, float size_dip, FontWeight weight, bool italic)
    : data_(std::make_shared<detail::FontData>()) {
    data_->family = std::move(family);
    data_->size_dip = size_dip;
    data_->weight = weight;
    data_->italic = italic;
}

const std::string& Font::family() const noexcept {
    static const std::string empty;
    return data_ ? data_->family : empty;
}

float Font::size() const noexcept {
    return data_ ? data_->size_dip : 14.0f;
}

FontWeight Font::weight() const noexcept {
    return data_ ? data_->weight : FontWeight::Normal;
}

bool Font::italic() const noexcept {
    return data_ ? data_->italic : false;
}

Font Font::withSize(float size_dip) const {
    return Font(family(), size_dip, weight(), italic());
}

Font Font::withWeight(FontWeight weight) const {
    return Font(family(), size(), weight, italic());
}

Font Font::withItalic(bool is_italic) const {
    return Font(family(), size(), weight(), is_italic);
}

bool Font::operator==(const Font& other) const noexcept {
    if (data_ == other.data_) {
        return true;
    }
    if (!data_ || !other.data_) {
        return false;
    }
    return data_->family == other.data_->family && data_->size_dip == other.data_->size_dip &&
           data_->weight == other.data_->weight && data_->italic == other.data_->italic;
}

Font Font::systemUi(float size_dip) {
    return Font("Segoe UI", size_dip, FontWeight::Normal, false);
}

void* Font::nativeFontHandle() const {
    if (!data_) {
        return nullptr;
    }
    return static_cast<void*>(data_->nativeFont());
}

}  // namespace aurora

namespace aurora::detail {

Gdiplus::Font* FontData::nativeFont() const {
    if (native) {
        return native.get();
    }
    int style = Gdiplus::FontStyleRegular;
    if (italic) {
        style |= Gdiplus::FontStyleItalic;
    }
    if (weight >= FontWeight::SemiBold) {
        style |= Gdiplus::FontStyleBold;
    }

    const std::wstring requested = utf8ToWide(family);
    const wchar_t* candidates[] = {requested.c_str(), L"Segoe UI", L"Microsoft YaHei UI", L"Arial"};
    for (const wchar_t* candidate : candidates) {
        if (candidate == nullptr || candidate[0] == L'\0') {
            continue;
        }
        auto font = std::make_unique<Gdiplus::Font>(candidate, size_dip, style, Gdiplus::UnitPixel);
        if (font->GetLastStatus() == Gdiplus::Ok) {
            native = std::move(font);
            break;
        }
    }
    if (!native) {
        auto fallback = std::make_unique<Gdiplus::Font>(L"Arial", size_dip, style, Gdiplus::UnitPixel);
        if (fallback->GetLastStatus() == Gdiplus::Ok) {
            native = std::move(fallback);
        }
    }
    return native.get();
}

}  // namespace aurora::detail
