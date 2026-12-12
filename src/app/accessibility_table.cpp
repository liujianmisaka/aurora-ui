// UI Automation table providers.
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

class TableRowProvider final : public IRawElementProviderSimple,
                               public IRawElementProviderFragment,
                               public ISelectionItemProvider {
public:
    TableRowProvider(Window& window, UiaProviderHost& root, TableView* table, int row)
        : window_(window), root_(root), table_(table), row_(row),
          model_(table->itemModel()), key_(table->itemModel() ? table->itemModel()->rowKey(row) : std::nullopt) {}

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
        if (attachment_.expired() || !validRow()) return UIA_E_ELEMENTNOTAVAILABLE;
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
        if (attachment_.expired() || !validRow()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (value == nullptr || table_ == nullptr) {
            return E_INVALIDARG;
        }
        ::VariantInit(value);
        switch (property_id) {
            case UIA_NamePropertyId:
                value->vt = VT_BSTR;
                value->bstrVal = itemBstr(rowName());
                return S_OK;
            case UIA_ControlTypePropertyId:
                value->vt = VT_I4;
                value->lVal = UIA_DataItemControlTypeId;
                return S_OK;
            case UIA_SelectionItemIsSelectedPropertyId:
                value->vt = VT_BOOL;
                value->boolVal = selectedRow() ? VARIANT_TRUE : VARIANT_FALSE;
                return S_OK;
            case UIA_IsEnabledPropertyId:
                value->vt = VT_BOOL;
                value->boolVal = table_->isEnabled() ? VARIANT_TRUE : VARIANT_FALSE;
                return S_OK;
            case UIA_IsOffscreenPropertyId: {
                // rowRect is logical, even for rows scrolled behind the header.
                // The virtual range can also include a look-ahead row.
                const auto [first, count] = table_->visibleRowRange();
                const bool in_view = table_->isVisible() && row_ >= first && row_ < first + count &&
                                     !table_->rowRect(row_).intersected(table_->rect()).isEmpty();
                value->vt = VT_BOOL;
                value->boolVal = in_view ? VARIANT_FALSE : VARIANT_TRUE;
                return S_OK;
            }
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
        if (attachment_.expired() || !validRow()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (provider == nullptr) {
            return E_INVALIDARG;
        }
        *provider = nullptr;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE Navigate(NavigateDirection direction,
                                       IRawElementProviderFragment** fragment) override {
        if (attachment_.expired() || !validRow()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (fragment == nullptr || table_ == nullptr) {
            return E_INVALIDARG;
        }
        *fragment = nullptr;
        if (direction == NavigateDirection_Parent) {
            *fragment = itemFragment(root_, table_);
        } else if (direction == NavigateDirection_NextSibling && table_->model() != nullptr &&
                   row_ + 1 < table_->model()->rowCount()) {
            *fragment = new TableRowProvider(window_, root_, table_, row_ + 1);
        } else if (direction == NavigateDirection_PreviousSibling && row_ > 0) {
            *fragment = new TableRowProvider(window_, root_, table_, row_ - 1);
        }
        if (*fragment != nullptr && direction == NavigateDirection_Parent) {
            (*fragment)->AddRef();
        }
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetRuntimeId(SAFEARRAY** runtime_id) override {
        if (attachment_.expired() || !validRow()) return UIA_E_ELEMENTNOTAVAILABLE;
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
        if (attachment_.expired() || !validRow()) return UIA_E_ELEMENTNOTAVAILABLE;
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
        if (attachment_.expired() || !validRow()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (roots == nullptr) {
            return E_INVALIDARG;
        }
        *roots = nullptr;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE SetFocus() override {
        if (attachment_.expired() || !validRow()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (table_ != nullptr) {
            table_->setFocus();
        }
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_FragmentRoot(
        IRawElementProviderFragmentRoot** root) override {
        if (attachment_.expired() || !validRow()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (root == nullptr) {
            return E_INVALIDARG;
        }
        *root = static_cast<IRawElementProviderFragmentRoot*>(root_.fragmentRootAddRef());
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE Select() override {
        if (attachment_.expired() || !validRow()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (table_ == nullptr) {
            return UIA_E_ELEMENTNOTAVAILABLE;
        }
        if (!validRow() || table_->isGroupRow(row_)) return UIA_E_ELEMENTNOTAVAILABLE;
        table_->selectRow(row_);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE AddToSelection() override {
        if (attachment_.expired() || !validRow() || table_->isGroupRow(row_)) return UIA_E_ELEMENTNOTAVAILABLE;
        if (!selectedRow()) table_->selectRow(row_, Modifier::Control);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE RemoveFromSelection() override {
        if (attachment_.expired() || !validRow()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (table_->multiSelect()) table_->selectionModel()->selectRow(row_, false);
        else if (table_->currentRow() == row_) table_->setCurrentRow(-1);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_IsSelected(BOOL* selected) override {
        if (attachment_.expired() || !validRow()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (selected == nullptr || table_ == nullptr) {
            return E_INVALIDARG;
        }
        *selected = selectedRow() ? TRUE : FALSE;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_SelectionContainer(
        IRawElementProviderSimple** container) override {
        if (attachment_.expired() || !validRow()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (container == nullptr || table_ == nullptr) {
            return E_INVALIDARG;
        }
        *container = nullptr;
        if (IRawElementProviderFragment* fragment = itemFragment(root_, table_);
            fragment != nullptr) {
            return fragment->QueryInterface(__uuidof(IRawElementProviderSimple),
                                            reinterpret_cast<void**>(container));
        }
        return S_OK;
    }

private:
    bool validRow() const {
        const auto model = model_.lock();
        return table_ && model && model == table_->itemModel() && row_ >= 0 && row_ < model->rowCount() &&
               (!key_ || model->rowKey(row_) == key_);
    }
    bool selectedRow() const {
        if (!validRow()) return false;
        return table_->multiSelect() ? table_->selectionModel()->isRowSelected(row_) : table_->currentRow() == row_;
    }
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
    std::weak_ptr<ItemModel> model_;
    std::optional<std::string> key_;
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
        std::vector<int> rows;
        if (table_->multiSelect() && table_->selectionModel()) rows = table_->selectionModel()->selectedRows();
        else if (table_->currentRow() >= 0) rows.push_back(table_->currentRow());
        *selection = ::SafeArrayCreateVector(VT_UNKNOWN, 0, static_cast<ULONG>(rows.size()));
        if (!*selection) return E_OUTOFMEMORY;
        LONG index = 0;
        for (int row : rows) {
            auto* item = new TableRowProvider(window_, root_, table_, row);
            IUnknown* unknown = static_cast<IRawElementProviderSimple*>(item);
            const auto result = ::SafeArrayPutElement(*selection, &index, unknown);
            unknown->Release();
            if (FAILED(result)) {
                ::SafeArrayDestroy(*selection);
                *selection = nullptr;
                return result;
            }
            ++index;
        }
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_CanSelectMultiple(BOOL* value) override {
        if (attachment_.expired()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (value == nullptr) {
            return E_INVALIDARG;
        }
        *value = table_ && table_->multiSelect() ? TRUE : FALSE;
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

IUnknown* createTableSelectionProvider(Window& window, UiaProviderHost& root, TableView* table) {
    return static_cast<IUnknown*>(new TableSelectionProvider(window, root, table));
}

}  // namespace aurora::detail
