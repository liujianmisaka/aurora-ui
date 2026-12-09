// Aurora module implementation unit: UI Automation providers for the top-level
// Window and its Widget tree. Each visible Widget becomes a fragment with Name,
// ControlType, Bounds, Enabled and focus state. Control patterns (Invoke/Value)
// are intentionally left for the next P0 slice.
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

module aurora;

import std;
import :internal;

namespace aurora::detail {

namespace {

[[nodiscard]] BSTR toBstr(std::string_view utf8) {
    const std::wstring wide = utf8ToWide(utf8);
    return ::SysAllocStringLen(wide.data(), static_cast<UINT>(wide.size()));
}

[[nodiscard]] BSTR toBstr(const std::wstring& wide) {
    return ::SysAllocStringLen(wide.data(), static_cast<UINT>(wide.size()));
}

[[nodiscard]] int controlTypeForClass(std::string_view class_name) {
    if (class_name == "Button") {
        return UIA_ButtonControlTypeId;
    }
    if (class_name == "CheckBox") {
        return UIA_CheckBoxControlTypeId;
    }
    if (class_name == "RadioButton") {
        return UIA_RadioButtonControlTypeId;
    }
    if (class_name == "TextBox") {
        return UIA_EditControlTypeId;
    }
    if (class_name == "ComboBox") {
        return UIA_ComboBoxControlTypeId;
    }
    if (class_name == "ListBox") {
        return UIA_ListControlTypeId;
    }
    if (class_name == "TableView") {
        return UIA_TableControlTypeId;
    }
    if (class_name == "TreeView") {
        return UIA_TreeControlTypeId;
    }
    if (class_name == "TabView") {
        return UIA_TabControlTypeId;
    }
    if (class_name == "Slider") {
        return UIA_SliderControlTypeId;
    }
    if (class_name == "ProgressBar") {
        return UIA_ProgressBarControlTypeId;
    }
    if (class_name == "Label") {
        return UIA_TextControlTypeId;
    }
    if (class_name == "MenuBar") {
        return UIA_MenuBarControlTypeId;
    }
    if (class_name == "GroupBox" || class_name == "Panel") {
        return UIA_GroupControlTypeId;
    }
    if (class_name == "StatusBar") {
        return UIA_StatusBarControlTypeId;
    }
    return UIA_PaneControlTypeId;
}

[[nodiscard]] std::vector<Widget*> visibleChildren(Widget& widget) {
    std::vector<Widget*> result;
    for (Widget* child : widget.children()) {
        if (child != nullptr && child->isVisible()) {
            result.push_back(child);
        }
    }
    return result;
}

}  // namespace

class WidgetUiaProvider;
class WindowUiaProvider;

namespace {

std::mutex g_provider_registry_mutex;
std::unordered_map<Window*, WindowUiaProvider*> g_provider_registry;

}  // namespace

class WindowUiaProvider final : public IRawElementProviderSimple,
                                public IRawElementProviderFragment,
                                public IRawElementProviderFragmentRoot {
public:
    explicit WindowUiaProvider(Window& window)
        : window_(window), hwnd_(static_cast<HWND>(window.nativeHandle())) {}

    // IUnknown
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** object) override {
        if (object == nullptr) {
            return E_INVALIDARG;
        }
        *object = nullptr;
        if (riid == __uuidof(IUnknown)) {
            *object = static_cast<IUnknown*>(static_cast<IRawElementProviderSimple*>(this));
        } else if (riid == __uuidof(IRawElementProviderSimple)) {
            *object = static_cast<IRawElementProviderSimple*>(this);
        } else if (riid == __uuidof(IRawElementProviderFragment)) {
            *object = static_cast<IRawElementProviderFragment*>(this);
        } else if (riid == __uuidof(IRawElementProviderFragmentRoot)) {
            *object = static_cast<IRawElementProviderFragmentRoot*>(this);
        } else {
            return E_NOINTERFACE;
        }
        AddRef();
        return S_OK;
    }

    ULONG STDMETHODCALLTYPE AddRef() override {
        return ++references_;
    }

    ULONG STDMETHODCALLTYPE Release() override {
        const ULONG remaining = --references_;
        if (remaining == 0) {
            for (auto& [widget, provider] : widget_providers_) {
                (void)widget;
                static_cast<IUnknown*>(provider)->Release();
            }
            widget_providers_.clear();
#pragma warning(suppress : 5205)
            delete this;
        }
        return remaining;
    }

