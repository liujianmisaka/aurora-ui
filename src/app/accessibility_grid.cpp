// UI Automation grid providers.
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

class TableCellProvider final : public IRawElementProviderSimple,
                                public IRawElementProviderFragment,
                                public ITableItemProvider,
                                public IGridItemProvider,
                                public IValueProvider {
public:
    TableCellProvider(Window& window, UiaProviderHost& root, Widget* table, int row,
                      int column)
        : window_(window), root_(root), table_(table), record_(dynamic_cast<TableView*>(table), row),
          row_(row), column_(column) {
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
                value->bstrVal = itemBstr(cellText());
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
                value->boolVal = !table_->isVisible() || cellBounds().isEmpty() ? VARIANT_TRUE : VARIANT_FALSE;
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
            *fragment = itemFragment(root_, table_);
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
            // Focus handlers can synchronously replace the dataset.
            if (!available()) return UIA_E_ELEMENTNOTAVAILABLE;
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
        if (IRawElementProviderFragment* fragment = itemFragment(root_, table_);
            fragment != nullptr) {
            return fragment->QueryInterface(__uuidof(IRawElementProviderSimple),
                                            reinterpret_cast<void**>(grid));
        }
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE get_Value(BSTR* value) override {
        if (!available()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (!value) return E_INVALIDARG;
        *value = itemBstr(cellText());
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
        const auto& view = *static_cast<TableView*>(table_);
        return record_.valid(view, row_) && column_ >= 0 && column_ < view.model()->columnCount();
    }
    Rect cellBounds() const {
        if (!properties_) return WindowPrivate::tableCellRect(*static_cast<TableView*>(table_), row_, column_);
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
    WindowPrivate::TableRecord record_;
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

IUnknown* createTableGridProvider(Window& window, UiaProviderHost& root, TableView* table) {
    return static_cast<IUnknown*>(static_cast<ITableProvider*>(new TableGridProvider(window, root, table)));
}
IUnknown* createTableGridProvider(Window& window, UiaProviderHost& root, PropertyGrid* table) {
    return static_cast<ITableProvider*>(new TableGridProvider(window, root, table));
}

}  // namespace aurora::detail
