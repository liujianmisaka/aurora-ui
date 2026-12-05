// Aurora module implementation unit: minimal UI Automation provider for the
// top-level Window. The provider exposes the native window itself (name,
// control type, bounds, focusability); child widget fragments are intentionally
// kept minimal for this P0 slice and can be expanded without changing the
// public API.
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
        if (riid == __uuidof(IUnknown) || riid == __uuidof(IRawElementProviderSimple) ||
            riid == __uuidof(IRawElementProviderFragment) ||
            riid == __uuidof(IRawElementProviderFragmentRoot)) {
            *object = static_cast<IRawElementProviderSimple*>(this);
            AddRef();
            return S_OK;
        }
        return E_NOINTERFACE;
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

    // IRawElementProviderSimple
    HRESULT STDMETHODCALLTYPE get_ProviderOptions(ProviderOptions* options) override {
        if (options == nullptr) {
            return E_INVALIDARG;
        }
        *options = ProviderOptions_ServerSideProvider | ProviderOptions_UseComThreading;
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
        *provider = nullptr;
        return ::UiaHostProviderFromHwnd(hwnd_, provider);
    }

    // IRawElementProviderFragment
    HRESULT STDMETHODCALLTYPE Navigate(NavigateDirection direction,
                                       IRawElementProviderFragment** fragment) override {
        if (fragment == nullptr) {
            return E_INVALIDARG;
        }
        *fragment = nullptr;
        (void)direction;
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
        *fragment = this;
        AddRef();
        return S_OK;
    }

private:
    ~WindowUiaProvider() = default;

    Window& window_;
    HWND hwnd_ = nullptr;
    std::atomic<ULONG> references_{1};
};

void* createWindowUiaProvider(Window& window) {
    return static_cast<void*>(static_cast<IRawElementProviderSimple*>(new WindowUiaProvider(window)));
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
    ::UiaDisconnectProvider(simple);
    simple->Release();
}

}  // namespace aurora::detail