    // IRawElementProviderSimple
    HRESULT STDMETHODCALLTYPE get_ProviderOptions(ProviderOptions* options) override {
        if (options == nullptr) {
            return E_INVALIDARG;
        }
        *options = ProviderOptions_ServerSideProvider;
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE GetPatternProvider(PATTERNID /*pattern_id*/, IUnknown** provider) override {
        if (provider == nullptr) {
            return E_INVALIDARG;
        }
        *provider = nullptr;
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE GetPropertyValue(PROPERTYID property_id, VARIANT* value) override {
        if (value == nullptr) {
            return E_INVALIDARG;
        }
        ::VariantInit(value);
        switch (property_id) {
            case UIA_NamePropertyId:
                value->vt = VT_BSTR;
                value->bstrVal = toBstr(window_.title());
                return S_OK;
            case UIA_ControlTypePropertyId:
                value->vt = VT_I4;
                value->lVal = UIA_WindowControlTypeId;
                return S_OK;
            case UIA_IsEnabledPropertyId:
                value->vt = VT_BOOL;
                value->boolVal = VARIANT_TRUE;
                return S_OK;
            case UIA_IsControlElementPropertyId:
            case UIA_IsContentElementPropertyId:
                value->vt = VT_BOOL;
                value->boolVal = VARIANT_TRUE;
                return S_OK;
            case UIA_IsKeyboardFocusablePropertyId:
                value->vt = VT_BOOL;
                value->boolVal = VARIANT_TRUE;
                return S_OK;
            case UIA_ProcessIdPropertyId:
                value->vt = VT_I4;
                value->lVal = static_cast<LONG>(::GetCurrentProcessId());
                return S_OK;
            case UIA_NativeWindowHandlePropertyId:
                value->vt = VT_I4;
                value->lVal = static_cast<LONG>(reinterpret_cast<LONG_PTR>(hwnd_));
                return S_OK;
            case UIA_BoundingRectanglePropertyId: {
                RECT rect{};
                if (hwnd_ == nullptr || ::GetWindowRect(hwnd_, &rect) == FALSE) {
                    return S_OK;
                }
                SAFEARRAY* array = ::SafeArrayCreateVector(VT_R8, 0, 4);
                if (array == nullptr) {
                    return E_OUTOFMEMORY;
                }
                const double values[4] = {
                    static_cast<double>(rect.left), static_cast<double>(rect.top),
                    static_cast<double>(rect.right - rect.left),
                    static_cast<double>(rect.bottom - rect.top)};
                for (LONG index = 0; index < 4; ++index) {
                    ::SafeArrayPutElement(array, &index, const_cast<double*>(&values[index]));
                }
                value->vt = VT_ARRAY | VT_R8;
                value->parray = array;
                return S_OK;
            }
            default:
                return S_OK;
        }
    }

    HRESULT STDMETHODCALLTYPE get_HostRawElementProvider(IRawElementProviderSimple** provider) override {
        if (provider == nullptr) {
            return E_INVALIDARG;
        }
        // A fragment root must not expose the native HWND provider; otherwise
        // UIA merges the native title-bar/child tree with our fragment tree.
        *provider = nullptr;
        return S_OK;
    }

    // IRawElementProviderFragment
    HRESULT STDMETHODCALLTYPE Navigate(NavigateDirection direction,
                                       IRawElementProviderFragment** fragment) override {
        if (fragment == nullptr) {
            return E_INVALIDARG;
        }
        *fragment = nullptr;
        switch (direction) {
            case NavigateDirection_FirstChild:
            case NavigateDirection_LastChild:
                if (window_.content().isVisible()) {
                    *fragment = static_cast<IRawElementProviderFragment*>(
                        providerForWidget(&window_.content()));
                    if (*fragment != nullptr) {
                        (*fragment)->AddRef();
                    }
                }
                return S_OK;
            default:
                return S_OK;
        }
    }

    HRESULT STDMETHODCALLTYPE GetRuntimeId(SAFEARRAY** runtime_id) override {
        if (runtime_id == nullptr) {
            return E_INVALIDARG;
        }
        *runtime_id = ::SafeArrayCreateVector(VT_I4, 0, 2);
        if (*runtime_id == nullptr) {
            return E_OUTOFMEMORY;
        }
        LONG index = 0;
        int value = UiaAppendRuntimeId;
        ::SafeArrayPutElement(*runtime_id, &index, &value);
        index = 1;
        value = static_cast<int>(reinterpret_cast<std::intptr_t>(hwnd_));
        ::SafeArrayPutElement(*runtime_id, &index, &value);
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE get_BoundingRectangle(UiaRect* rect) override {
        if (rect == nullptr) {
            return E_INVALIDARG;
        }
        RECT native_rect{};
        if (hwnd_ == nullptr || ::GetWindowRect(hwnd_, &native_rect) == FALSE) {
            return S_OK;
        }
        rect->left = native_rect.left;
        rect->top = native_rect.top;
        rect->width = native_rect.right - native_rect.left;
        rect->height = native_rect.bottom - native_rect.top;
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE GetEmbeddedFragmentRoots(SAFEARRAY** roots) override {
        if (roots == nullptr) {
            return E_INVALIDARG;
        }
        *roots = nullptr;
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE SetFocus() override {
        if (hwnd_ != nullptr) {
            ::SetFocus(hwnd_);
        }
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE get_FragmentRoot(IRawElementProviderFragmentRoot** root) override {
        if (root == nullptr) {
            return E_INVALIDARG;
        }
        *root = this;
        AddRef();
        return S_OK;
    }

    // IRawElementProviderFragmentRoot
    HRESULT STDMETHODCALLTYPE ElementProviderFromPoint(double x, double y,
                                                       IRawElementProviderFragment** fragment) override {
        if (fragment == nullptr) {
            return E_INVALIDARG;
        }
        *fragment = nullptr;
        RECT rect{};
        if (hwnd_ != nullptr && ::GetWindowRect(hwnd_, &rect) != FALSE &&
            x >= rect.left && x < rect.right && y >= rect.top && y < rect.bottom) {
            *fragment = this;
            AddRef();
        }
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE GetFocus(IRawElementProviderFragment** fragment) override {
        if (fragment == nullptr) {
            return E_INVALIDARG;
        }
        *fragment = nullptr;
        Widget* focus = window_.focusWidget();
        if (focus != nullptr) {
            *fragment = static_cast<IRawElementProviderFragment*>(providerForWidget(focus));
            if (*fragment != nullptr) {
                (*fragment)->AddRef();
            }
        }
        return S_OK;
    }

    [[nodiscard]] Window& window() noexcept { return window_; }
    [[nodiscard]] IRawElementProviderFragment* providerForWidget(Widget* widget);

private:
    ~WindowUiaProvider() = default;

    Window& window_;
    HWND hwnd_ = nullptr;
    std::atomic<ULONG> references_{1};
    std::mutex provider_mutex_;
    std::unordered_map<Widget*, IRawElementProviderFragment*> widget_providers_;
};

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
        if (widget_ == nullptr) {
            return UIA_E_ELEMENTNOTAVAILABLE;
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
        if (value == nullptr) {
            return E_INVALIDARG;
        }
        *value = dynamic_cast<ProgressBar*>(widget_) != nullptr ? TRUE : FALSE;
        return S_OK;
    }

private:
    ~RangeValuePatternProvider() = default;
    Widget* widget_ = nullptr;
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
        auto* combo = dynamic_cast<ComboBox*>(widget_);
        if (combo == nullptr || !combo->isEnabled()) {
            return UIA_E_ELEMENTNOTAVAILABLE;
        }
        combo->openPopup();
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE Collapse() override {
        auto* combo = dynamic_cast<ComboBox*>(widget_);
        if (combo == nullptr || !combo->isEnabled()) {
            return UIA_E_ELEMENTNOTAVAILABLE;
        }
        combo->closePopup();
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_ExpandCollapseState(ExpandCollapseState* state) override {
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
        auto* box = dynamic_cast<TextBox*>(widget_);
        if (box == nullptr || value == nullptr) {
            return UIA_E_ELEMENTNOTAVAILABLE;
        }
        *value = toBstr(box->text());
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_IsReadOnly(BOOL* read_only) override {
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
        if (value == nullptr) {
            return E_INVALIDARG;
        }
        *value = metrics().horizontal_max > 0.0f ? TRUE : FALSE;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_VerticallyScrollable(BOOL* value) override {
        if (value == nullptr) {
            return E_INVALIDARG;
        }
        *value = metrics().vertical_max > 0.0f ? TRUE : FALSE;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_HorizontalScrollPercent(double* value) override {
        if (value == nullptr) {
            return E_INVALIDARG;
        }
        *value = percent(metrics().horizontal_max, offset().x);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_VerticalScrollPercent(double* value) override {
        if (value == nullptr) {
            return E_INVALIDARG;
        }
        *value = percent(metrics().vertical_max, offset().y);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_HorizontalViewSize(double* value) override {
        if (value == nullptr) {
            return E_INVALIDARG;
        }
        *value = viewPercent(metrics().horizontal_max, offset().x, true);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_VerticalViewSize(double* value) override {
        if (value == nullptr) {
            return E_INVALIDARG;
        }
        *value = viewPercent(metrics().vertical_max, offset().y, false);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE Scroll(ScrollAmount horizontal_amount,
                                     ScrollAmount vertical_amount) override {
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
    std::atomic<ULONG> references_{1};
};

class ListBoxItemProvider final : public IRawElementProviderSimple,
                                  public IRawElementProviderFragment,
                                  public ISelectionItemProvider {
public:
    ListBoxItemProvider(Window& window, WindowUiaProvider& root, ListBox* list, int index)
        : window_(window), root_(root), list_(list), index_(index) {}

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** object) override {
        if (object == nullptr) {
            return E_INVALIDARG;
        }
        *object = nullptr;
        if (riid == __uuidof(IUnknown)) {
            *object = static_cast<IUnknown*>(static_cast<IRawElementProviderSimple*>(this));
        } else if (riid == __uuidof(IRawElementProviderSimple)) {
            *object = static_cast<IRawElementProviderSimple*>(this);
        } else if (riid == __uuidof(IRawElementProviderFragment)) {
            *object = static_cast<IRawElementProviderFragment*>(this);
        } else if (riid == __uuidof(ISelectionItemProvider)) {
            *object = static_cast<ISelectionItemProvider*>(this);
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

    HRESULT STDMETHODCALLTYPE get_ProviderOptions(ProviderOptions* options) override {
        if (options == nullptr) {
            return E_INVALIDARG;
        }
        *options = ProviderOptions_ServerSideProvider;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetPatternProvider(PATTERNID pattern_id,
                                                 IUnknown** provider) override {
        if (provider == nullptr) {
            return E_INVALIDARG;
        }
        *provider = nullptr;
        if (pattern_id == UIA_SelectionItemPatternId) {
            *provider = static_cast<ISelectionItemProvider*>(this);
            AddRef();
        }
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetPropertyValue(PROPERTYID property_id, VARIANT* value) override {
        if (value == nullptr || list_ == nullptr) {
            return E_INVALIDARG;
        }
        ::VariantInit(value);
        switch (property_id) {
            case UIA_NamePropertyId:
                value->vt = VT_BSTR;
                value->bstrVal = toBstr(list_->items()[static_cast<std::size_t>(index_)]);
                return S_OK;
            case UIA_ControlTypePropertyId:
                value->vt = VT_I4;
                value->lVal = UIA_ListItemControlTypeId;
                return S_OK;
            case UIA_SelectionItemIsSelectedPropertyId:
                value->vt = VT_BOOL;
                value->boolVal = list_->currentIndex() == index_ ? VARIANT_TRUE : VARIANT_FALSE;
                return S_OK;
            case UIA_IsEnabledPropertyId:
                value->vt = VT_BOOL;
                value->boolVal = list_->isEnabled() ? VARIANT_TRUE : VARIANT_FALSE;
                return S_OK;
            case UIA_IsOffscreenPropertyId:
                value->vt = VT_BOOL;
                value->boolVal = list_->isVisible() ? VARIANT_FALSE : VARIANT_TRUE;
                return S_OK;
            case UIA_BoundingRectanglePropertyId: {
                const Rect item = list_->itemRect(index_);
                const Rect list_bounds = list_->boundsInWindow();
                const Point screen =
                    window_.contentToScreen({list_bounds.x + item.x, list_bounds.y + item.y});
                const float scale = window_.scale();
                const double values[4] = {screen.x * scale, screen.y * scale, item.width * scale,
                                          item.height * scale};
                SAFEARRAY* array = ::SafeArrayCreateVector(VT_R8, 0, 4);
                if (array == nullptr) {
                    return E_OUTOFMEMORY;
                }
                for (LONG index = 0; index < 4; ++index) {
                    ::SafeArrayPutElement(array, &index, const_cast<double*>(&values[index]));
                }
                value->vt = VT_ARRAY | VT_R8;
                value->parray = array;
                return S_OK;
            }
            default:
                return S_OK;
        }
    }
    HRESULT STDMETHODCALLTYPE get_HostRawElementProvider(
        IRawElementProviderSimple** provider) override {
        if (provider == nullptr) {
            return E_INVALIDARG;
        }
        *provider = nullptr;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE Navigate(NavigateDirection direction,
                                       IRawElementProviderFragment** fragment) override {
        if (fragment == nullptr || list_ == nullptr) {
            return E_INVALIDARG;
        }
        *fragment = nullptr;
        if (direction == NavigateDirection_Parent) {
            *fragment = root_.providerForWidget(list_);
        } else if (direction == NavigateDirection_NextSibling && index_ + 1 < list_->count()) {
            *fragment = new ListBoxItemProvider(window_, root_, list_, index_ + 1);
        } else if (direction == NavigateDirection_PreviousSibling && index_ > 0) {
            *fragment = new ListBoxItemProvider(window_, root_, list_, index_ - 1);
        }
        if (*fragment != nullptr) {
            (*fragment)->AddRef();
        }
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetRuntimeId(SAFEARRAY** runtime_id) override {
        if (runtime_id == nullptr) {
            return E_INVALIDARG;
        }
        *runtime_id = ::SafeArrayCreateVector(VT_I4, 0, 3);
        if (*runtime_id == nullptr) {
            return E_OUTOFMEMORY;
        }
        LONG position = 0;
        int value = UiaAppendRuntimeId;
        ::SafeArrayPutElement(*runtime_id, &position, &value);
        position = 1;
        value = static_cast<int>(reinterpret_cast<std::intptr_t>(list_));
        ::SafeArrayPutElement(*runtime_id, &position, &value);
        position = 2;
        value = index_;
        ::SafeArrayPutElement(*runtime_id, &position, &value);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_BoundingRectangle(UiaRect* rect) override {
        if (rect == nullptr || list_ == nullptr) {
            return E_INVALIDARG;
        }
        const Rect item = list_->itemRect(index_);
        const Rect list_bounds = list_->boundsInWindow();
        const Point screen =
            window_.contentToScreen({list_bounds.x + item.x, list_bounds.y + item.y});
        const float scale = window_.scale();
        rect->left = screen.x * scale;
        rect->top = screen.y * scale;
        rect->width = item.width * scale;
        rect->height = item.height * scale;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetEmbeddedFragmentRoots(SAFEARRAY** roots) override {
        if (roots == nullptr) {
            return E_INVALIDARG;
        }
        *roots = nullptr;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE SetFocus() override {
        if (list_ != nullptr) {
            list_->setFocus();
        }
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_FragmentRoot(
        IRawElementProviderFragmentRoot** root) override {
        if (root == nullptr) {
            return E_INVALIDARG;
        }
        root_.get_FragmentRoot(root);
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE Select() override {
        if (list_ == nullptr) {
            return UIA_E_ELEMENTNOTAVAILABLE;
        }
        list_->setCurrentIndex(index_);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE AddToSelection() override { return Select(); }
    HRESULT STDMETHODCALLTYPE RemoveFromSelection() override {
        if (list_ == nullptr) {
            return UIA_E_ELEMENTNOTAVAILABLE;
        }
        if (list_->currentIndex() == index_) {
            list_->setCurrentIndex(-1);
        }
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_IsSelected(BOOL* selected) override {
        if (selected == nullptr || list_ == nullptr) {
            return E_INVALIDARG;
        }
        *selected = list_->currentIndex() == index_ ? TRUE : FALSE;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_SelectionContainer(
        IRawElementProviderSimple** container) override {
        if (container == nullptr || list_ == nullptr) {
            return E_INVALIDARG;
        }
        *container = nullptr;
        if (IRawElementProviderFragment* fragment = root_.providerForWidget(list_);
            fragment != nullptr) {
            return fragment->QueryInterface(__uuidof(IRawElementProviderSimple),
                                            reinterpret_cast<void**>(container));
        }
        return S_OK;
    }

private:
    ~ListBoxItemProvider() = default;
    Window& window_;
    WindowUiaProvider& root_;
    ListBox* list_ = nullptr;
    int index_ = 0;
    std::atomic<ULONG> references_{1};
};

class ListBoxSelectionProvider final : public ISelectionProvider {
public:
    ListBoxSelectionProvider(Window& window, WindowUiaProvider& root, ListBox* list)
        : window_(window), root_(root), list_(list) {}

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** object) override {
        if (object == nullptr) {
            return E_INVALIDARG;
        }
        *object = nullptr;
        if (riid == __uuidof(IUnknown) || riid == __uuidof(ISelectionProvider)) {
            *object = static_cast<ISelectionProvider*>(this);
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
        if (selection == nullptr || list_ == nullptr) {
            return E_INVALIDARG;
        }
        const int current = list_->currentIndex();
        const LONG count = current >= 0 ? 1 : 0;
        *selection = ::SafeArrayCreateVector(VT_UNKNOWN, 0, count);
        if (*selection == nullptr) {
            return E_OUTOFMEMORY;
        }
        if (count == 1) {
            auto* item = new ListBoxItemProvider(window_, root_, list_, current);
            IUnknown* unknown = static_cast<IRawElementProviderSimple*>(item);
            LONG index = 0;
            ::SafeArrayPutElement(*selection, &index, unknown);
        }
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_CanSelectMultiple(BOOL* value) override {
        if (value == nullptr) {
            return E_INVALIDARG;
        }
        *value = FALSE;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_IsSelectionRequired(BOOL* value) override {
        if (value == nullptr) {
            return E_INVALIDARG;
        }
        *value = TRUE;
        return S_OK;
    }

private:
    ~ListBoxSelectionProvider() = default;
    Window& window_;
    WindowUiaProvider& root_;
    ListBox* list_ = nullptr;
    std::atomic<ULONG> references_{1};
};

class TableRowProvider final : public IRawElementProviderSimple,
                               public IRawElementProviderFragment,
                               public ISelectionItemProvider {
public:
    TableRowProvider(Window& window, WindowUiaProvider& root, TableView* table, int row)
        : window_(window), root_(root), table_(table), row_(row) {}

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** object) override {
        if (object == nullptr) {
            return E_INVALIDARG;
        }
        *object = nullptr;
        if (riid == __uuidof(IUnknown)) {
            *object = static_cast<IUnknown*>(static_cast<IRawElementProviderSimple*>(this));
        } else if (riid == __uuidof(IRawElementProviderSimple)) {
            *object = static_cast<IRawElementProviderSimple*>(this);
        } else if (riid == __uuidof(IRawElementProviderFragment)) {
            *object = static_cast<IRawElementProviderFragment*>(this);
        } else if (riid == __uuidof(ISelectionItemProvider)) {
            *object = static_cast<ISelectionItemProvider*>(this);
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
    HRESULT STDMETHODCALLTYPE get_ProviderOptions(ProviderOptions* options) override {
        if (options == nullptr) {
            return E_INVALIDARG;
        }
        *options = ProviderOptions_ServerSideProvider;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetPatternProvider(PATTERNID pattern_id,
                                                 IUnknown** provider) override {
        if (provider == nullptr) {
            return E_INVALIDARG;
        }
        *provider = nullptr;
        if (pattern_id == UIA_SelectionItemPatternId) {
            *provider = static_cast<ISelectionItemProvider*>(this);
            AddRef();
        }
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetPropertyValue(PROPERTYID property_id, VARIANT* value) override {
        if (value == nullptr || table_ == nullptr) {
            return E_INVALIDARG;
        }
        ::VariantInit(value);
        switch (property_id) {
            case UIA_NamePropertyId:
                value->vt = VT_BSTR;
                value->bstrVal = toBstr(rowName());
                return S_OK;
            case UIA_ControlTypePropertyId:
                value->vt = VT_I4;
                value->lVal = UIA_DataItemControlTypeId;
                return S_OK;
            case UIA_SelectionItemIsSelectedPropertyId:
                value->vt = VT_BOOL;
                value->boolVal = table_->currentRow() == row_ ? VARIANT_TRUE : VARIANT_FALSE;
                return S_OK;
            case UIA_IsEnabledPropertyId:
                value->vt = VT_BOOL;
                value->boolVal = table_->isEnabled() ? VARIANT_TRUE : VARIANT_FALSE;
                return S_OK;
            case UIA_IsOffscreenPropertyId:
                value->vt = VT_BOOL;
                value->boolVal = table_->rowRect(row_).isEmpty() ? VARIANT_TRUE : VARIANT_FALSE;
                return S_OK;
            case UIA_BoundingRectanglePropertyId: {
                const Rect bounds = table_->boundsInWindow();
                const Rect row = table_->rowRect(row_);
                const Point screen = window_.contentToScreen({bounds.x + row.x, bounds.y + row.y});
                const float scale = window_.scale();
                const double values[4] = {screen.x * scale, screen.y * scale, row.width * scale,
                                          row.height * scale};
                SAFEARRAY* array = ::SafeArrayCreateVector(VT_R8, 0, 4);
                if (array == nullptr) {
                    return E_OUTOFMEMORY;
                }
                for (LONG index = 0; index < 4; ++index) {
                    ::SafeArrayPutElement(array, &index, const_cast<double*>(&values[index]));
                }
                value->vt = VT_ARRAY | VT_R8;
                value->parray = array;
                return S_OK;
            }
            default:
                return S_OK;
        }
    }
    HRESULT STDMETHODCALLTYPE get_HostRawElementProvider(
        IRawElementProviderSimple** provider) override {
        if (provider == nullptr) {
            return E_INVALIDARG;
        }
        *provider = nullptr;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE Navigate(NavigateDirection direction,
                                       IRawElementProviderFragment** fragment) override {
        if (fragment == nullptr || table_ == nullptr) {
            return E_INVALIDARG;
        }
        *fragment = nullptr;
        if (direction == NavigateDirection_Parent) {
            *fragment = root_.providerForWidget(table_);
        } else if (direction == NavigateDirection_NextSibling && table_->model() != nullptr &&
                   row_ + 1 < table_->model()->rowCount()) {
            *fragment = new TableRowProvider(window_, root_, table_, row_ + 1);
        } else if (direction == NavigateDirection_PreviousSibling && row_ > 0) {
            *fragment = new TableRowProvider(window_, root_, table_, row_ - 1);
        }
        if (*fragment != nullptr) {
            (*fragment)->AddRef();
        }
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetRuntimeId(SAFEARRAY** runtime_id) override {
        if (runtime_id == nullptr) {
            return E_INVALIDARG;
        }
        *runtime_id = ::SafeArrayCreateVector(VT_I4, 0, 3);
        if (*runtime_id == nullptr) {
            return E_OUTOFMEMORY;
        }
        LONG position = 0;
        int value = UiaAppendRuntimeId;
        ::SafeArrayPutElement(*runtime_id, &position, &value);
        position = 1;
        value = static_cast<int>(reinterpret_cast<std::intptr_t>(table_));
        ::SafeArrayPutElement(*runtime_id, &position, &value);
        position = 2;
        value = row_;
        ::SafeArrayPutElement(*runtime_id, &position, &value);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_BoundingRectangle(UiaRect* rect) override {
        if (rect == nullptr || table_ == nullptr) {
            return E_INVALIDARG;
        }
        const Rect bounds = table_->boundsInWindow();
        const Rect row = table_->rowRect(row_);
        const Point screen = window_.contentToScreen({bounds.x + row.x, bounds.y + row.y});
        const float scale = window_.scale();
        rect->left = screen.x * scale;
        rect->top = screen.y * scale;
        rect->width = row.width * scale;
        rect->height = row.height * scale;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetEmbeddedFragmentRoots(SAFEARRAY** roots) override {
        if (roots == nullptr) {
            return E_INVALIDARG;
        }
        *roots = nullptr;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE SetFocus() override {
        if (table_ != nullptr) {
            table_->setFocus();
        }
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_FragmentRoot(
        IRawElementProviderFragmentRoot** root) override {
        if (root == nullptr) {
            return E_INVALIDARG;
        }
        root_.get_FragmentRoot(root);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE Select() override {
        if (table_ == nullptr) {
            return UIA_E_ELEMENTNOTAVAILABLE;
        }
        table_->setCurrentRow(row_);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE AddToSelection() override { return Select(); }
    HRESULT STDMETHODCALLTYPE RemoveFromSelection() override {
        if (table_ != nullptr && table_->currentRow() == row_) {
            table_->setCurrentRow(-1);
        }
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_IsSelected(BOOL* selected) override {
        if (selected == nullptr || table_ == nullptr) {
            return E_INVALIDARG;
        }
        *selected = table_->currentRow() == row_ ? TRUE : FALSE;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_SelectionContainer(
        IRawElementProviderSimple** container) override {
        if (container == nullptr || table_ == nullptr) {
            return E_INVALIDARG;
        }
        *container = nullptr;
        if (IRawElementProviderFragment* fragment = root_.providerForWidget(table_);
            fragment != nullptr) {
            return fragment->QueryInterface(__uuidof(IRawElementProviderSimple),
                                            reinterpret_cast<void**>(container));
        }
        return S_OK;
    }

private:
    std::string rowName() const {
        if (table_ == nullptr || table_->model() == nullptr) {
            return "Row";
        }
        const std::string text = table_->model()->cellText(row_, 0);
        return text.empty() ? "Row " + std::to_string(row_) : text;
    }
    ~TableRowProvider() = default;
    Window& window_;
    WindowUiaProvider& root_;
    TableView* table_ = nullptr;
    int row_ = 0;
    std::atomic<ULONG> references_{1};
};

class TableSelectionProvider final : public ISelectionProvider {
public:
    TableSelectionProvider(Window& window, WindowUiaProvider& root, TableView* table)
        : window_(window), root_(root), table_(table) {}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** object) override {
        if (object == nullptr) {
            return E_INVALIDARG;
        }
        *object = nullptr;
        if (riid == __uuidof(IUnknown) || riid == __uuidof(ISelectionProvider)) {
            *object = static_cast<ISelectionProvider*>(this);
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
        if (selection == nullptr || table_ == nullptr) {
            return E_INVALIDARG;
        }
        const int current = table_->currentRow();
        const LONG count = current >= 0 ? 1 : 0;
        *selection = ::SafeArrayCreateVector(VT_UNKNOWN, 0, count);
        if (*selection == nullptr) {
            return E_OUTOFMEMORY;
        }
        if (count == 1) {
            auto* item = new TableRowProvider(window_, root_, table_, current);
            IUnknown* unknown = static_cast<IRawElementProviderSimple*>(item);
            LONG index = 0;
            ::SafeArrayPutElement(*selection, &index, unknown);
        }
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_CanSelectMultiple(BOOL* value) override {
        if (value == nullptr) {
            return E_INVALIDARG;
        }
        *value = FALSE;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_IsSelectionRequired(BOOL* value) override {
        if (value == nullptr) {
            return E_INVALIDARG;
        }
        *value = FALSE;
        return S_OK;
    }

private:
    ~TableSelectionProvider() = default;
    Window& window_;
    WindowUiaProvider& root_;
    TableView* table_ = nullptr;
    std::atomic<ULONG> references_{1};
};

class TreeItemProvider final : public IRawElementProviderSimple,
                               public IRawElementProviderFragment,
                               public ISelectionItemProvider,
                               public IExpandCollapseProvider {
public:
    TreeItemProvider(Window& window, WindowUiaProvider& root, TreeView* tree, TreeNode* node)
        : window_(window), root_(root), tree_(tree), node_(node) {}

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** object) override {
        if (object == nullptr) {
            return E_INVALIDARG;
        }
        *object = nullptr;
        if (riid == __uuidof(IUnknown)) {
            *object = static_cast<IUnknown*>(static_cast<IRawElementProviderSimple*>(this));
        } else if (riid == __uuidof(IRawElementProviderSimple)) {
            *object = static_cast<IRawElementProviderSimple*>(this);
        } else if (riid == __uuidof(IRawElementProviderFragment)) {
            *object = static_cast<IRawElementProviderFragment*>(this);
        } else if (riid == __uuidof(ISelectionItemProvider)) {
            *object = static_cast<ISelectionItemProvider*>(this);
        } else if (riid == __uuidof(IExpandCollapseProvider)) {
            *object = static_cast<IExpandCollapseProvider*>(this);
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
    HRESULT STDMETHODCALLTYPE get_ProviderOptions(ProviderOptions* options) override {
        if (options == nullptr) {
            return E_INVALIDARG;
        }
        *options = ProviderOptions_ServerSideProvider;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetPatternProvider(PATTERNID pattern_id,
                                                 IUnknown** provider) override {
        if (provider == nullptr) {
            return E_INVALIDARG;
        }
        *provider = nullptr;
        if (pattern_id == UIA_SelectionItemPatternId) {
            *provider = static_cast<ISelectionItemProvider*>(this);
            AddRef();
        } else if (pattern_id == UIA_ExpandCollapsePatternId && node_ != nullptr &&
                   !node_->children().empty()) {
            *provider = static_cast<IExpandCollapseProvider*>(this);
            AddRef();
        }
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetPropertyValue(PROPERTYID property_id, VARIANT* value) override {
        if (value == nullptr || node_ == nullptr) {
            return E_INVALIDARG;
        }
        ::VariantInit(value);
        switch (property_id) {
            case UIA_NamePropertyId:
                value->vt = VT_BSTR;
                value->bstrVal = toBstr(node_->text());
                return S_OK;
            case UIA_ControlTypePropertyId:
                value->vt = VT_I4;
                value->lVal = UIA_TreeItemControlTypeId;
                return S_OK;
            case UIA_SelectionItemIsSelectedPropertyId:
                value->vt = VT_BOOL;
                value->boolVal = tree_ != nullptr && tree_->currentNode() == node_ ? VARIANT_TRUE
                                                                                    : VARIANT_FALSE;
                return S_OK;
            case UIA_ExpandCollapseExpandCollapseStatePropertyId:
                value->vt = VT_I4;
                if (node_->children().empty()) {
                    value->lVal = ExpandCollapseState_LeafNode;
                } else {
                    value->lVal = node_->isExpanded() ? ExpandCollapseState_Expanded
                                                      : ExpandCollapseState_Collapsed;
                }
                return S_OK;
            case UIA_IsEnabledPropertyId:
                value->vt = VT_BOOL;
                value->boolVal = tree_ != nullptr && tree_->isEnabled() ? VARIANT_TRUE : VARIANT_FALSE;
                return S_OK;
            case UIA_IsOffscreenPropertyId:
                value->vt = VT_BOOL;
                value->boolVal = tree_ == nullptr || tree_->nodeRect(node_).isEmpty()
                                     ? VARIANT_TRUE
                                     : VARIANT_FALSE;
                return S_OK;
            case UIA_BoundingRectanglePropertyId: {
                const Rect tree_bounds = tree_ != nullptr ? tree_->boundsInWindow() : Rect{};
                const Rect node_rect = tree_ != nullptr ? tree_->nodeRect(node_) : Rect{};
                const Point screen =
                    window_.contentToScreen({tree_bounds.x + node_rect.x, tree_bounds.y + node_rect.y});
                const float scale = window_.scale();
                const double values[4] = {screen.x * scale, screen.y * scale,
                                          node_rect.width * scale, node_rect.height * scale};
                SAFEARRAY* array = ::SafeArrayCreateVector(VT_R8, 0, 4);
                if (array == nullptr) {
                    return E_OUTOFMEMORY;
                }
                for (LONG index = 0; index < 4; ++index) {
                    ::SafeArrayPutElement(array, &index, const_cast<double*>(&values[index]));
                }
                value->vt = VT_ARRAY | VT_R8;
                value->parray = array;
                return S_OK;
            }
            default:
                return S_OK;
        }
    }
    HRESULT STDMETHODCALLTYPE get_HostRawElementProvider(
        IRawElementProviderSimple** provider) override {
        if (provider == nullptr) {
            return E_INVALIDARG;
        }
        *provider = nullptr;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE Navigate(NavigateDirection direction,
                                       IRawElementProviderFragment** fragment) override {
        if (fragment == nullptr || node_ == nullptr || tree_ == nullptr) {
            return E_INVALIDARG;
        }
        *fragment = nullptr;
        if (direction == NavigateDirection_Parent) {
            if (node_->parent() != nullptr) {
                *fragment = new TreeItemProvider(window_, root_, tree_, node_->parent());
            } else {
                *fragment = root_.providerForWidget(tree_);
            }
        } else if (direction == NavigateDirection_FirstChild ||
                   direction == NavigateDirection_LastChild) {
            if (node_->isExpanded() && !node_->children().empty()) {
                const auto children = node_->children();
                *fragment = new TreeItemProvider(window_, root_, tree_,
                                                 direction == NavigateDirection_FirstChild
                                                     ? children.front()
                                                     : children.back());
            }
        } else if (direction == NavigateDirection_NextSibling ||
                   direction == NavigateDirection_PreviousSibling) {
            if (node_->parent() != nullptr) {
                const auto siblings = node_->parent()->children();
                for (std::size_t index = 0; index < siblings.size(); ++index) {
                    if (siblings[index] != node_) {
                        continue;
                    }
                    if (direction == NavigateDirection_NextSibling && index + 1 < siblings.size()) {
                        *fragment =
                            new TreeItemProvider(window_, root_, tree_, siblings[index + 1]);
                    } else if (direction == NavigateDirection_PreviousSibling && index > 0) {
                        *fragment =
                            new TreeItemProvider(window_, root_, tree_, siblings[index - 1]);
                    }
                    break;
                }
            }
        }
        if (*fragment != nullptr) {
            (*fragment)->AddRef();
        }
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetRuntimeId(SAFEARRAY** runtime_id) override {
        if (runtime_id == nullptr) {
            return E_INVALIDARG;
        }
        *runtime_id = ::SafeArrayCreateVector(VT_I4, 0, 3);
        if (*runtime_id == nullptr) {
            return E_OUTOFMEMORY;
        }
        LONG position = 0;
        int value = UiaAppendRuntimeId;
        ::SafeArrayPutElement(*runtime_id, &position, &value);
        position = 1;
        value = static_cast<int>(reinterpret_cast<std::intptr_t>(tree_));
        ::SafeArrayPutElement(*runtime_id, &position, &value);
        position = 2;
        value = static_cast<int>(reinterpret_cast<std::intptr_t>(node_));
        ::SafeArrayPutElement(*runtime_id, &position, &value);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_BoundingRectangle(UiaRect* rect) override {
        if (rect == nullptr || tree_ == nullptr || node_ == nullptr) {
            return E_INVALIDARG;
        }
        const Rect tree_bounds = tree_->boundsInWindow();
        const Rect node_rect = tree_->nodeRect(node_);
        const Point screen =
            window_.contentToScreen({tree_bounds.x + node_rect.x, tree_bounds.y + node_rect.y});
        const float scale = window_.scale();
        rect->left = screen.x * scale;
        rect->top = screen.y * scale;
        rect->width = node_rect.width * scale;
        rect->height = node_rect.height * scale;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetEmbeddedFragmentRoots(SAFEARRAY** roots) override {
        if (roots == nullptr) {
            return E_INVALIDARG;
        }
        *roots = nullptr;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE SetFocus() override {
        if (tree_ != nullptr) {
            tree_->setFocus();
        }
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_FragmentRoot(
        IRawElementProviderFragmentRoot** root) override {
        if (root == nullptr) {
            return E_INVALIDARG;
        }
        root_.get_FragmentRoot(root);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE Select() override {
        if (tree_ != nullptr && node_ != nullptr) {
            tree_->setCurrentNode(node_);
        }
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE AddToSelection() override { return Select(); }
    HRESULT STDMETHODCALLTYPE RemoveFromSelection() override {
        if (tree_ != nullptr && tree_->currentNode() == node_) {
            tree_->setCurrentNode(nullptr);
        }
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_IsSelected(BOOL* selected) override {
        if (selected == nullptr || tree_ == nullptr) {
            return E_INVALIDARG;
        }
        *selected = tree_->currentNode() == node_ ? TRUE : FALSE;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_SelectionContainer(
        IRawElementProviderSimple** container) override {
        if (container == nullptr || tree_ == nullptr) {
            return E_INVALIDARG;
        }
        *container = nullptr;
        if (IRawElementProviderFragment* fragment = root_.providerForWidget(tree_);
            fragment != nullptr) {
            return fragment->QueryInterface(__uuidof(IRawElementProviderSimple),
                                            reinterpret_cast<void**>(container));
        }
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE Expand() override {
        if (node_ != nullptr && tree_ != nullptr) {
            node_->setExpanded(true);
            tree_->refresh();
        }
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE Collapse() override {
        if (node_ != nullptr && tree_ != nullptr) {
            node_->setExpanded(false);
            tree_->refresh();
        }
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_ExpandCollapseState(ExpandCollapseState* state) override {
        if (state == nullptr || node_ == nullptr) {
            return E_INVALIDARG;
        }
        if (node_->children().empty()) {
            *state = ExpandCollapseState_LeafNode;
        } else {
            *state = node_->isExpanded() ? ExpandCollapseState_Expanded
                                         : ExpandCollapseState_Collapsed;
        }
        return S_OK;
    }

private:
    ~TreeItemProvider() = default;
    Window& window_;
    WindowUiaProvider& root_;
    TreeView* tree_ = nullptr;
    TreeNode* node_ = nullptr;
    std::atomic<ULONG> references_{1};
};

class TreeSelectionProvider final : public ISelectionProvider {
public:
    TreeSelectionProvider(Window& window, WindowUiaProvider& root, TreeView* tree)
        : window_(window), root_(root), tree_(tree) {}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** object) override {
        if (object == nullptr) {
            return E_INVALIDARG;
        }
        *object = nullptr;
        if (riid == __uuidof(IUnknown) || riid == __uuidof(ISelectionProvider)) {
            *object = static_cast<ISelectionProvider*>(this);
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
        if (selection == nullptr || tree_ == nullptr) {
            return E_INVALIDARG;
        }
        TreeNode* current = tree_->currentNode();
        const LONG count = current != nullptr ? 1 : 0;
        *selection = ::SafeArrayCreateVector(VT_UNKNOWN, 0, count);
        if (*selection == nullptr) {
            return E_OUTOFMEMORY;
        }
        if (count == 1) {
            auto* item = new TreeItemProvider(window_, root_, tree_, current);
            IUnknown* unknown = static_cast<IRawElementProviderSimple*>(item);
            LONG index = 0;
            ::SafeArrayPutElement(*selection, &index, unknown);
        }
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_CanSelectMultiple(BOOL* value) override {
        if (value == nullptr) {
            return E_INVALIDARG;
        }
        *value = FALSE;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_IsSelectionRequired(BOOL* value) override {
        if (value == nullptr) {
            return E_INVALIDARG;
        }
        *value = FALSE;
        return S_OK;
    }

private:
    ~TreeSelectionProvider() = default;
    Window& window_;
    WindowUiaProvider& root_;
    TreeView* tree_ = nullptr;
    std::atomic<ULONG> references_{1};
};

class TableCellProvider final : public IRawElementProviderSimple,
                                public IRawElementProviderFragment,
                                public ITableItemProvider,
                                public IGridItemProvider {
public:
    TableCellProvider(Window& window, WindowUiaProvider& root, TableView* table, int row,
                      int column)
        : window_(window), root_(root), table_(table), row_(row), column_(column) {}

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** object) override {
        if (object == nullptr) {
            return E_INVALIDARG;
        }
        *object = nullptr;
        if (riid == __uuidof(IUnknown)) {
            *object = static_cast<IUnknown*>(static_cast<IRawElementProviderSimple*>(this));
        } else if (riid == __uuidof(IRawElementProviderSimple)) {
            *object = static_cast<IRawElementProviderSimple*>(this);
        } else if (riid == __uuidof(IRawElementProviderFragment)) {
            *object = static_cast<IRawElementProviderFragment*>(this);
        } else if (riid == __uuidof(ITableItemProvider)) {
            *object = static_cast<ITableItemProvider*>(this);
        } else if (riid == __uuidof(IGridItemProvider)) {
            *object = static_cast<IGridItemProvider*>(this);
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
    HRESULT STDMETHODCALLTYPE get_ProviderOptions(ProviderOptions* options) override {
        if (options == nullptr) {
            return E_INVALIDARG;
        }
        *options = ProviderOptions_ServerSideProvider;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetPatternProvider(PATTERNID pattern_id,
                                                 IUnknown** provider) override {
        if (provider == nullptr) {
            return E_INVALIDARG;
        }
        *provider = nullptr;
        if (pattern_id == UIA_TableItemPatternId) {
            *provider = static_cast<ITableItemProvider*>(this);
            AddRef();
        } else if (pattern_id == UIA_GridItemPatternId) {
            *provider = static_cast<IGridItemProvider*>(this);
            AddRef();
        }
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetPropertyValue(PROPERTYID property_id, VARIANT* value) override {
        if (value == nullptr || table_ == nullptr) {
            return E_INVALIDARG;
        }
        ::VariantInit(value);
        switch (property_id) {
            case UIA_NamePropertyId:
                value->vt = VT_BSTR;
                value->bstrVal = toBstr(cellText());
                return S_OK;
            case UIA_ControlTypePropertyId:
                value->vt = VT_I4;
                value->lVal = UIA_DataItemControlTypeId;
                return S_OK;
            case UIA_IsEnabledPropertyId:
                value->vt = VT_BOOL;
                value->boolVal = table_->isEnabled() ? VARIANT_TRUE : VARIANT_FALSE;
                return S_OK;
            case UIA_IsOffscreenPropertyId:
                value->vt = VT_BOOL;
                value->boolVal = table_->cellBounds(row_, column_).isEmpty() ? VARIANT_TRUE
                                                                             : VARIANT_FALSE;
                return S_OK;
            case UIA_BoundingRectanglePropertyId: {
                const Rect table_bounds = table_->boundsInWindow();
                const Rect cell = table_->cellBounds(row_, column_);
                const Point screen =
                    window_.contentToScreen({table_bounds.x + cell.x, table_bounds.y + cell.y});
                const float scale = window_.scale();
                const double values[4] = {screen.x * scale, screen.y * scale, cell.width * scale,
                                          cell.height * scale};
                SAFEARRAY* array = ::SafeArrayCreateVector(VT_R8, 0, 4);
                if (array == nullptr) {
                    return E_OUTOFMEMORY;
                }
                for (LONG index = 0; index < 4; ++index) {
                    ::SafeArrayPutElement(array, &index, const_cast<double*>(&values[index]));
                }
                value->vt = VT_ARRAY | VT_R8;
                value->parray = array;
                return S_OK;
            }
            default:
                return S_OK;
        }
    }
    HRESULT STDMETHODCALLTYPE get_HostRawElementProvider(
        IRawElementProviderSimple** provider) override {
        if (provider == nullptr) {
            return E_INVALIDARG;
        }
        *provider = nullptr;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE Navigate(NavigateDirection direction,
                                       IRawElementProviderFragment** fragment) override {
        if (fragment == nullptr || table_ == nullptr) {
            return E_INVALIDARG;
        }
        *fragment = nullptr;
        if (direction == NavigateDirection_Parent) {
            *fragment = root_.providerForWidget(table_);
        }
        if (*fragment != nullptr) {
            (*fragment)->AddRef();
        }
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetRuntimeId(SAFEARRAY** runtime_id) override {
        if (runtime_id == nullptr) {
            return E_INVALIDARG;
        }
        *runtime_id = ::SafeArrayCreateVector(VT_I4, 0, 4);
        if (*runtime_id == nullptr) {
            return E_OUTOFMEMORY;
        }
        LONG position = 0;
        int value = UiaAppendRuntimeId;
        ::SafeArrayPutElement(*runtime_id, &position, &value);
        position = 1;
        value = static_cast<int>(reinterpret_cast<std::intptr_t>(table_));
        ::SafeArrayPutElement(*runtime_id, &position, &value);
        position = 2;
        value = row_;
        ::SafeArrayPutElement(*runtime_id, &position, &value);
        position = 3;
        value = column_;
        ::SafeArrayPutElement(*runtime_id, &position, &value);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_BoundingRectangle(UiaRect* rect) override {
        if (rect == nullptr || table_ == nullptr) {
            return E_INVALIDARG;
        }
        const Rect table_bounds = table_->boundsInWindow();
        const Rect cell = table_->cellBounds(row_, column_);
        const Point screen =
            window_.contentToScreen({table_bounds.x + cell.x, table_bounds.y + cell.y});
        const float scale = window_.scale();
        rect->left = screen.x * scale;
        rect->top = screen.y * scale;
        rect->width = cell.width * scale;
        rect->height = cell.height * scale;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetEmbeddedFragmentRoots(SAFEARRAY** roots) override {
        if (roots == nullptr) {
            return E_INVALIDARG;
        }
        *roots = nullptr;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE SetFocus() override {
        if (table_ != nullptr) {
            table_->setFocus();
            table_->setCurrentRow(row_);
        }
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_FragmentRoot(
        IRawElementProviderFragmentRoot** root) override {
        if (root == nullptr) {
            return E_INVALIDARG;
        }
        root_.get_FragmentRoot(root);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetRowHeaderItems(SAFEARRAY** items) override {
        if (items == nullptr) {
            return E_INVALIDARG;
        }
        *items = ::SafeArrayCreateVector(VT_UNKNOWN, 0, 0);
        return *items != nullptr ? S_OK : E_OUTOFMEMORY;
    }
    HRESULT STDMETHODCALLTYPE GetColumnHeaderItems(SAFEARRAY** items) override {
        if (items == nullptr) {
            return E_INVALIDARG;
        }
        *items = ::SafeArrayCreateVector(VT_UNKNOWN, 0, 0);
        return *items != nullptr ? S_OK : E_OUTOFMEMORY;
    }
    HRESULT STDMETHODCALLTYPE get_Row(int* row) override {
        if (row == nullptr) {
            return E_INVALIDARG;
        }
        *row = row_;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_Column(int* column) override {
        if (column == nullptr) {
            return E_INVALIDARG;
        }
        *column = column_;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_RowSpan(int* span) override {
        if (span == nullptr) {
            return E_INVALIDARG;
        }
        *span = 1;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_ColumnSpan(int* span) override {
        if (span == nullptr) {
            return E_INVALIDARG;
        }
        *span = 1;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_ContainingGrid(IRawElementProviderSimple** grid) override {
        if (grid == nullptr || table_ == nullptr) {
            return E_INVALIDARG;
        }
        *grid = nullptr;
        if (IRawElementProviderFragment* fragment = root_.providerForWidget(table_);
            fragment != nullptr) {
            return fragment->QueryInterface(__uuidof(IRawElementProviderSimple),
                                            reinterpret_cast<void**>(grid));
        }
        return S_OK;
    }

private:
    std::string cellText() const {
        if (table_ == nullptr || table_->model() == nullptr) {
            return {};
        }
        return table_->model()->cellText(row_, column_);
    }
    ~TableCellProvider() = default;
    Window& window_;
    WindowUiaProvider& root_;
    TableView* table_ = nullptr;
    int row_ = 0;
    int column_ = 0;
    std::atomic<ULONG> references_{1};
};

class TableGridProvider final : public ITableProvider, public IGridProvider {
public:
    TableGridProvider(Window& window, WindowUiaProvider& root, TableView* table)
        : window_(window), root_(root), table_(table) {}

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** object) override {
        if (object == nullptr) {
            return E_INVALIDARG;
        }
        *object = nullptr;
        if (riid == __uuidof(IUnknown)) {
            *object = static_cast<IUnknown*>(static_cast<ITableProvider*>(this));
        } else if (riid == __uuidof(ITableProvider)) {
            *object = static_cast<ITableProvider*>(this);
        } else if (riid == __uuidof(IGridProvider)) {
            *object = static_cast<IGridProvider*>(this);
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
    HRESULT STDMETHODCALLTYPE GetRowHeaders(SAFEARRAY** headers) override {
        if (headers == nullptr) {
            return E_INVALIDARG;
        }
        *headers = ::SafeArrayCreateVector(VT_UNKNOWN, 0, 0);
        return *headers != nullptr ? S_OK : E_OUTOFMEMORY;
    }
    HRESULT STDMETHODCALLTYPE GetColumnHeaders(SAFEARRAY** headers) override {
        if (headers == nullptr) {
            return E_INVALIDARG;
        }
        *headers = ::SafeArrayCreateVector(VT_UNKNOWN, 0, 0);
        return *headers != nullptr ? S_OK : E_OUTOFMEMORY;
    }
    HRESULT STDMETHODCALLTYPE get_RowOrColumnMajor(RowOrColumnMajor* major) override {
        if (major == nullptr) {
            return E_INVALIDARG;
        }
        *major = RowOrColumnMajor_RowMajor;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetItem(int row, int column,
                                      IRawElementProviderSimple** item) override {
        if (item == nullptr || table_ == nullptr || table_->model() == nullptr) {
            return E_INVALIDARG;
        }
        *item = nullptr;
        if (row < 0 || row >= table_->model()->rowCount() || column < 0 ||
            column >= table_->model()->columnCount()) {
            return E_INVALIDARG;
        }
        *item = new TableCellProvider(window_, root_, table_, row, column);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_RowCount(int* count) override {
        if (count == nullptr) {
            return E_INVALIDARG;
        }
        *count = table_ != nullptr && table_->model() != nullptr ? table_->model()->rowCount() : 0;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_ColumnCount(int* count) override {
        if (count == nullptr) {
            return E_INVALIDARG;
        }
        *count =
            table_ != nullptr && table_->model() != nullptr ? table_->model()->columnCount() : 0;
        return S_OK;
    }

private:
    ~TableGridProvider() = default;
    Window& window_;
    WindowUiaProvider& root_;
    TableView* table_ = nullptr;
    std::atomic<ULONG> references_{1};
};

std::wstring textOfWidget(Widget* widget) {
    if (auto* box = dynamic_cast<TextBox*>(widget); box != nullptr) {
        return utf8ToWide(box->text());
    }
    if (auto* area = dynamic_cast<TextArea*>(widget); area != nullptr) {
        return utf8ToWide(area->text());
    }
    if (auto* rich = dynamic_cast<RichTextEditor*>(widget); rich != nullptr) {
        return utf8ToWide(rich->text());
    }
    if (auto* label = dynamic_cast<RichTextLabel*>(widget); label != nullptr) {
        std::string text;
        for (const TextRun& run : label->runs()) {
            text += run.text;
        }
        return utf8ToWide(text);
    }
    return {};
}

class TextRangeProvider final : public ITextRangeProvider {
public:
    TextRangeProvider(Window& window, WindowUiaProvider& root, Widget* widget, int start, int end)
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
        if (clone == nullptr) {
            return E_INVALIDARG;
        }
        *clone = new TextRangeProvider(window_, root_, widget_, start_, end_);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE Compare(ITextRangeProvider* range, BOOL* equal) override {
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
    HRESULT STDMETHODCALLTYPE ExpandToEnclosingUnit(TextUnit /*unit*/) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE FindAttribute(TEXTATTRIBUTEID /*attribute*/, VARIANT /*value*/,
                                            BOOL /*backward*/,
                                            ITextRangeProvider** range) override {
        if (range == nullptr) {
            return E_INVALIDARG;
        }
        *range = nullptr;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE FindText(BSTR text, BOOL backward, BOOL ignore_case,
                                       ITextRangeProvider** range) override {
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
        if (value == nullptr) {
            return E_INVALIDARG;
        }
        ::VariantInit(value);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetBoundingRectangles(SAFEARRAY** rectangles) override {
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
        if (element == nullptr) {
            return E_INVALIDARG;
        }
        *element = nullptr;
        if (IRawElementProviderFragment* fragment = root_.providerForWidget(widget_);
            fragment != nullptr) {
            return fragment->QueryInterface(__uuidof(IRawElementProviderSimple),
                                            reinterpret_cast<void**>(element));
        }
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetText(int max_length, BSTR* text) override {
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
        if (auto* box = dynamic_cast<TextBox*>(widget_); box != nullptr) {
            box->selectRange(start_, end_);
        }
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE AddToSelection() override { return S_OK; }
    HRESULT STDMETHODCALLTYPE RemoveFromSelection() override { return S_OK; }
    HRESULT STDMETHODCALLTYPE ScrollIntoView(BOOL /*align_to_top*/) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE GetChildren(SAFEARRAY** children) override {
        if (children == nullptr) {
            return E_INVALIDARG;
        }
        *children = ::SafeArrayCreateVector(VT_UNKNOWN, 0, 0);
        return *children != nullptr ? S_OK : E_OUTOFMEMORY;
    }

private:
    ~TextRangeProvider() = default;
    Window& window_;
    WindowUiaProvider& root_;
    Widget* widget_ = nullptr;
    int start_ = 0;
    int end_ = 0;
    std::atomic<ULONG> references_{1};
};

class TextProvider final : public ITextProvider {
public:
    TextProvider(Window& window, WindowUiaProvider& root, Widget* widget)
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
        return documentRangeArray(ranges);
    }
    HRESULT STDMETHODCALLTYPE RangeFromChild(IRawElementProviderSimple* /*child*/,
                                              ITextRangeProvider** range) override {
        return documentRange(range);
    }
    HRESULT STDMETHODCALLTYPE RangeFromPoint(UiaPoint /*point*/,
                                              ITextRangeProvider** range) override {
        return documentRange(range);
    }
    HRESULT STDMETHODCALLTYPE get_DocumentRange(ITextRangeProvider** range) override {
        return documentRange(range);
    }
    HRESULT STDMETHODCALLTYPE get_SupportedTextSelection(
        SupportedTextSelection* selection) override {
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
    WindowUiaProvider& root_;
    Widget* widget_ = nullptr;
    std::atomic<ULONG> references_{1};
};

class WidgetUiaProvider final : public IRawElementProviderSimple,
                                public IRawElementProviderFragment {
public:
    WidgetUiaProvider(Window& window, WindowUiaProvider& root, Widget* widget)
        : window_(window), root_(root), widget_(widget) {}

    // IUnknown
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** object) override {
        if (object == nullptr) {
            return E_INVALIDARG;
        }
        *object = nullptr;
        if (riid == __uuidof(IUnknown)) {
            *object = static_cast<IUnknown*>(static_cast<IRawElementProviderSimple*>(this));
        } else if (riid == __uuidof(IRawElementProviderSimple)) {
            *object = static_cast<IRawElementProviderSimple*>(this);
        } else if (riid == __uuidof(IRawElementProviderFragment)) {
            *object = static_cast<IRawElementProviderFragment*>(this);
        } else {
            return E_NOINTERFACE;
        }
        AddRef();
        return S_OK;
    }

    ULONG STDMETHODCALLTYPE AddRef() override {
        return ++references_;
    }

    ULONG STDMETHODCALLTYPE Release() override {
        const ULONG remaining = --references_;
        if (remaining == 0) {
#pragma warning(suppress : 5205)
            delete this;
        }
        return remaining;
    }

    HRESULT STDMETHODCALLTYPE get_ProviderOptions(ProviderOptions* options) override {
        if (options == nullptr) {
            return E_INVALIDARG;
        }
        *options = ProviderOptions_ServerSideProvider;
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE GetPatternProvider(PATTERNID pattern_id, IUnknown** provider) override {
        if (provider == nullptr) {
            return E_INVALIDARG;
        }
        *provider = nullptr;
        const std::string_view class_name = widget_->className();
        if (pattern_id == UIA_InvokePatternId && class_name == "Button") {
            *provider = static_cast<IUnknown*>(new InvokePatternProvider(window_, widget_));
        } else if (pattern_id == UIA_TogglePatternId &&
                   (class_name == "CheckBox" || class_name == "RadioButton")) {
            *provider = static_cast<IUnknown*>(new TogglePatternProvider(widget_));
        } else if (pattern_id == UIA_RangeValuePatternId &&
                   (class_name == "Slider" || class_name == "ProgressBar")) {
            *provider = static_cast<IUnknown*>(new RangeValuePatternProvider(widget_));
        } else if (pattern_id == UIA_ValuePatternId && class_name == "TextBox") {
            *provider = static_cast<IUnknown*>(new ValuePatternProvider(widget_));
        } else if (pattern_id == UIA_TextPatternId &&
                   (class_name == "TextBox" || class_name == "TextArea" ||
                    class_name == "RichTextEditor" || class_name == "RichTextLabel")) {
            *provider = static_cast<IUnknown*>(new TextProvider(window_, root_, widget_));
        } else if (pattern_id == UIA_ExpandCollapsePatternId && class_name == "ComboBox") {
            *provider = static_cast<IUnknown*>(new ExpandCollapsePatternProvider(widget_));
        } else if (pattern_id == UIA_ScrollPatternId && class_name == "ScrollView") {
            *provider = static_cast<IUnknown*>(new ScrollPatternProvider(widget_));
        } else if (pattern_id == UIA_SelectionPatternId && class_name == "ListBox") {
            if (auto* list = dynamic_cast<ListBox*>(widget_); list != nullptr) {
                *provider =
                    static_cast<IUnknown*>(new ListBoxSelectionProvider(window_, root_, list));
            }
        } else if (pattern_id == UIA_SelectionPatternId && class_name == "TableView") {
            if (auto* table = dynamic_cast<TableView*>(widget_); table != nullptr) {
                *provider =
                    static_cast<IUnknown*>(new TableSelectionProvider(window_, root_, table));
            }
        } else if ((pattern_id == UIA_TablePatternId || pattern_id == UIA_GridPatternId) &&
                   class_name == "TableView") {
            if (auto* table = dynamic_cast<TableView*>(widget_); table != nullptr) {
                *provider = static_cast<IUnknown*>(static_cast<ITableProvider*>(new TableGridProvider(window_, root_, table)));
            }
        } else if (pattern_id == UIA_SelectionPatternId && class_name == "TreeView") {
            if (auto* tree = dynamic_cast<TreeView*>(widget_); tree != nullptr) {
                *provider =
                    static_cast<IUnknown*>(new TreeSelectionProvider(window_, root_, tree));
            }
        }
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE GetPropertyValue(PROPERTYID property_id, VARIANT* value) override {
        if (value == nullptr) {
            return E_INVALIDARG;
        }
        ::VariantInit(value);
        if (widget_ == nullptr) {
            return S_OK;
        }
        switch (property_id) {
            case UIA_NamePropertyId:
                value->vt = VT_BSTR;
                value->bstrVal = toBstr(widget_->name());
                return S_OK;
            case UIA_ClassNamePropertyId:
                value->vt = VT_BSTR;
                value->bstrVal = toBstr(widget_->className());
                return S_OK;
            case UIA_AutomationIdPropertyId:
                value->vt = VT_BSTR;
                value->bstrVal = toBstr(widget_->className());
                return S_OK;
            case UIA_HelpTextPropertyId:
                value->vt = VT_BSTR;
                value->bstrVal = toBstr(widget_->className());
                return S_OK;
            case UIA_ControlTypePropertyId:
                value->vt = VT_I4;
                value->lVal = controlTypeForClass(widget_->className());
                return S_OK;
            case UIA_IsEnabledPropertyId:
                value->vt = VT_BOOL;
                value->boolVal = widget_->isEnabled() ? VARIANT_TRUE : VARIANT_FALSE;
                return S_OK;
            case UIA_IsKeyboardFocusablePropertyId:
                value->vt = VT_BOOL;
                value->boolVal = widget_->focusPolicy() != FocusPolicy::None ? VARIANT_TRUE : VARIANT_FALSE;
                return S_OK;
            case UIA_IsOffscreenPropertyId:
                value->vt = VT_BOOL;
                value->boolVal = widget_->isVisible() ? VARIANT_FALSE : VARIANT_TRUE;
                return S_OK;
            case UIA_IsControlElementPropertyId:
            case UIA_IsContentElementPropertyId:
                value->vt = VT_BOOL;
                value->boolVal = VARIANT_TRUE;
                return S_OK;
            case UIA_BoundingRectanglePropertyId: {
                const Rect bounds = widget_->boundsInWindow();
                const Point screen = window_.contentToScreen(bounds.position());
                const float scale = window_.scale();
                const double values[4] = {screen.x * scale, screen.y * scale, bounds.width * scale,
                                          bounds.height * scale};
                SAFEARRAY* array = ::SafeArrayCreateVector(VT_R8, 0, 4);
                if (array == nullptr) {
                    return E_OUTOFMEMORY;
                }
                for (LONG index = 0; index < 4; ++index) {
                    ::SafeArrayPutElement(array, &index, const_cast<double*>(&values[index]));
                }
                value->vt = VT_ARRAY | VT_R8;
                value->parray = array;
                return S_OK;
            }
            default:
                return S_OK;
        }
    }

    HRESULT STDMETHODCALLTYPE get_HostRawElementProvider(IRawElementProviderSimple** provider) override {
        if (provider == nullptr) {
            return E_INVALIDARG;
        }
        *provider = nullptr;
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE Navigate(NavigateDirection direction,
                                       IRawElementProviderFragment** fragment) override {
        if (fragment == nullptr) {
            return E_INVALIDARG;
        }
        *fragment = nullptr;
        if (widget_ == nullptr) {
            return S_OK;
        }
        switch (direction) {
            case NavigateDirection_Parent: {
                if (widget_->parent() != nullptr) {
                    *fragment = static_cast<IRawElementProviderFragment*>(
                        root_.providerForWidget(widget_->parent()));
                } else {
                    *fragment = &root_;
                }
                break;
            }
            case NavigateDirection_FirstChild:
            case NavigateDirection_LastChild: {
                const std::vector<Widget*> children = visibleChildren(*widget_);
                if (!children.empty()) {
                    Widget* target =
                        direction == NavigateDirection_FirstChild ? children.front() : children.back();
                    *fragment =
                        static_cast<IRawElementProviderFragment*>(root_.providerForWidget(target));
                }
                break;
            }
            case NavigateDirection_NextSibling:
            case NavigateDirection_PreviousSibling: {
                Widget* parent = widget_->parent();
                if (parent == nullptr) {
                    break;
                }
                const std::vector<Widget*> siblings = visibleChildren(*parent);
                for (std::size_t index = 0; index < siblings.size(); ++index) {
                    if (siblings[index] != widget_) {
                        continue;
                    }
                    if (direction == NavigateDirection_NextSibling && index + 1 < siblings.size()) {
                        *fragment = static_cast<IRawElementProviderFragment*>(
                            root_.providerForWidget(siblings[index + 1]));
                    } else if (direction == NavigateDirection_PreviousSibling && index > 0) {
                        *fragment = static_cast<IRawElementProviderFragment*>(
                            root_.providerForWidget(siblings[index - 1]));
                    }
                    break;
                }
                break;
            }
        }
        if (*fragment != nullptr) {
            (*fragment)->AddRef();
        }
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE GetRuntimeId(SAFEARRAY** runtime_id) override {
        if (runtime_id == nullptr) {
            return E_INVALIDARG;
        }
        *runtime_id = ::SafeArrayCreateVector(VT_I4, 0, 2);
        if (*runtime_id == nullptr) {
            return E_OUTOFMEMORY;
        }
        LONG index = 0;
        int value = UiaAppendRuntimeId;
        ::SafeArrayPutElement(*runtime_id, &index, &value);
        index = 1;
        value = static_cast<int>(reinterpret_cast<std::intptr_t>(widget_));
        ::SafeArrayPutElement(*runtime_id, &index, &value);
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE get_BoundingRectangle(UiaRect* rect) override {
        if (rect == nullptr || widget_ == nullptr) {
            return E_INVALIDARG;
        }
        const Rect bounds = widget_->boundsInWindow();
        const Point screen = window_.contentToScreen(bounds.position());
        const float scale = window_.scale();
        rect->left = screen.x * scale;
        rect->top = screen.y * scale;
        rect->width = bounds.width * scale;
        rect->height = bounds.height * scale;
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE GetEmbeddedFragmentRoots(SAFEARRAY** roots) override {
        if (roots == nullptr) {
            return E_INVALIDARG;
        }
        *roots = nullptr;
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE SetFocus() override {
        if (widget_ != nullptr) {
            widget_->setFocus();
        }
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE get_FragmentRoot(IRawElementProviderFragmentRoot** root) override {
        if (root == nullptr) {
            return E_INVALIDARG;
        }
        *root = &root_;
        root_.AddRef();
        return S_OK;
    }

private:
    ~WidgetUiaProvider() = default;

    Window& window_;
    WindowUiaProvider& root_;
    Widget* widget_ = nullptr;
    std::atomic<ULONG> references_{1};
};

IRawElementProviderFragment* WindowUiaProvider::providerForWidget(Widget* widget) {
    if (widget == nullptr) {
        return nullptr;
    }
    std::scoped_lock lock(provider_mutex_);
    const auto cached = widget_providers_.find(widget);
    if (cached != widget_providers_.end()) {
        return static_cast<IRawElementProviderFragment*>(cached->second);
    }
    auto* provider = new WidgetUiaProvider(window_, *this, widget);
    widget_providers_.emplace(widget, static_cast<IRawElementProviderFragment*>(provider));
    return provider;
}
void* createWindowUiaProvider(Window& window) {
    auto* provider = new WindowUiaProvider(window);
    {
        std::scoped_lock lock(g_provider_registry_mutex);
        g_provider_registry[&window] = provider;
    }
    return static_cast<void*>(static_cast<IRawElementProviderSimple*>(provider));
}

std::intptr_t returnWindowUiaProvider(void* hwnd, unsigned int wparam, std::intptr_t lparam, void* provider) {
    return ::UiaReturnRawElementProvider(static_cast<HWND>(hwnd), wparam, lparam,
                                         static_cast<IRawElementProviderSimple*>(provider));
}

void disconnectWindowUiaProvider(void* provider) {
    auto* simple = static_cast<IRawElementProviderSimple*>(provider);
    if (simple == nullptr) {
        return;
    }
    {
        std::scoped_lock lock(g_provider_registry_mutex);
        for (auto iterator = g_provider_registry.begin(); iterator != g_provider_registry.end();) {
            if (static_cast<void*>(iterator->second) == provider) {
                iterator = g_provider_registry.erase(iterator);
            } else {
                ++iterator;
            }
        }
    }
    ::UiaDisconnectProvider(simple);
    simple->Release();
}

void notifyUiaFocusChanged(void* provider, Widget* widget) {
    auto* simple = static_cast<IRawElementProviderSimple*>(provider);
    if (simple == nullptr) {
        return;
    }
    auto* root = static_cast<WindowUiaProvider*>(simple);
    IRawElementProviderFragment* fragment = root->providerForWidget(widget);
    if (fragment == nullptr) {
        return;
    }
    if (auto* element = dynamic_cast<IRawElementProviderSimple*>(fragment)) {
        (void)::UiaRaiseAutomationEvent(element, UIA_AutomationFocusChangedEventId);
    }
}

void notifyUiaNameChanged(Window* window, Widget* widget) {
    if (window == nullptr || widget == nullptr) {
        return;
    }
    WindowUiaProvider* root = nullptr;
    {
        std::scoped_lock lock(g_provider_registry_mutex);
        const auto found = g_provider_registry.find(window);
        if (found == g_provider_registry.end()) {
            return;
        }
        root = found->second;
    }
    auto* fragment = root->providerForWidget(widget);
    auto* element = dynamic_cast<IRawElementProviderSimple*>(fragment);
    if (element == nullptr) {
        return;
    }
    VARIANT old_value;
    VARIANT new_value;
    ::VariantInit(&old_value);
    ::VariantInit(&new_value);
    old_value.vt = VT_BSTR;
    old_value.bstrVal = ::SysAllocString(L"");
    new_value.vt = VT_BSTR;
    new_value.bstrVal = toBstr(widget->name());
    (void)::UiaRaiseAutomationPropertyChangedEvent(element, UIA_NamePropertyId, old_value, new_value);
    ::VariantClear(&old_value);
    ::VariantClear(&new_value);
}

}  // namespace aurora::detail




















