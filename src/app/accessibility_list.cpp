// UI Automation list providers.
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
import :uia_items;

namespace aurora::detail {

class ListBoxItemProvider final : public IRawElementProviderSimple,
                                  public IRawElementProviderFragment,
                                  public ISelectionItemProvider {
public:
    ListBoxItemProvider(Window& window, UiaProviderHost& root, ListBox* list, int index)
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
        if (attachment_.expired()) return UIA_E_ELEMENTNOTAVAILABLE;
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
        if (attachment_.expired()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (value == nullptr || list_ == nullptr) {
            return E_INVALIDARG;
        }
        ::VariantInit(value);
        switch (property_id) {
            case UIA_NamePropertyId:
                value->vt = VT_BSTR;
                value->bstrVal = itemBstr(list_->items()[static_cast<std::size_t>(index_)]);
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
        if (fragment == nullptr || list_ == nullptr) {
            return E_INVALIDARG;
        }
        *fragment = nullptr;
        if (direction == NavigateDirection_Parent) {
            *fragment = itemFragment(root_, list_);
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
        if (attachment_.expired()) return UIA_E_ELEMENTNOTAVAILABLE;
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
        if (attachment_.expired()) return UIA_E_ELEMENTNOTAVAILABLE;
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
        if (attachment_.expired()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (roots == nullptr) {
            return E_INVALIDARG;
        }
        *roots = nullptr;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE SetFocus() override {
        if (attachment_.expired()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (list_ != nullptr) {
            list_->setFocus();
        }
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_FragmentRoot(
        IRawElementProviderFragmentRoot** root) override {
        if (attachment_.expired()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (root == nullptr) {
            return E_INVALIDARG;
        }
        *root = static_cast<IRawElementProviderFragmentRoot*>(root_.fragmentRootAddRef());
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE Select() override {
        if (attachment_.expired()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (list_ == nullptr) {
            return UIA_E_ELEMENTNOTAVAILABLE;
        }
        list_->setCurrentIndex(index_);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE AddToSelection() override {
        if (attachment_.expired()) return UIA_E_ELEMENTNOTAVAILABLE; return Select(); }
    HRESULT STDMETHODCALLTYPE RemoveFromSelection() override {
        if (attachment_.expired()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (list_ == nullptr) {
            return UIA_E_ELEMENTNOTAVAILABLE;
        }
        if (list_->currentIndex() == index_) {
            list_->setCurrentIndex(-1);
        }
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_IsSelected(BOOL* selected) override {
        if (attachment_.expired()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (selected == nullptr || list_ == nullptr) {
            return E_INVALIDARG;
        }
        *selected = list_->currentIndex() == index_ ? TRUE : FALSE;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_SelectionContainer(
        IRawElementProviderSimple** container) override {
        if (attachment_.expired()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (container == nullptr || list_ == nullptr) {
            return E_INVALIDARG;
        }
        *container = nullptr;
        if (IRawElementProviderFragment* fragment = itemFragment(root_, list_);
            fragment != nullptr) {
            return fragment->QueryInterface(__uuidof(IRawElementProviderSimple),
                                            reinterpret_cast<void**>(container));
        }
        return S_OK;
    }

private:
    ~ListBoxItemProvider() = default;
    Window& window_;
    UiaProviderHost& root_;
    ListBox* list_ = nullptr;
    std::weak_ptr<int> attachment_ = WindowPrivate::uiaAttachment(list_);
    int index_ = 0;
    std::atomic<ULONG> references_{1};
};

class ListBoxSelectionProvider final : public ISelectionProvider {
public:
    ListBoxSelectionProvider(Window& window, UiaProviderHost& root, ListBox* list)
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
        if (attachment_.expired()) return UIA_E_ELEMENTNOTAVAILABLE;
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
        if (attachment_.expired()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (value == nullptr) {
            return E_INVALIDARG;
        }
        *value = FALSE;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_IsSelectionRequired(BOOL* value) override {
        if (attachment_.expired()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (value == nullptr) {
            return E_INVALIDARG;
        }
        *value = TRUE;
        return S_OK;
    }

private:
    ~ListBoxSelectionProvider() = default;
    Window& window_;
    UiaProviderHost& root_;
    ListBox* list_ = nullptr;
    std::weak_ptr<int> attachment_ = WindowPrivate::uiaAttachment(list_);
    std::atomic<ULONG> references_{1};
};

IUnknown* createListBoxSelectionProvider(Window& window, UiaProviderHost& root, ListBox* list) {
    return static_cast<IUnknown*>(new ListBoxSelectionProvider(window, root, list));
}

}  // namespace aurora::detail
