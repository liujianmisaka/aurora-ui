// Aurora UI: simple UIA pattern providers (split from accessibility.cpp).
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

namespace {

[[nodiscard]] BSTR toBstr(std::string_view utf8) {
    const std::wstring wide = utf8ToWide(utf8);
    return ::SysAllocStringLen(wide.data(), static_cast<UINT>(wide.size()));
}

}  // namespace

class InvokePatternProvider final : public IInvokeProvider {
public:
    explicit InvokePatternProvider(Widget* widget) : widget_(widget) {}

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** object) override {
        if (object == nullptr) {
            return E_INVALIDARG;
        }
        *object = nullptr;
        if (riid == __uuidof(IUnknown) || riid == __uuidof(IInvokeProvider)) {
            *object = static_cast<IInvokeProvider*>(this);
            AddRef();
            return S_OK;
        }
        return E_NOINTERFACE;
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
    HRESULT STDMETHODCALLTYPE Invoke() override {
        if (attachment_.expired()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (widget_ == nullptr) {
            return UIA_E_ELEMENTNOTAVAILABLE;
        }
        if (!widget_->isEnabled()) return UIA_E_ELEMENTNOTENABLED;
        const auto info = widget_->accessibility();
        if (!info.invoke) return UIA_E_ELEMENTNOTAVAILABLE;
        info.invoke();
        return S_OK;
    }

private:
    ~InvokePatternProvider() = default;
    Widget* widget_ = nullptr;
    std::weak_ptr<int> attachment_ = WindowPrivate::uiaAttachment(widget_);
    std::atomic<ULONG> references_{1};
};

class TogglePatternProvider final : public IToggleProvider {
public:
    explicit TogglePatternProvider(Widget* widget) : widget_(widget) {}

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** object) override {
        if (object == nullptr) {
            return E_INVALIDARG;
        }
        *object = nullptr;
        if (riid == __uuidof(IUnknown) || riid == __uuidof(IToggleProvider)) {
            *object = static_cast<IToggleProvider*>(this);
            AddRef();
            return S_OK;
        }
        return E_NOINTERFACE;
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
    HRESULT STDMETHODCALLTYPE get_ToggleState(ToggleState* state) override {
        if (attachment_.expired()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (state == nullptr) {
            return E_INVALIDARG;
        }
        const auto info = widget_->accessibility();
        if (!info.checked) return UIA_E_ELEMENTNOTAVAILABLE;
        *state = *info.checked ? ToggleState_On : ToggleState_Off;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE Toggle() override {
        if (attachment_.expired()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (!widget_->isEnabled()) return UIA_E_ELEMENTNOTENABLED;
        const auto info = widget_->accessibility();
        if (!info.toggle) return UIA_E_ELEMENTNOTAVAILABLE;
        info.toggle();
        return S_OK;
    }

private:
    ~TogglePatternProvider() = default;
    Widget* widget_ = nullptr;
    std::weak_ptr<int> attachment_ = WindowPrivate::uiaAttachment(widget_);
    std::atomic<ULONG> references_{1};
};

class RangeValuePatternProvider final : public IRangeValueProvider {
public:
    explicit RangeValuePatternProvider(Widget* widget) : widget_(widget) {}

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** object) override {
        if (object == nullptr) {
            return E_INVALIDARG;
        }
        *object = nullptr;
        if (riid == __uuidof(IUnknown) || riid == __uuidof(IRangeValueProvider)) {
            *object = static_cast<IRangeValueProvider*>(this);
            AddRef();
            return S_OK;
        }
        return E_NOINTERFACE;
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
    HRESULT STDMETHODCALLTYPE SetValue(double value) override {
        if (attachment_.expired()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (!widget_->isEnabled()) return UIA_E_ELEMENTNOTENABLED;
        auto range = widget_->accessibility().range;
        if (!range) return UIA_E_ELEMENTNOTAVAILABLE;
        if (!range->set) return UIA_E_NOTSUPPORTED;
        if (!std::isfinite(value) || value < range->minimum || value > range->maximum) return E_INVALIDARG;
        range->set(value);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_Value(double* value) override {
        return read(value, [](const AccessibleRange& range) { return range.value; });
    }
    HRESULT STDMETHODCALLTYPE get_Maximum(double* value) override {
        return read(value, [](const AccessibleRange& range) { return range.maximum; });
    }
    HRESULT STDMETHODCALLTYPE get_Minimum(double* value) override {
        return read(value, [](const AccessibleRange& range) { return range.minimum; });
    }
    HRESULT STDMETHODCALLTYPE get_LargeChange(double* value) override {
        return read(value, [](const AccessibleRange& range) { return (range.maximum - range.minimum) / 10.0; });
    }
    HRESULT STDMETHODCALLTYPE get_SmallChange(double* value) override {
        return read(value, [](const AccessibleRange& range) { return range.step; });
    }
    HRESULT STDMETHODCALLTYPE get_IsReadOnly(BOOL* value) override {
        return read(value, [](const AccessibleRange& range) { return range.set ? FALSE : TRUE; });
    }

private:
    template<class T, class Getter>
    HRESULT read(T* result, Getter getter) const {
        if (attachment_.expired()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (!result) return E_INVALIDARG;
        const auto range = widget_->accessibility().range;
        if (!range) return UIA_E_ELEMENTNOTAVAILABLE;
        *result = getter(*range);
        return S_OK;
    }

    ~RangeValuePatternProvider() = default;
    Widget* widget_ = nullptr;
    std::weak_ptr<int> attachment_ = WindowPrivate::uiaAttachment(widget_);
    std::atomic<ULONG> references_{1};
};

class ExpandCollapsePatternProvider final : public IExpandCollapseProvider {public:
    explicit ExpandCollapsePatternProvider(Widget* widget) : widget_(widget) {}

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** object) override {
        if (object == nullptr) {
            return E_INVALIDARG;
        }
        *object = nullptr;
        if (riid == __uuidof(IUnknown) || riid == __uuidof(IExpandCollapseProvider)) {
            *object = static_cast<IExpandCollapseProvider*>(this);
            AddRef();
            return S_OK;
        }
        return E_NOINTERFACE;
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
    HRESULT STDMETHODCALLTYPE Expand() override {
        if (attachment_.expired()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (!widget_->isEnabled()) return UIA_E_ELEMENTNOTENABLED;
        const auto info = widget_->accessibility();
        if (!info.expand) return UIA_E_ELEMENTNOTAVAILABLE;
        info.expand(true);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE Collapse() override {
        if (attachment_.expired()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (!widget_->isEnabled()) return UIA_E_ELEMENTNOTENABLED;
        const auto info = widget_->accessibility();
        if (!info.expand) return UIA_E_ELEMENTNOTAVAILABLE;
        info.expand(false);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_ExpandCollapseState(ExpandCollapseState* state) override {
        if (attachment_.expired()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (state == nullptr) {
            return E_INVALIDARG;
        }
        const auto info = widget_->accessibility();
        if (!info.expanded) return UIA_E_ELEMENTNOTAVAILABLE;
        *state = *info.expanded ? ExpandCollapseState_Expanded : ExpandCollapseState_Collapsed;
        return S_OK;
    }

private:
    ~ExpandCollapsePatternProvider() = default;
    Widget* widget_ = nullptr;
    std::weak_ptr<int> attachment_ = WindowPrivate::uiaAttachment(widget_);
    std::atomic<ULONG> references_{1};
};

class ValuePatternProvider final : public IValueProvider {
public:
    explicit ValuePatternProvider(Widget* widget) : widget_(widget) {}

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** object) override {
        if (object == nullptr) {
            return E_INVALIDARG;
        }
        *object = nullptr;
        if (riid == __uuidof(IUnknown) || riid == __uuidof(IValueProvider)) {
            *object = static_cast<IValueProvider*>(this);
            AddRef();
            return S_OK;
        }
        return E_NOINTERFACE;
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
    HRESULT STDMETHODCALLTYPE SetValue(LPCWSTR value) override {
        if (attachment_.expired()) return UIA_E_ELEMENTNOTAVAILABLE;
        const auto info = widget_->accessibility();
        if (!widget_->isEnabled()) return UIA_E_ELEMENTNOTENABLED;
        if (!value) return E_INVALIDARG;
        if (!info.set_text) return UIA_E_NOTSUPPORTED;
        info.set_text(wideToUtf8(value));
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_Value(BSTR* value) override {
        if (attachment_.expired()) return UIA_E_ELEMENTNOTAVAILABLE;
        const auto info = widget_->accessibility();
        if (!value) return E_INVALIDARG;
        if (!info.text) return UIA_E_ELEMENTNOTAVAILABLE;
        *value = toBstr(info.text());
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_IsReadOnly(BOOL* read_only) override {
        if (attachment_.expired()) return UIA_E_ELEMENTNOTAVAILABLE;
        const auto info = widget_->accessibility();
        if (!read_only) return E_INVALIDARG;
        *read_only = info.set_text ? FALSE : TRUE;
        return S_OK;
    }

private:
    ~ValuePatternProvider() = default;
    Widget* widget_ = nullptr;
    std::weak_ptr<int> attachment_ = WindowPrivate::uiaAttachment(widget_);
    std::atomic<ULONG> references_{1};
};

class ScrollPatternProvider final : public IScrollProvider {
public:
    explicit ScrollPatternProvider(ScrollView* widget) : widget_(widget) {}

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** object) override {
        if (object == nullptr) {
            return E_INVALIDARG;
        }
        *object = nullptr;
        if (riid == __uuidof(IUnknown) || riid == __uuidof(IScrollProvider)) {
            *object = static_cast<IScrollProvider*>(this);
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

    HRESULT STDMETHODCALLTYPE get_HorizontallyScrollable(BOOL* value) override {
        if (attachment_.expired()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (value == nullptr) {
            return E_INVALIDARG;
        }
        *value = metrics().horizontal_max > 0.0f ? TRUE : FALSE;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_VerticallyScrollable(BOOL* value) override {
        if (attachment_.expired()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (value == nullptr) {
            return E_INVALIDARG;
        }
        *value = metrics().vertical_max > 0.0f ? TRUE : FALSE;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_HorizontalScrollPercent(double* value) override {
        if (attachment_.expired()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (value == nullptr) {
            return E_INVALIDARG;
        }
        *value = percent(metrics().horizontal_max, offset().x);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_VerticalScrollPercent(double* value) override {
        if (attachment_.expired()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (value == nullptr) {
            return E_INVALIDARG;
        }
        *value = percent(metrics().vertical_max, offset().y);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_HorizontalViewSize(double* value) override {
        if (attachment_.expired()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (value == nullptr) {
            return E_INVALIDARG;
        }
        *value = viewPercent(metrics().horizontal_max, offset().x, true);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_VerticalViewSize(double* value) override {
        if (attachment_.expired()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (value == nullptr) {
            return E_INVALIDARG;
        }
        *value = viewPercent(metrics().vertical_max, offset().y, false);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE Scroll(ScrollAmount horizontal_amount,
                                     ScrollAmount vertical_amount) override {
        if (attachment_.expired()) return UIA_E_ELEMENTNOTAVAILABLE;
        auto* view = widget_;
        if (view == nullptr) {
            return UIA_E_ELEMENTNOTAVAILABLE;
        }
        const Metrics current = metrics();
        Point next = offset();
        const float page_x = std::max(1.0f, view->rect().width * 0.8f);
        const float page_y = std::max(1.0f, view->rect().height * 0.8f);
        next.x += scrollAmount(horizontal_amount, page_x);
        next.y += scrollAmount(vertical_amount, page_y);
        next.x = std::clamp(next.x, 0.0f, current.horizontal_max);
        next.y = std::clamp(next.y, 0.0f, current.vertical_max);
        view->setScrollOffset(next);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE SetScrollPercent(double horizontal_percent,
                                               double vertical_percent) override {
        if (attachment_.expired()) return UIA_E_ELEMENTNOTAVAILABLE;
        auto* view = widget_;
        if (view == nullptr) {
            return UIA_E_ELEMENTNOTAVAILABLE;
        }
        const Metrics current = metrics();
        const auto resolve = [](double value, float maximum) {
            if (value < 0.0) {
                return -1.0f;
            }
            return maximum * static_cast<float>(std::clamp(value, 0.0, 100.0) / 100.0);
        };
        view->setScrollOffset({resolve(horizontal_percent, current.horizontal_max),
                               resolve(vertical_percent, current.vertical_max)});
        return S_OK;
    }

private:
    struct Metrics {
        float horizontal_max = 0.0f;
        float vertical_max = 0.0f;
    };

    Metrics metrics() const {
        auto* view = widget_;
        if (view == nullptr || view->content() == nullptr) {
            return {};
        }
        const Size viewport = view->rect().size();
        const Size content = view->content()->sizeHint();
        return {std::max(0.0f, content.width - viewport.width),
                std::max(0.0f, content.height - viewport.height)};
    }

    Point offset() const {
        auto* view = widget_;
        return view != nullptr ? view->scrollOffset() : Point{};
    }

    static double percent(float maximum, float value) {
        if (maximum <= 0.0f) {
            return -1.0;
        }
        return std::clamp(static_cast<double>(value / maximum * 100.0f), 0.0, 100.0);
    }

    double viewPercent(float maximum, float value, bool horizontal) const {
        auto* view = widget_;
        (void)horizontal;
        if (view == nullptr || maximum <= 0.0f) {
            return 100.0;
        }
        const float viewport = horizontal ? view->rect().width : view->rect().height;
        const float content = viewport + maximum;
        const float visible = std::clamp(viewport / std::max(content, 1.0f) * 100.0f, 0.0f, 100.0f);
        (void)value;
        return static_cast<double>(visible);
    }

    static float scrollAmount(ScrollAmount amount, float page) {
        switch (amount) {
            case ScrollAmount_LargeDecrement:
                return -page;
            case ScrollAmount_SmallDecrement:
                return -std::max(1.0f, page / 8.0f);
            case ScrollAmount_LargeIncrement:
                return page;
            case ScrollAmount_SmallIncrement:
                return std::max(1.0f, page / 8.0f);
            default:
                return 0.0f;
        }
    }

    ~ScrollPatternProvider() = default;
    ScrollView* widget_ = nullptr;
    std::weak_ptr<int> attachment_ = WindowPrivate::uiaAttachment(widget_);
    std::atomic<ULONG> references_{1};
};


IUnknown* createInvokePatternProvider(Widget* widget) {
    return static_cast<IUnknown*>(new InvokePatternProvider(widget));
}
IUnknown* createTogglePatternProvider(Widget* widget) {
    return static_cast<IUnknown*>(new TogglePatternProvider(widget));
}
IUnknown* createRangeValuePatternProvider(Widget* widget) {
    return static_cast<IUnknown*>(new RangeValuePatternProvider(widget));
}
IUnknown* createExpandCollapsePatternProvider(Widget* widget) {
    return static_cast<IUnknown*>(new ExpandCollapsePatternProvider(widget));
}
IUnknown* createValuePatternProvider(Widget* widget) {
    return static_cast<IUnknown*>(new ValuePatternProvider(widget));
}
IUnknown* createScrollPatternProvider(ScrollView* widget) {
    return static_cast<IUnknown*>(new ScrollPatternProvider(widget));
}

}  // namespace aurora::detail
