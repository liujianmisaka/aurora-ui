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

module aurora.ui;

import std;
import :win_window;
import :accessibility_events;
import :uia_providers;

namespace aurora::detail {

namespace {

[[nodiscard]] BSTR toBstr(std::string_view utf8) {
    const std::wstring wide = utf8ToWide(utf8);
    return ::SysAllocStringLen(wide.data(), static_cast<UINT>(wide.size()));
}

[[nodiscard]] BSTR toBstr(const std::wstring& wide) {
    return ::SysAllocStringLen(wide.data(), static_cast<UINT>(wide.size()));
}

[[nodiscard]] bool actionableToast(Widget* widget) {
    const auto* toast = dynamic_cast<Toast*>(widget);
    return toast && !toast->actionText().empty();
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
    if (class_name == "TableView" || class_name == "PropertyGrid") {
        return UIA_TableControlTypeId;
    }
    if (class_name == "TreeView") {
        return UIA_TreeControlTypeId;
    }
    if (class_name == "Toast" || class_name == "Notification") {
        return UIA_TextControlTypeId;
    }
    if (class_name == "DockContainer") {
        return UIA_PaneControlTypeId;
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
                                public IRawElementProviderFragmentRoot,
                                public UiaProviderHost {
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
        if (!hwnd_) return UIA_E_ELEMENTNOTAVAILABLE;
        if (provider == nullptr) {
            return E_INVALIDARG;
        }
        *provider = nullptr;
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE GetPropertyValue(PROPERTYID property_id, VARIANT* value) override {
        if (!hwnd_) return UIA_E_ELEMENTNOTAVAILABLE;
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
        if (!hwnd_) return UIA_E_ELEMENTNOTAVAILABLE;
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
        if (!hwnd_) return UIA_E_ELEMENTNOTAVAILABLE;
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
        if (!hwnd_) return UIA_E_ELEMENTNOTAVAILABLE;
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
        if (!hwnd_) return UIA_E_ELEMENTNOTAVAILABLE;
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
        if (!hwnd_) return UIA_E_ELEMENTNOTAVAILABLE;
        if (roots == nullptr) {
            return E_INVALIDARG;
        }
        *roots = nullptr;
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE SetFocus() override {
        if (!hwnd_) return UIA_E_ELEMENTNOTAVAILABLE;
        if (hwnd_ != nullptr) {
            ::SetFocus(hwnd_);
        }
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE get_FragmentRoot(IRawElementProviderFragmentRoot** root) override {
        if (!hwnd_) return UIA_E_ELEMENTNOTAVAILABLE;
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
        if (!hwnd_) return UIA_E_ELEMENTNOTAVAILABLE;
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
        if (!hwnd_) return UIA_E_ELEMENTNOTAVAILABLE;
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

    void disconnect() noexcept { hwnd_ = nullptr; }
    [[nodiscard]] Window& window() noexcept { return window_; }
    [[nodiscard]] IRawElementProviderFragment* providerForWidget(Widget* widget);
    void invalidateWidget(Widget* widget) {
        IRawElementProviderFragment* provider = nullptr;
        {
            std::scoped_lock lock(provider_mutex_);
            auto entry = widget_providers_.extract(widget);
            if (entry.empty()) {
                return;
            }
            provider = entry.mapped();
        }
        // Disconnect can synchronously call back into this provider tree.
        if (auto* simple = dynamic_cast<IRawElementProviderSimple*>(provider)) {
            (void)::UiaDisconnectProvider(simple);
        }
        if (provider != nullptr) {
            static_cast<IUnknown*>(provider)->Release();
        }
    }

    [[nodiscard]] void* widgetFragment(Widget* widget) override {
        return static_cast<void*>(providerForWidget(widget));
    }
    [[nodiscard]] void* fragmentRootAddRef() override {
        AddRef();
        return static_cast<void*>(static_cast<IRawElementProviderFragmentRoot*>(this));
    }

private:
    ~WindowUiaProvider() = default;

    Window& window_;
    HWND hwnd_ = nullptr;
    std::atomic<ULONG> references_{1};
    std::mutex provider_mutex_;
    std::unordered_map<Widget*, IRawElementProviderFragment*> widget_providers_;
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
        if (attachment_.expired()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (provider == nullptr) {
            return E_INVALIDARG;
        }
        *provider = nullptr;
        const std::string_view class_name = widget_->className();
        if (pattern_id == UIA_InvokePatternId && (class_name == "Button" || actionableToast(widget_))) {
            *provider = static_cast<IUnknown*>(createInvokePatternProvider(window_, widget_));
        } else if (pattern_id == UIA_TogglePatternId &&
                   (class_name == "CheckBox" || class_name == "RadioButton")) {
            *provider = static_cast<IUnknown*>(createTogglePatternProvider(widget_));
        } else if (pattern_id == UIA_RangeValuePatternId &&
                   (class_name == "Slider" || class_name == "ProgressBar")) {
            *provider = static_cast<IUnknown*>(createRangeValuePatternProvider(widget_));
        } else if (pattern_id == UIA_ValuePatternId && class_name == "TextBox") {
            *provider = static_cast<IUnknown*>(createValuePatternProvider(widget_));
        } else if (pattern_id == UIA_TextPatternId &&
                   (class_name == "TextBox" || class_name == "TextArea" ||
                    class_name == "RichTextEditor" || class_name == "RichTextLabel")) {
            *provider = static_cast<IUnknown*>(createTextProvider(window_, root_, widget_));
        } else if (pattern_id == UIA_ExpandCollapsePatternId && class_name == "ComboBox") {
            *provider = static_cast<IUnknown*>(createExpandCollapsePatternProvider(widget_));
        } else if (pattern_id == UIA_ScrollPatternId && class_name == "ScrollView") {
            *provider = static_cast<IUnknown*>(createScrollPatternProvider(widget_));
        } else if (pattern_id == UIA_SelectionPatternId && class_name == "ListBox") {
            if (auto* list = dynamic_cast<ListBox*>(widget_); list != nullptr) {
                *provider =
                    static_cast<IUnknown*>(createListBoxSelectionProvider(window_, root_, list));
            }
        } else if (pattern_id == UIA_SelectionPatternId && class_name == "TableView") {
            if (auto* table = dynamic_cast<TableView*>(widget_); table != nullptr) {
                *provider =
                    static_cast<IUnknown*>(createTableSelectionProvider(window_, root_, table));
            }
        } else if (pattern_id == UIA_TablePatternId || pattern_id == UIA_GridPatternId) {
            if (auto* table = dynamic_cast<TableView*>(widget_)) {
                *provider = createTableGridProvider(window_, root_, table);
            } else if (auto* grid = dynamic_cast<PropertyGrid*>(widget_)) {
                *provider = createTableGridProvider(window_, root_, grid);
            }
        } else if (pattern_id == UIA_SelectionPatternId && class_name == "TreeView") {
            if (auto* tree = dynamic_cast<TreeView*>(widget_); tree != nullptr) {
                *provider =
                    static_cast<IUnknown*>(createTreeSelectionProvider(window_, root_, tree));
            }
        }
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE GetPropertyValue(PROPERTYID property_id, VARIANT* value) override {
        if (attachment_.expired()) return UIA_E_ELEMENTNOTAVAILABLE;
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
                value->bstrVal = actionableToast(widget_) && widget_->name() == widget_->className()
                    ? toBstr(static_cast<Toast*>(widget_)->actionText()) : toBstr(widget_->name());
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
                value->lVal = actionableToast(widget_) ? UIA_ButtonControlTypeId
                                                     : controlTypeForClass(widget_->className());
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
        if (attachment_.expired()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (provider == nullptr) {
            return E_INVALIDARG;
        }
        *provider = nullptr;
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE Navigate(NavigateDirection direction,
                                       IRawElementProviderFragment** fragment) override {
        if (attachment_.expired()) return UIA_E_ELEMENTNOTAVAILABLE;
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
        if (attachment_.expired()) return UIA_E_ELEMENTNOTAVAILABLE;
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
        if (attachment_.expired()) return UIA_E_ELEMENTNOTAVAILABLE;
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
        if (attachment_.expired()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (roots == nullptr) {
            return E_INVALIDARG;
        }
        *roots = nullptr;
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE SetFocus() override {
        if (attachment_.expired()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (widget_ != nullptr) {
            widget_->setFocus();
        }
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE get_FragmentRoot(IRawElementProviderFragmentRoot** root) override {
        if (attachment_.expired()) return UIA_E_ELEMENTNOTAVAILABLE;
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
    std::weak_ptr<int> attachment_ = WindowPrivate::uiaAttachment(widget_);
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
    static_cast<WindowUiaProvider*>(simple)->disconnect();
    ::UiaDisconnectProvider(simple);
    simple->Release();
}

void invalidateWidgetUiaProvider(Window* window, Widget* widget) {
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
    root->invalidateWidget(widget);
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





















