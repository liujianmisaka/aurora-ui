// Aurora UI: UIA text providers (split from accessibility.cpp).
module;

#include <windows.h>
#include <objbase.h>
#include <oleauto.h>
#include <uiautomationcore.h>
#include <uiautomationcoreapi.h>
#pragma warning(push)
#pragma warning(disable : 4471)
#include <uiautomationclient.h>
#pragma warning(pop)

module aurora.ui;

import std;
import :win_window;
import :uia_providers;

namespace aurora::detail {

class TextRangeProvider final : public ITextRangeProvider {
public:
    TextRangeProvider(Window& window, UiaProviderHost& root, Widget* widget, int start, int end)
        : window_(window), root_(root), widget_(widget), start_(start), end_(end) {}

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** object) override {
        if (object == nullptr) {
            return E_INVALIDARG;
        }
        *object = nullptr;
        if (riid == __uuidof(IUnknown) || riid == __uuidof(ITextRangeProvider)) {
            *object = static_cast<ITextRangeProvider*>(this);
        } else {
            return E_NOINTERFACE;
        }
        AddRef();
        return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++references_; }
    ULONG STDMETHODCALLTYPE Release() override {
        const ULONG remaining = --references_;
        if (remaining == 0) {
#pragma warning(suppress : 5205)
            delete this;
        }
        return remaining;
    }
    HRESULT STDMETHODCALLTYPE Clone(ITextRangeProvider** clone) override {
        if (attachment_.expired()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (clone == nullptr) {
            return E_INVALIDARG;
        }
        *clone = new TextRangeProvider(window_, root_, widget_, start_, end_);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE Compare(ITextRangeProvider* range, BOOL* equal) override {
        if (attachment_.expired()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (range == nullptr || equal == nullptr) {
            return E_INVALIDARG;
        }
        auto* other = static_cast<TextRangeProvider*>(range);
        *equal = other->widget_ == widget_ && other->start_ == start_ && other->end_ == end_ ? TRUE
                                                                                           : FALSE;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE CompareEndpoints(TextPatternRangeEndpoint endpoint,
                                                ITextRangeProvider* target_range,
                                                TextPatternRangeEndpoint target_endpoint,
                                                int* result) override {
        if (attachment_.expired()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (target_range == nullptr || result == nullptr) {
            return E_INVALIDARG;
        }
        auto* other = static_cast<TextRangeProvider*>(target_range);
        const int left = endpoint == TextPatternRangeEndpoint_Start ? start_ : end_;
        const int right =
            target_endpoint == TextPatternRangeEndpoint_Start ? other->start_ : other->end_;
        *result = left < right ? -1 : (left > right ? 1 : 0);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE ExpandToEnclosingUnit(TextUnit /*unit*/) override {
        if (attachment_.expired()) return UIA_E_ELEMENTNOTAVAILABLE; return S_OK; }
    HRESULT STDMETHODCALLTYPE FindAttribute(TEXTATTRIBUTEID /*attribute*/, VARIANT /*value*/,
                                            BOOL /*backward*/,
                                            ITextRangeProvider** range) override {
        if (attachment_.expired()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (range == nullptr) {
            return E_INVALIDARG;
        }
        *range = nullptr;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE FindText(BSTR text, BOOL backward, BOOL ignore_case,
                                       ITextRangeProvider** range) override {
        if (attachment_.expired()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (text == nullptr || range == nullptr) {
            return E_INVALIDARG;
        }
        *range = nullptr;
        std::wstring needle(text, ::SysStringLen(text));
        std::wstring haystack = textOfWidget(widget_);
        if (ignore_case != FALSE) {
            std::transform(needle.begin(), needle.end(), needle.begin(),
                           [](wchar_t character) { return static_cast<wchar_t>(::towlower(character)); });
            std::transform(haystack.begin(), haystack.end(), haystack.begin(),
                           [](wchar_t character) { return static_cast<wchar_t>(::towlower(character)); });
        }
        const std::size_t position =
            backward != FALSE ? haystack.rfind(needle) : haystack.find(needle);
        if (position == std::wstring::npos) {
            return S_OK;
        }
        *range = new TextRangeProvider(window_, root_, widget_,
                                       static_cast<int>(position),
                                       static_cast<int>(position + needle.size()));
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetAttributeValue(TEXTATTRIBUTEID /*attribute*/,
                                                VARIANT* value) override {
        if (attachment_.expired()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (value == nullptr) {
            return E_INVALIDARG;
        }
        ::VariantInit(value);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetBoundingRectangles(SAFEARRAY** rectangles) override {
        if (attachment_.expired()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (rectangles == nullptr || widget_ == nullptr) {
            return E_INVALIDARG;
        }
        const Rect bounds = widget_->boundsInWindow();
        const Point screen = window_.contentToScreen(bounds.position());
        const float scale = window_.scale();
        const double values[4] = {screen.x * scale, screen.y * scale, bounds.width * scale,
                                  bounds.height * scale};
        *rectangles = ::SafeArrayCreateVector(VT_R8, 0, 4);
        if (*rectangles == nullptr) {
            return E_OUTOFMEMORY;
        }
        for (LONG index = 0; index < 4; ++index) {
            ::SafeArrayPutElement(*rectangles, &index, const_cast<double*>(&values[index]));
        }
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetEnclosingElement(IRawElementProviderSimple** element) override {
        if (attachment_.expired()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (element == nullptr) {
            return E_INVALIDARG;
        }
        *element = nullptr;
        if (IRawElementProviderFragment* fragment = static_cast<IRawElementProviderFragment*>(root_.widgetFragment(widget_));
            fragment != nullptr) {
            return fragment->QueryInterface(__uuidof(IRawElementProviderSimple),
                                            reinterpret_cast<void**>(element));
        }
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetText(int max_length, BSTR* text) override {
        if (attachment_.expired()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (text == nullptr) {
            return E_INVALIDARG;
        }
        std::wstring content = textOfWidget(widget_);
        const int begin = std::clamp(start_, 0, static_cast<int>(content.size()));
        const int end = std::clamp(end_, begin, static_cast<int>(content.size()));
        std::wstring result = content.substr(static_cast<std::size_t>(begin),
                                             static_cast<std::size_t>(end - begin));
        if (max_length >= 0 && static_cast<int>(result.size()) > max_length) {
            result.resize(static_cast<std::size_t>(max_length));
        }
        *text = ::SysAllocString(result.c_str());
        return *text != nullptr ? S_OK : E_OUTOFMEMORY;
    }
    HRESULT STDMETHODCALLTYPE Move(TextUnit unit, int count, int* moved) override {
        if (attachment_.expired()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (moved == nullptr) {
            return E_INVALIDARG;
        }
        const std::wstring content = textOfWidget(widget_);
        const int length = static_cast<int>(content.size());
        int next_start = start_;
        int next_end = end_;
        if (unit == TextUnit_Character) {
            next_start = std::clamp(start_ + count, 0, length);
            next_end = std::clamp(end_ + count, 0, length);
        } else if (unit == TextUnit_Document) {
            next_start = 0;
            next_end = length;
        }
        *moved = next_start - start_;
        start_ = next_start;
        end_ = next_end;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE MoveEndpointByUnit(TextPatternRangeEndpoint endpoint, TextUnit unit,
                                                  int count, int* moved) override {
        if (attachment_.expired()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (moved == nullptr) {
            return E_INVALIDARG;
        }
        const std::wstring content = textOfWidget(widget_);
        const int length = static_cast<int>(content.size());
        int* target = endpoint == TextPatternRangeEndpoint_Start ? &start_ : &end_;
        int delta = 0;
        if (unit == TextUnit_Character) {
            const int before = *target;
            *target = std::clamp(*target + count, 0, length);
            delta = *target - before;
        } else if (unit == TextUnit_Document) {
            const int before = *target;
            *target = endpoint == TextPatternRangeEndpoint_Start ? 0 : length;
            delta = *target - before;
        }
        *moved = delta;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE MoveEndpointByRange(TextPatternRangeEndpoint endpoint,
                                                   ITextRangeProvider* target_range,
                                                   TextPatternRangeEndpoint target_endpoint) override {
        if (attachment_.expired()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (target_range == nullptr) {
            return E_INVALIDARG;
        }
        auto* other = static_cast<TextRangeProvider*>(target_range);
        const int value =
            target_endpoint == TextPatternRangeEndpoint_Start ? other->start_ : other->end_;
        if (endpoint == TextPatternRangeEndpoint_Start) {
            start_ = value;
        } else {
            end_ = value;
        }
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE Select() override {
        if (attachment_.expired()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (auto* box = dynamic_cast<TextBox*>(widget_); box != nullptr) {
            box->selectRange(start_, end_);
        }
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE AddToSelection() override {
        if (attachment_.expired()) return UIA_E_ELEMENTNOTAVAILABLE; return S_OK; }
    HRESULT STDMETHODCALLTYPE RemoveFromSelection() override {
        if (attachment_.expired()) return UIA_E_ELEMENTNOTAVAILABLE; return S_OK; }
    HRESULT STDMETHODCALLTYPE ScrollIntoView(BOOL /*align_to_top*/) override {
        if (attachment_.expired()) return UIA_E_ELEMENTNOTAVAILABLE; return S_OK; }
    HRESULT STDMETHODCALLTYPE GetChildren(SAFEARRAY** children) override {
        if (attachment_.expired()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (children == nullptr) {
            return E_INVALIDARG;
        }
        *children = ::SafeArrayCreateVector(VT_UNKNOWN, 0, 0);
        return *children != nullptr ? S_OK : E_OUTOFMEMORY;
    }

private:
    ~TextRangeProvider() = default;
    Window& window_;
    UiaProviderHost& root_;
    Widget* widget_ = nullptr;
    std::weak_ptr<int> attachment_ = WindowPrivate::uiaAttachment(widget_);
    int start_ = 0;
    int end_ = 0;
    std::atomic<ULONG> references_{1};
};

class TextProvider final : public ITextProvider {
public:
    TextProvider(Window& window, UiaProviderHost& root, Widget* widget)
        : window_(window), root_(root), widget_(widget) {}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** object) override {
        if (object == nullptr) {
            return E_INVALIDARG;
        }
        *object = nullptr;
        if (riid == __uuidof(IUnknown) || riid == __uuidof(ITextProvider)) {
            *object = static_cast<ITextProvider*>(this);
        } else {
            return E_NOINTERFACE;
        }
        AddRef();
        return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++references_; }
    ULONG STDMETHODCALLTYPE Release() override {
        const ULONG remaining = --references_;
        if (remaining == 0) {
#pragma warning(suppress : 5205)
            delete this;
        }
        return remaining;
    }
    HRESULT STDMETHODCALLTYPE GetSelection(SAFEARRAY** selection) override {
        if (attachment_.expired()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (selection == nullptr) {
            return E_INVALIDARG;
        }
        int start = 0;
        int end = 0;
        if (auto* box = dynamic_cast<TextBox*>(widget_); box != nullptr) {
            start = box->selectionStartIndex();
            end = box->selectionEndIndex();
        } else if (auto* rich = dynamic_cast<RichTextEditor*>(widget_); rich != nullptr) {
            const std::string text = rich->text();
            start = static_cast<int>(
                utf8ToWide(std::string_view(text).substr(
                               0, static_cast<std::size_t>(rich->selectionStart())))
                    .size());
            end = static_cast<int>(
                utf8ToWide(std::string_view(text).substr(
                               0, static_cast<std::size_t>(rich->selectionEnd())))
                    .size());
        }
        *selection = ::SafeArrayCreateVector(VT_UNKNOWN, 0, 1);
        if (*selection == nullptr) {
            return E_OUTOFMEMORY;
        }
        auto* range = new TextRangeProvider(window_, root_, widget_, start, end);
        IUnknown* unknown = static_cast<ITextRangeProvider*>(range);
        LONG index = 0;
        ::SafeArrayPutElement(*selection, &index, unknown);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetVisibleRanges(SAFEARRAY** ranges) override {
        if (attachment_.expired()) return UIA_E_ELEMENTNOTAVAILABLE;
        return documentRangeArray(ranges);
    }
    HRESULT STDMETHODCALLTYPE RangeFromChild(IRawElementProviderSimple* /*child*/,
                                              ITextRangeProvider** range) override {
        if (attachment_.expired()) return UIA_E_ELEMENTNOTAVAILABLE;
        return documentRange(range);
    }
    HRESULT STDMETHODCALLTYPE RangeFromPoint(UiaPoint /*point*/,
                                              ITextRangeProvider** range) override {
        if (attachment_.expired()) return UIA_E_ELEMENTNOTAVAILABLE;
        return documentRange(range);
    }
    HRESULT STDMETHODCALLTYPE get_DocumentRange(ITextRangeProvider** range) override {
        if (attachment_.expired()) return UIA_E_ELEMENTNOTAVAILABLE;
        return documentRange(range);
    }
    HRESULT STDMETHODCALLTYPE get_SupportedTextSelection(
        SupportedTextSelection* selection) override {
        if (attachment_.expired()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (selection == nullptr) {
            return E_INVALIDARG;
        }
        *selection = SupportedTextSelection_Single;
        return S_OK;
    }

private:
    HRESULT documentRange(ITextRangeProvider** range) {
        if (range == nullptr) {
            return E_INVALIDARG;
        }
        const int length = static_cast<int>(textOfWidget(widget_).size());
        *range = new TextRangeProvider(window_, root_, widget_, 0, length);
        return S_OK;
    }
    HRESULT documentRangeArray(SAFEARRAY** ranges) {
        if (ranges == nullptr) {
            return E_INVALIDARG;
        }
        ITextRangeProvider* range = nullptr;
        documentRange(&range);
        *ranges = ::SafeArrayCreateVector(VT_UNKNOWN, 0, 1);
        if (*ranges == nullptr) {
            return E_OUTOFMEMORY;
        }
        IUnknown* unknown = range;
        LONG index = 0;
        ::SafeArrayPutElement(*ranges, &index, unknown);
        return S_OK;
    }
    ~TextProvider() = default;
    Window& window_;
    UiaProviderHost& root_;
    Widget* widget_ = nullptr;
    std::weak_ptr<int> attachment_ = WindowPrivate::uiaAttachment(widget_);
    std::atomic<ULONG> references_{1};
};


IUnknown* createTextProvider(Window& window, UiaProviderHost& root, Widget* widget) {
    return static_cast<IUnknown*>(new TextProvider(window, root, widget));
}

}  // namespace aurora::detail

