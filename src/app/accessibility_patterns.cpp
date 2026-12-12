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
    InvokePatternProvider(Window& window, Widget* widget) : window_(window), widget_(widget) {}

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
        if (auto* toast = dynamic_cast<Toast*>(widget_)) {
            if (!toast->isPresented() || toast->actionText().empty()) return UIA_E_ELEMENTNOTAVAILABLE;
            toast->activateAction();
            return S_OK;
        }
        const Point center = widget_->mapToWindow(widget_->rect().center());
        window_.dispatchMousePress(center);
        window_.dispatchMouseRelease(center);
        return S_OK;
    }

private:
    ~InvokePatternProvider() = default;
    Window& window_;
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
        bool checked = false;
        if (auto* box = dynamic_cast<CheckBox*>(widget_)) {
            checked = box->isChecked();
        } else if (auto* radio = dynamic_cast<RadioButton*>(widget_)) {
            checked = radio->isChecked();
        }
        *state = checked ? ToggleState_On : ToggleState_Off;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE Toggle() override {
        if (attachment_.expired()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (auto* box = dynamic_cast<CheckBox*>(widget_)) {
            box->toggle();
        } else if (auto* radio = dynamic_cast<RadioButton*>(widget_)) {
            radio->setChecked(true);
        } else {
            return UIA_E_ELEMENTNOTAVAILABLE;
        }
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
        if (auto* slider = dynamic_cast<Slider*>(widget_)) {
            slider->setValue(static_cast<float>(value));
            return S_OK;
        }
        if (auto* progress = dynamic_cast<ProgressBar*>(widget_)) {
            progress->setValue(static_cast<float>(value));
            return S_OK;
        }
        return UIA_E_ELEMENTNOTAVAILABLE;
    }
    HRESULT STDMETHODCALLTYPE get_Value(double* value) override {
        if (attachment_.expired()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (value == nullptr) {
            return E_INVALIDARG;
        }
        if (auto* slider = dynamic_cast<Slider*>(widget_)) {
            *value = slider->value();
            return S_OK;
        }
        if (auto* progress = dynamic_cast<ProgressBar*>(widget_)) {
            *value = progress->value();
            return S_OK;
        }
        return UIA_E_ELEMENTNOTAVAILABLE;
    }
    HRESULT STDMETHODCALLTYPE get_Maximum(double* value) override {
        if (attachment_.expired()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (value == nullptr) {
            return E_INVALIDARG;
        }
        if (auto* slider = dynamic_cast<Slider*>(widget_)) {
            *value = slider->maximum();
            return S_OK;
        }
        if (dynamic_cast<ProgressBar*>(widget_) != nullptr) {
            *value = 1.0;
            return S_OK;
        }
        return UIA_E_ELEMENTNOTAVAILABLE;
    }
    HRESULT STDMETHODCALLTYPE get_Minimum(double* value) override {
        if (attachment_.expired()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (value == nullptr) {
            return E_INVALIDARG;
        }
        if (auto* slider = dynamic_cast<Slider*>(widget_)) {
            *value = slider->minimum();
            return S_OK;
        }
        if (dynamic_cast<ProgressBar*>(widget_) != nullptr) {
            *value = 0.0;
            return S_OK;
        }
        return UIA_E_ELEMENTNOTAVAILABLE;
    }
    HRESULT STDMETHODCALLTYPE get_LargeChange(double* value) override {
        if (attachment_.expired()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (value == nullptr) {
            return E_INVALIDARG;
        }
        if (auto* slider = dynamic_cast<Slider*>(widget_)) {
            *value = (slider->maximum() - slider->minimum()) / 10.0;
            return S_OK;
        }
        *value = 0.1;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_SmallChange(double* value) override {
        if (attachment_.expired()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (value == nullptr) {
            return E_INVALIDARG;
        }
        if (auto* slider = dynamic_cast<Slider*>(widget_)) {
            *value = slider->step() > 0.0f ? slider->step() : 1.0;
            return S_OK;
        }
        *value = 0.01;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_IsReadOnly(BOOL* value) override {
        if (attachment_.expired()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (value == nullptr) {
            return E_INVALIDARG;
        }
        *value = dynamic_cast<ProgressBar*>(widget_) != nullptr ? TRUE : FALSE;
        return S_OK;
    }

private:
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
        auto* combo = dynamic_cast<ComboBox*>(widget_);
        if (combo == nullptr || !combo->isEnabled()) {
            return UIA_E_ELEMENTNOTAVAILABLE;
        }
        combo->openPopup();
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE Collapse() override {
        if (attachment_.expired()) return UIA_E_ELEMENTNOTAVAILABLE;
        auto* combo = dynamic_cast<ComboBox*>(widget_);
        if (combo == nullptr || !combo->isEnabled()) {
            return UIA_E_ELEMENTNOTAVAILABLE;
        }
        combo->closePopup();
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_ExpandCollapseState(ExpandCollapseState* state) override {
        if (attachment_.expired()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (state == nullptr) {
            return E_INVALIDARG;
        }
        auto* combo = dynamic_cast<ComboBox*>(widget_);
        *state = combo != nullptr && combo->isPopupOpen() ? ExpandCollapseState_Expanded
                                                         : ExpandCollapseState_Collapsed;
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
        auto* box = dynamic_cast<TextBox*>(widget_);
        if (box == nullptr || value == nullptr) {
            return UIA_E_ELEMENTNOTAVAILABLE;
        }
        if (box->isReadOnly()) {
            return UIA_E_NOTSUPPORTED;
        }
        box->setText(wideToUtf8(std::wstring(value)));
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_Value(BSTR* value) override {
        if (attachment_.expired()) return UIA_E_ELEMENTNOTAVAILABLE;
        auto* box = dynamic_cast<TextBox*>(widget_);
        if (box == nullptr || value == nullptr) {
            return UIA_E_ELEMENTNOTAVAILABLE;
        }
        *value = toBstr(box->text());
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_IsReadOnly(BOOL* read_only) override {
        if (attachment_.expired()) return UIA_E_ELEMENTNOTAVAILABLE;
        auto* box = dynamic_cast<TextBox*>(widget_);
        if (box == nullptr || read_only == nullptr) {
            return UIA_E_ELEMENTNOTAVAILABLE;
        }
        *read_only = box->isReadOnly() ? TRUE : FALSE;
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
    explicit ScrollPatternProvider(Widget* widget) : widget_(widget) {}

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
        auto* view = dynamic_cast<ScrollView*>(widget_);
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
        auto* view = dynamic_cast<ScrollView*>(widget_);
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
        auto* view = dynamic_cast<ScrollView*>(widget_);
        if (view == nullptr || view->content() == nullptr) {
            return {};
        }
        const Size viewport = view->rect().size();
        const Size content = view->content()->sizeHint();
        return {std::max(0.0f, content.width - viewport.width),
                std::max(0.0f, content.height - viewport.height)};
    }

    Point offset() const {
        auto* view = dynamic_cast<ScrollView*>(widget_);
        return view != nullptr ? view->scrollOffset() : Point{};
    }

    static double percent(float maximum, float value) {
        if (maximum <= 0.0f) {
            return -1.0;
        }
        return std::clamp(static_cast<double>(value / maximum * 100.0f), 0.0, 100.0);
    }

    double viewPercent(float maximum, float value, bool horizontal) const {
        auto* view = dynamic_cast<ScrollView*>(widget_);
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
    Widget* widget_ = nullptr;
    std::weak_ptr<int> attachment_ = WindowPrivate::uiaAttachment(widget_);
    std::atomic<ULONG> references_{1};
};


IUnknown* createInvokePatternProvider(Window& window, Widget* widget) {
    return static_cast<IUnknown*>(new InvokePatternProvider(window, widget));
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
IUnknown* createScrollPatternProvider(Widget* widget) {
    return static_cast<IUnknown*>(new ScrollPatternProvider(widget));
}

}  // namespace aurora::detail
