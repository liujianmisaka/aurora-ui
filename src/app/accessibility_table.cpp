// Aurora UI: UIA list/table/tree providers (split from accessibility.cpp).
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
[[nodiscard]] IRawElementProviderFragment* widgetFragment(UiaProviderHost& host, Widget* widget) {
    return static_cast<IRawElementProviderFragment*>(host.widgetFragment(widget));
}

}  // namespace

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
            *fragment = widgetFragment(root_, list_);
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
        if (IRawElementProviderFragment* fragment = widgetFragment(root_, list_);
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

class TableRowProvider final : public IRawElementProviderSimple,
                               public IRawElementProviderFragment,
                               public ISelectionItemProvider {
public:
    TableRowProvider(Window& window, UiaProviderHost& root, TableView* table, int row)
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
        if (fragment == nullptr || table_ == nullptr) {
            return E_INVALIDARG;
        }
        *fragment = nullptr;
        if (direction == NavigateDirection_Parent) {
            *fragment = widgetFragment(root_, table_);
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
        value = static_cast<int>(reinterpret_cast<std::intptr_t>(table_));
        ::SafeArrayPutElement(*runtime_id, &position, &value);
        position = 2;
        value = row_;
        ::SafeArrayPutElement(*runtime_id, &position, &value);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_BoundingRectangle(UiaRect* rect) override {
        if (attachment_.expired()) return UIA_E_ELEMENTNOTAVAILABLE;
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
        if (attachment_.expired()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (roots == nullptr) {
            return E_INVALIDARG;
        }
        *roots = nullptr;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE SetFocus() override {
        if (attachment_.expired()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (table_ != nullptr) {
            table_->setFocus();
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
        if (table_ == nullptr) {
            return UIA_E_ELEMENTNOTAVAILABLE;
        }
        table_->setCurrentRow(row_);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE AddToSelection() override {
        if (attachment_.expired()) return UIA_E_ELEMENTNOTAVAILABLE; return Select(); }
    HRESULT STDMETHODCALLTYPE RemoveFromSelection() override {
        if (attachment_.expired()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (table_ != nullptr && table_->currentRow() == row_) {
            table_->setCurrentRow(-1);
        }
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_IsSelected(BOOL* selected) override {
        if (attachment_.expired()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (selected == nullptr || table_ == nullptr) {
            return E_INVALIDARG;
        }
        *selected = table_->currentRow() == row_ ? TRUE : FALSE;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_SelectionContainer(
        IRawElementProviderSimple** container) override {
        if (attachment_.expired()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (container == nullptr || table_ == nullptr) {
            return E_INVALIDARG;
        }
        *container = nullptr;
        if (IRawElementProviderFragment* fragment = widgetFragment(root_, table_);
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
    UiaProviderHost& root_;
    TableView* table_ = nullptr;
    std::weak_ptr<int> attachment_ = WindowPrivate::uiaAttachment(table_);
    int row_ = 0;
    std::atomic<ULONG> references_{1};
};

class TableSelectionProvider final : public ISelectionProvider {
public:
    TableSelectionProvider(Window& window, UiaProviderHost& root, TableView* table)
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
        if (attachment_.expired()) return UIA_E_ELEMENTNOTAVAILABLE;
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
        *value = FALSE;
        return S_OK;
    }

private:
    ~TableSelectionProvider() = default;
    Window& window_;
    UiaProviderHost& root_;
    TableView* table_ = nullptr;
    std::weak_ptr<int> attachment_ = WindowPrivate::uiaAttachment(table_);
    std::atomic<ULONG> references_{1};
};

class TreeItemProvider final : public IRawElementProviderSimple,
                               public IRawElementProviderFragment,
                               public ISelectionItemProvider,
                               public IExpandCollapseProvider {
public:
    TreeItemProvider(Window& window, UiaProviderHost& root, TreeView* tree, TreeNode* node)
        : window_(window), root_(root), tree_(tree), path_(pathOf(node)) {}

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
        if (attachment_.expired()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (provider == nullptr) {
            return E_INVALIDARG;
        }
        *provider = nullptr;
        if (pattern_id == UIA_SelectionItemPatternId) {
            *provider = static_cast<ISelectionItemProvider*>(this);
            AddRef();
        } else if (pattern_id == UIA_ExpandCollapsePatternId && node() != nullptr &&
                   !node()->children().empty()) {
            *provider = static_cast<IExpandCollapseProvider*>(this);
            AddRef();
        }
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetPropertyValue(PROPERTYID property_id, VARIANT* value) override {
        if (attachment_.expired()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (value == nullptr || node() == nullptr) {
            return E_INVALIDARG;
        }
        ::VariantInit(value);
        switch (property_id) {
            case UIA_NamePropertyId:
                value->vt = VT_BSTR;
                value->bstrVal = toBstr(node()->text());
                return S_OK;
            case UIA_ControlTypePropertyId:
                value->vt = VT_I4;
                value->lVal = UIA_TreeItemControlTypeId;
                return S_OK;
            case UIA_SelectionItemIsSelectedPropertyId:
                value->vt = VT_BOOL;
                value->boolVal = tree_ != nullptr && tree_->currentNode() == node() ? VARIANT_TRUE
                                                                                    : VARIANT_FALSE;
                return S_OK;
            case UIA_ExpandCollapseExpandCollapseStatePropertyId:
                value->vt = VT_I4;
                if (node()->children().empty()) {
                    value->lVal = ExpandCollapseState_LeafNode;
                } else {
                    value->lVal = node()->isExpanded() ? ExpandCollapseState_Expanded
                                                      : ExpandCollapseState_Collapsed;
                }
                return S_OK;
            case UIA_IsEnabledPropertyId:
                value->vt = VT_BOOL;
                value->boolVal = tree_ != nullptr && tree_->isEnabled() ? VARIANT_TRUE : VARIANT_FALSE;
                return S_OK;
            case UIA_IsOffscreenPropertyId:
                value->vt = VT_BOOL;
                value->boolVal = tree_ == nullptr || tree_->nodeRect(node()).isEmpty()
                                     ? VARIANT_TRUE
                                     : VARIANT_FALSE;
                return S_OK;
            case UIA_BoundingRectanglePropertyId: {
                const Rect tree_bounds = tree_ != nullptr ? tree_->boundsInWindow() : Rect{};
                const Rect node_rect = tree_ != nullptr ? tree_->nodeRect(node()) : Rect{};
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
        if (fragment == nullptr || node() == nullptr || tree_ == nullptr) {
            return E_INVALIDARG;
        }
        *fragment = nullptr;
        if (direction == NavigateDirection_Parent) {
            if (node()->parent() != nullptr) {
                *fragment = new TreeItemProvider(window_, root_, tree_, node()->parent());
            } else {
                *fragment = widgetFragment(root_, tree_);
            }
        } else if (direction == NavigateDirection_FirstChild ||
                   direction == NavigateDirection_LastChild) {
            if (node()->isExpanded() && !node()->children().empty()) {
                const auto children = node()->children();
                *fragment = new TreeItemProvider(window_, root_, tree_,
                                                 direction == NavigateDirection_FirstChild
                                                     ? children.front()
                                                     : children.back());
            }
        } else if (direction == NavigateDirection_NextSibling ||
                   direction == NavigateDirection_PreviousSibling) {
            if (node()->parent() != nullptr) {
                const auto siblings = node()->parent()->children();
                for (std::size_t index = 0; index < siblings.size(); ++index) {
                    if (siblings[index] != node()) {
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
        value = static_cast<int>(reinterpret_cast<std::intptr_t>(tree_));
        ::SafeArrayPutElement(*runtime_id, &position, &value);
        position = 2;
        std::size_t path_hash = std::hash<const void*>{}(tree_);
        for (const int index : path_) {
            path_hash ^= static_cast<std::size_t>(index) + 0x9e3779b9U + (path_hash << 6U) +
                         (path_hash >> 2U);
        }
        value = static_cast<int>(path_hash);
        ::SafeArrayPutElement(*runtime_id, &position, &value);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_BoundingRectangle(UiaRect* rect) override {
        if (attachment_.expired()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (rect == nullptr || tree_ == nullptr || node() == nullptr) {
            return E_INVALIDARG;
        }
        const Rect tree_bounds = tree_->boundsInWindow();
        const Rect node_rect = tree_->nodeRect(node());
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
        if (attachment_.expired()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (roots == nullptr) {
            return E_INVALIDARG;
        }
        *roots = nullptr;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE SetFocus() override {
        if (attachment_.expired()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (tree_ != nullptr) {
            tree_->setFocus();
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
        if (tree_ != nullptr && node() != nullptr) {
            tree_->setCurrentNode(node());
        }
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE AddToSelection() override {
        if (attachment_.expired()) return UIA_E_ELEMENTNOTAVAILABLE; return Select(); }
    HRESULT STDMETHODCALLTYPE RemoveFromSelection() override {
        if (attachment_.expired()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (tree_ != nullptr && tree_->currentNode() == node()) {
            tree_->setCurrentNode(nullptr);
        }
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_IsSelected(BOOL* selected) override {
        if (attachment_.expired()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (selected == nullptr || tree_ == nullptr) {
            return E_INVALIDARG;
        }
        *selected = tree_->currentNode() == node() ? TRUE : FALSE;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_SelectionContainer(
        IRawElementProviderSimple** container) override {
        if (attachment_.expired()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (container == nullptr || tree_ == nullptr) {
            return E_INVALIDARG;
        }
        *container = nullptr;
        if (IRawElementProviderFragment* fragment = widgetFragment(root_, tree_);
            fragment != nullptr) {
            return fragment->QueryInterface(__uuidof(IRawElementProviderSimple),
                                            reinterpret_cast<void**>(container));
        }
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE Expand() override {
        if (attachment_.expired()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (node() != nullptr && tree_ != nullptr) {
            node()->setExpanded(true);
            tree_->refresh();
        }
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE Collapse() override {
        if (attachment_.expired()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (node() != nullptr && tree_ != nullptr) {
            node()->setExpanded(false);
            tree_->refresh();
        }
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_ExpandCollapseState(ExpandCollapseState* state) override {
        if (attachment_.expired()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (state == nullptr || node() == nullptr) {
            return E_INVALIDARG;
        }
        if (node()->children().empty()) {
            *state = ExpandCollapseState_LeafNode;
        } else {
            *state = node()->isExpanded() ? ExpandCollapseState_Expanded
                                         : ExpandCollapseState_Collapsed;
        }
        return S_OK;
    }

private:
    ~TreeItemProvider() = default;

    static std::vector<int> pathOf(TreeNode* node) {
        std::vector<int> path;
        while (node != nullptr && node->parent() != nullptr) {
            const auto siblings = node->parent()->children();
            const auto found = std::find(siblings.begin(), siblings.end(), node);
            if (found == siblings.end()) {
                return {};
            }
            path.push_back(static_cast<int>(std::distance(siblings.begin(), found)));
            node = node->parent();
        }
        std::reverse(path.begin(), path.end());
        return path;
    }

    [[nodiscard]] TreeNode* node() const {
        if (tree_ == nullptr) {
            return nullptr;
        }
        TreeNode* current = &tree_->root();
        for (const int index : path_) {
            const auto children = current->children();
            if (index < 0 || index >= static_cast<int>(children.size())) {
                return nullptr;
            }
            current = children[static_cast<std::size_t>(index)];
        }
        return current;
    }

    Window& window_;
    UiaProviderHost& root_;
    TreeView* tree_ = nullptr;
    std::weak_ptr<int> attachment_ = WindowPrivate::uiaAttachment(tree_);
    std::vector<int> path_;
    std::atomic<ULONG> references_{1};
};

class TreeSelectionProvider final : public ISelectionProvider {
public:
    TreeSelectionProvider(Window& window, UiaProviderHost& root, TreeView* tree)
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
        if (attachment_.expired()) return UIA_E_ELEMENTNOTAVAILABLE;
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
        *value = FALSE;
        return S_OK;
    }

private:
    ~TreeSelectionProvider() = default;
    Window& window_;
    UiaProviderHost& root_;
    TreeView* tree_ = nullptr;
    std::weak_ptr<int> attachment_ = WindowPrivate::uiaAttachment(tree_);
    std::atomic<ULONG> references_{1};
};

class TableCellProvider final : public IRawElementProviderSimple,
                                public IRawElementProviderFragment,
                                public ITableItemProvider,
                                public IGridItemProvider,
                                public IValueProvider {
public:
    TableCellProvider(Window& window, UiaProviderHost& root, Widget* table, int row,
                      int column)
        : window_(window), root_(root), table_(table), row_(row), column_(column) {
        if (const auto* item = property()) key_ = propertyKey(*item);
    }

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
        } else if (riid == __uuidof(IValueProvider) && properties_) {
            *object = static_cast<IValueProvider*>(this);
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
        if (!available()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (provider == nullptr) {
            return E_INVALIDARG;
        }
        *provider = nullptr;
        if (pattern_id == UIA_ValuePatternId && properties_) {
            *provider = static_cast<IValueProvider*>(this);
            AddRef();
        } else if (pattern_id == UIA_TableItemPatternId) {
            *provider = static_cast<ITableItemProvider*>(this);
            AddRef();
        } else if (pattern_id == UIA_GridItemPatternId) {
            *provider = static_cast<IGridItemProvider*>(this);
            AddRef();
        }
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetPropertyValue(PROPERTYID property_id, VARIANT* value) override {
        if (!available()) return UIA_E_ELEMENTNOTAVAILABLE;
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
                value->boolVal = cellBounds().isEmpty() ? VARIANT_TRUE
                                                                             : VARIANT_FALSE;
                return S_OK;
            case UIA_BoundingRectanglePropertyId: {
                const Rect table_bounds = table_->boundsInWindow();
                const Rect cell = cellBounds();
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
        if (!available()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (provider == nullptr) {
            return E_INVALIDARG;
        }
        *provider = nullptr;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE Navigate(NavigateDirection direction,
                                       IRawElementProviderFragment** fragment) override {
        if (!available()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (fragment == nullptr || table_ == nullptr) {
            return E_INVALIDARG;
        }
        *fragment = nullptr;
        if (direction == NavigateDirection_Parent) {
            *fragment = widgetFragment(root_, table_);
        }
        if (*fragment != nullptr) {
            (*fragment)->AddRef();
        }
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetRuntimeId(SAFEARRAY** runtime_id) override {
        if (!available()) return UIA_E_ELEMENTNOTAVAILABLE;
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
        if (!available()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (rect == nullptr || table_ == nullptr) {
            return E_INVALIDARG;
        }
        const Rect table_bounds = table_->boundsInWindow();
        const Rect cell = cellBounds();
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
        if (!available()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (roots == nullptr) {
            return E_INVALIDARG;
        }
        *roots = nullptr;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE SetFocus() override {
        if (!available()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (table_ != nullptr) {
            table_->setFocus();
            if (properties_) properties_->setSelectedIndex(row_);
            else static_cast<TableView*>(table_)->setCurrentRow(row_);
        }
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_FragmentRoot(
        IRawElementProviderFragmentRoot** root) override {
        if (!available()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (root == nullptr) {
            return E_INVALIDARG;
        }
        *root = static_cast<IRawElementProviderFragmentRoot*>(root_.fragmentRootAddRef());
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetRowHeaderItems(SAFEARRAY** items) override {
        if (!available()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (items == nullptr) {
            return E_INVALIDARG;
        }
        *items = ::SafeArrayCreateVector(VT_UNKNOWN, 0, 0);
        return *items != nullptr ? S_OK : E_OUTOFMEMORY;
    }
    HRESULT STDMETHODCALLTYPE GetColumnHeaderItems(SAFEARRAY** items) override {
        if (!available()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (items == nullptr) {
            return E_INVALIDARG;
        }
        *items = ::SafeArrayCreateVector(VT_UNKNOWN, 0, 0);
        return *items != nullptr ? S_OK : E_OUTOFMEMORY;
    }
    HRESULT STDMETHODCALLTYPE get_Row(int* row) override {
        if (!available()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (row == nullptr) {
            return E_INVALIDARG;
        }
        *row = row_;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_Column(int* column) override {
        if (!available()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (column == nullptr) {
            return E_INVALIDARG;
        }
        *column = column_;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_RowSpan(int* span) override {
        if (!available()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (span == nullptr) {
            return E_INVALIDARG;
        }
        *span = 1;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_ColumnSpan(int* span) override {
        if (!available()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (span == nullptr) {
            return E_INVALIDARG;
        }
        *span = 1;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_ContainingGrid(IRawElementProviderSimple** grid) override {
        if (!available()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (grid == nullptr || table_ == nullptr) {
            return E_INVALIDARG;
        }
        *grid = nullptr;
        if (IRawElementProviderFragment* fragment = widgetFragment(root_, table_);
            fragment != nullptr) {
            return fragment->QueryInterface(__uuidof(IRawElementProviderSimple),
                                            reinterpret_cast<void**>(grid));
        }
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE get_Value(BSTR* value) override {
        if (!available()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (!value) return E_INVALIDARG;
        *value = toBstr(cellText());
        return *value ? S_OK : E_OUTOFMEMORY;
    }
    HRESULT STDMETHODCALLTYPE get_IsReadOnly(BOOL* read_only) override {
        if (!available()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (!read_only) return E_INVALIDARG;
        *read_only = column_ == 0 || !properties_ || property()->read_only;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE SetValue(LPCWSTR value) override {
        if (!available()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (!value) return E_INVALIDARG;
        if (!table_->isEnabled()) return UIA_E_ELEMENTNOTENABLED;
        const auto* item = property();
        if (!item || column_ != 1 || item->read_only) return UIA_E_INVALIDOPERATION;
        auto next = wideToUtf8(std::wstring(value));
        if (!item->choices.empty()) {
            if (std::ranges::find(item->choices, next) == item->choices.end()) return E_INVALIDARG;
        } else if ((item->value == "true" || item->value == "false") &&
                   next != "true" && next != "false") {
            return E_INVALIDARG;
        }
        // A duplicate key would send the edit to a different property.
        const auto& items = properties_->properties();
        for (int i = 0; i < row_; ++i) {
            if (propertyKey(items[static_cast<std::size_t>(i)]) == key_) return UIA_E_INVALIDOPERATION;
        }
        properties_->cancelEdit();
        if (!available()) return UIA_E_ELEMENTNOTAVAILABLE;
        return properties_->setValue(key_, std::move(next)) ? S_OK : UIA_E_INVALIDOPERATION;
    }

private:
    static const std::string& propertyKey(const PropertyEntry& item) {
        return item.key.empty() ? item.name : item.key;
    }
    const PropertyEntry* property() const {
        if (!properties_ || row_ < 0 || row_ >= properties_->propertyCount()) return nullptr;
        return &properties_->properties()[static_cast<std::size_t>(row_)];
    }
    bool available() const {
        if (attachment_.expired()) return false;
        if (properties_) {
            const auto* item = property();
            return item && propertyKey(*item) == key_;
        }
        const auto& model = static_cast<TableView*>(table_)->model();
        return model && row_ < model->rowCount() && column_ < model->columnCount();
    }
    Rect cellBounds() const {
        if (!properties_) return static_cast<TableView*>(table_)->cellBounds(row_, column_);
        const Rect row = WindowPrivate::propertyRowRect(*properties_, row_);
        const float name_width = row.width * 0.48f;
        return column_ == 0 ? Rect{row.x, row.y, name_width, row.height}
                            : Rect{row.x + name_width, row.y, row.width - name_width, row.height};
    }
    std::string cellText() const {
        if (const auto* item = property()) {
            return column_ == 0 ? (item->name.empty() ? item->key : item->name) : item->value;
        }
        return static_cast<TableView*>(table_)->model()->cellText(row_, column_);
    }
    ~TableCellProvider() = default;
    Window& window_;
    UiaProviderHost& root_;
    Widget* table_ = nullptr;
    std::weak_ptr<int> attachment_ = WindowPrivate::uiaAttachment(table_);
    PropertyGrid* properties_ = dynamic_cast<PropertyGrid*>(table_);
    std::string key_;
    int row_ = 0;
    int column_ = 0;
    std::atomic<ULONG> references_{1};
};

class TableGridProvider final : public ITableProvider, public IGridProvider {
public:
    TableGridProvider(Window& window, UiaProviderHost& root, Widget* table)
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
        if (attachment_.expired()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (headers == nullptr) {
            return E_INVALIDARG;
        }
        *headers = ::SafeArrayCreateVector(VT_UNKNOWN, 0, 0);
        return *headers != nullptr ? S_OK : E_OUTOFMEMORY;
    }
    HRESULT STDMETHODCALLTYPE GetColumnHeaders(SAFEARRAY** headers) override {
        if (attachment_.expired()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (headers == nullptr) {
            return E_INVALIDARG;
        }
        *headers = ::SafeArrayCreateVector(VT_UNKNOWN, 0, 0);
        return *headers != nullptr ? S_OK : E_OUTOFMEMORY;
    }
    HRESULT STDMETHODCALLTYPE get_RowOrColumnMajor(RowOrColumnMajor* major) override {
        if (attachment_.expired()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (major == nullptr) {
            return E_INVALIDARG;
        }
        *major = RowOrColumnMajor_RowMajor;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetItem(int row, int column,
                                      IRawElementProviderSimple** item) override {
        if (attachment_.expired()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (item == nullptr) {
            return E_INVALIDARG;
        }
        *item = nullptr;
        if (row < 0 || row >= rows() || column < 0 ||
            column >= columns()) {
            return E_INVALIDARG;
        }
        *item = new TableCellProvider(window_, root_, table_, row, column);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_RowCount(int* count) override {
        if (attachment_.expired()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (count == nullptr) {
            return E_INVALIDARG;
        }
        *count = rows();
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_ColumnCount(int* count) override {
        if (attachment_.expired()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (count == nullptr) {
            return E_INVALIDARG;
        }
        *count =
            columns();
        return S_OK;
    }

private:
    int rows() const {
        if (auto* grid = dynamic_cast<PropertyGrid*>(table_)) return grid->propertyCount();
        const auto& model = static_cast<TableView*>(table_)->model();
        return model ? model->rowCount() : 0;
    }
    int columns() const {
        if (dynamic_cast<PropertyGrid*>(table_)) return 2;
        const auto& model = static_cast<TableView*>(table_)->model();
        return model ? model->columnCount() : 0;
    }
    ~TableGridProvider() = default;
    Window& window_;
    UiaProviderHost& root_;
    Widget* table_ = nullptr;
    std::weak_ptr<int> attachment_ = WindowPrivate::uiaAttachment(table_);
    std::atomic<ULONG> references_{1};
};


IUnknown* createListBoxSelectionProvider(Window& window, UiaProviderHost& root, ListBox* list) {
    return static_cast<IUnknown*>(new ListBoxSelectionProvider(window, root, list));
}
IUnknown* createTableSelectionProvider(Window& window, UiaProviderHost& root, TableView* table) {
    return static_cast<IUnknown*>(new TableSelectionProvider(window, root, table));
}
IUnknown* createTableGridProvider(Window& window, UiaProviderHost& root, TableView* table) {
    return static_cast<IUnknown*>(static_cast<ITableProvider*>(new TableGridProvider(window, root, table)));
}
IUnknown* createTableGridProvider(Window& window, UiaProviderHost& root, PropertyGrid* table) {
    return static_cast<ITableProvider*>(new TableGridProvider(window, root, table));
}
IUnknown* createTreeSelectionProvider(Window& window, UiaProviderHost& root, TreeView* tree) {
    return static_cast<IUnknown*>(new TreeSelectionProvider(window, root, tree));
}

}  // namespace aurora::detail


