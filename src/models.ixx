// Headless data, proxy and selection models.
export module aurora.models;

import std;
import aurora.core;

namespace aurora::detail {

// The parent version is the dataset used to build this projection. Check the
// entire chain: the source can be inside its reset callback, before a proxy
// has even received changed. No per-command signal connections are needed.
struct Dataset {
    std::size_t version = 1;
    std::size_t changes = 0;
    std::weak_ptr<const Dataset> parent;
    std::size_t parentVersion = 0;

    bool current() const {
        if (!parentVersion) return true;
        const auto source = parent.lock();
        return source && source->version == parentVersion && source->current();
    }

    void reset() {
        ++version;
        if (auto source = parent.lock()) parentVersion = source->version;
    }
};

struct ModelAccess;
}  // namespace aurora::detail

export namespace aurora {

class ItemModel;

namespace detail {
// Shared by model history and UI consumers. Does not retain the model.
class DatasetRef {
public:
    DatasetRef() = default;
    explicit DatasetRef(const ItemModel& model);
    [[nodiscard]] bool current() const;
    [[nodiscard]] bool matches(const ItemModel& model) const;
private:
    std::weak_ptr<const Dataset> owner_;
    std::size_t version_ = 0;
};
}  // namespace detail

// Generic item model roles used by the P7 model framework.
enum class ItemRole : std::uint16_t {
    Display = 0,
    Edit = 1,
    ToolTip = 2,
    CheckState = 3,
    User = 1000,
};

struct ItemIndex {
    int row = -1;
    int column = -1;

    [[nodiscard]] bool isValid() const noexcept { return row >= 0 && column >= 0; }
    bool operator==(const ItemIndex&) const = default;
};

// Describes the current changed emission. Rows and columns are zero-based.
// A move's destination is the first row of the block after the move.
enum class ItemChangeKind { All, Cells, Insert, Remove, Move, Reset };
struct ItemChange {
    ItemChangeKind kind = ItemChangeKind::All;
    int firstRow = 0;
    int count = 0;
    int firstColumn = -1;
    int lastColumn = -1;
    std::optional<ItemRole> role;
    int destination = -1;
};

class ItemModel {
public:
    ItemModel() = default;
    virtual ~ItemModel() = default;
    ItemModel(const ItemModel&) = delete;
    ItemModel& operator=(const ItemModel&) = delete;

    [[nodiscard]] virtual int rowCount() const = 0;
    [[nodiscard]] virtual int columnCount() const = 0;
    [[nodiscard]] virtual std::optional<std::string> data(const ItemIndex& index,
                                                          ItemRole role) const = 0;
    virtual bool setData(const ItemIndex& index, ItemRole role, std::string value) {
        (void)index;
        (void)role;
        (void)value;
        return false;
    }
    [[nodiscard]] virtual std::optional<std::string> headerData(int column) const {
        (void)column;
        return std::nullopt;
    }
    virtual void sort(int column, bool ascending) {
        (void)column;
        (void)ascending;
    }
    [[nodiscard]] virtual std::optional<std::string> text(const ItemIndex& index) const {
        return data(index, ItemRole::Display);
    }

    // Keyed models return a unique immutable key for every record. Override
    // rowForKey with an index for large stores. A missing key maps to -1.
    [[nodiscard]] virtual std::optional<std::string> rowKey(int row) const;
    [[nodiscard]] virtual int rowForKey(std::string_view key) const;
    [[nodiscard]] ItemChange activeChange() const noexcept { return *change_; }
    void notifyCellsChanged(ItemIndex first, ItemIndex last,
                            std::optional<ItemRole> role = {});
    void notifyRowsInserted(int first, int count);
    void notifyRowsRemoved(int first, int count);
    void notifyRowsMoved(int first, int count, int destination);
    void notifyChanged() { publish({}); }
    void notifyReset() { publish({.kind = ItemChangeKind::Reset}); }

    Signal<void()> changed;
    Signal<void()> reset;

protected:
    void publish(ItemChange change);

private:
    friend struct detail::ModelAccess;
    friend class detail::DatasetRef;
    std::shared_ptr<detail::Dataset> dataset_ = std::make_shared<detail::Dataset>();
    std::shared_ptr<ItemChange> change_ = std::make_shared<ItemChange>();
};

// Undoable edits require a key. Stale values and missing records reject replay.
bool editItem(UndoStack& stack, const std::shared_ptr<ItemModel>& model,
              ItemIndex index, std::string value, std::string label = "Edit");

// Sorting/filtering proxy over an ItemModel. Visible rows are stored in a
// source-row map, so views can virtualize without copying the data.
class SortFilterProxyModel final : public ItemModel {
public:
    using RowFilter = std::function<bool(const ItemIndex& source_index)>;

    explicit SortFilterProxyModel(std::shared_ptr<ItemModel> source = nullptr);

    void setSource(std::shared_ptr<ItemModel> source);
    [[nodiscard]] std::shared_ptr<ItemModel> source() const noexcept { return source_; }

    void setFilter(RowFilter filter);
    void clearFilter();
    void setSort(int column, bool ascending);
    void clearSort();
    void refresh();

    [[nodiscard]] ItemIndex mapToSource(const ItemIndex& proxy_index) const;
    [[nodiscard]] ItemIndex mapFromSource(const ItemIndex& source_index) const;
    [[nodiscard]] int sourceRow(int proxy_row) const;

    [[nodiscard]] int rowCount() const override;
    [[nodiscard]] int columnCount() const override;
    [[nodiscard]] std::optional<std::string> data(const ItemIndex& index,
                                                  ItemRole role) const override;
    bool setData(const ItemIndex& index, ItemRole role, std::string value) override;
    [[nodiscard]] std::optional<std::string> headerData(int column) const override;
    void sort(int column, bool ascending) override;
    std::optional<std::string> rowKey(int row) const override;
    int rowForKey(std::string_view key) const override;

private:
    void rebuild();
    void reindex();
    bool before(int a, int b) const;
    void sourceChanged(ItemChange change);
    void adjustCells(ItemChange change);
    void readKey(int row);

    std::shared_ptr<ItemModel> source_;
    RowFilter filter_;
    int sort_column_ = -1;
    bool sort_ascending_ = true;
    std::vector<int> rows_;
    ScopedConnection source_changed_;
    std::vector<int> inverse_;
    std::vector<std::string> keys_;
};

// Flat projection with collapsible headers. Data rows retain source keys.
class GroupedItemModel final : public ItemModel {
public:
    GroupedItemModel(std::shared_ptr<ItemModel> source, int column);
    void setGroupColumn(int column);
    bool toggle(int row);
    [[nodiscard]] bool isGroup(int row) const;
    [[nodiscard]] int sourceRow(int row) const;
    int rowCount() const override;
    int columnCount() const override;
    std::optional<std::string> rowKey(int row) const override;
    int rowForKey(std::string_view key) const override;
    std::optional<std::string> headerData(int column) const override;
    std::optional<std::string> data(const ItemIndex& index, ItemRole role) const override;
    bool setData(const ItemIndex& index, ItemRole role, std::string value) override;
    void sort(int column, bool ascending) override;
private:
    void rebuild();
    void sourceChanged();
    std::shared_ptr<ItemModel> source_;
    int column_;
    std::vector<int> rows_, inverse_;
    std::map<int, std::pair<std::string, int>> headers_;
    std::set<std::string> collapsed_;
    ScopedConnection subscription_;
};

// Row selection model shared by multiple views.
class ItemSelectionModel final {
public:
    explicit ItemSelectionModel(std::shared_ptr<ItemModel> model = nullptr);
    ItemSelectionModel(ItemSelectionModel&& other);
    ItemSelectionModel& operator=(ItemSelectionModel&& other);

    void setModel(std::shared_ptr<ItemModel> model);
    [[nodiscard]] std::shared_ptr<ItemModel> model() const noexcept { return model_; }

    void setCurrentRow(int row);
    [[nodiscard]] int currentRow() const noexcept { return current_row_; }

    void selectRow(int row, bool select = true);
    // Opt in only for keyed, filtered models. The predicate queries the unfiltered store.
    void retainHiddenKeys(std::function<bool(std::string_view)> exists);
    [[nodiscard]] const std::set<std::string>& hiddenKeys() const noexcept { return hidden_; }
    void discardHidden();
    void replaceSelection(std::vector<int> rows, int current);
    void clear();
    [[nodiscard]] bool isRowSelected(int row) const;
    [[nodiscard]] const std::vector<int>& selectedRows() const noexcept { return selected_; }

    Signal<void(int)> currentChanged;
    Signal<void()> selectionChanged;

private:
    std::shared_ptr<ItemModel> model_;
    int current_row_ = -1;
    std::vector<int> selected_;
    std::optional<std::string> current_key_;
    std::unordered_map<int, std::string> selected_keys_;
    std::function<bool(std::string_view)> exists_;
    std::set<std::string> hidden_;
    void reconcile();
    void observe();
    ScopedConnection model_changed_;
    ScopedConnection model_reset_;
};

// Debug-time conformance monitor for keyed models. Attach after the selection model.
class ModelCheck final {
public:
    explicit ModelCheck(std::shared_ptr<ItemModel> model, std::shared_ptr<ItemSelectionModel> selection = {});
    ModelCheck(const ModelCheck&) = delete;
    ModelCheck& operator=(const ModelCheck&) = delete;
    [[nodiscard]] const std::string& error() const noexcept { return error_; }
    [[nodiscard]] bool ok() const noexcept { return error_.empty(); }
private:
    void inspect(ItemChange change);
    std::shared_ptr<ItemModel> model_;
    std::shared_ptr<ItemSelectionModel> selection_;
    std::vector<std::string> keys_;
    std::string error_;
    ScopedConnection subscription_;
};

// A target set is independent of visible positions. Revisions come from the authoritative store.
class ItemTargets {
public:
    using Revision = std::function<std::optional<std::uint64_t>(std::string_view)>;
    [[nodiscard]] static std::optional<ItemTargets> capture(const ItemModel& model,
        std::span<const std::string> keys, const Revision& revision);
    [[nodiscard]] bool current(const ItemModel& model, const Revision& revision) const;
    [[nodiscard]] const std::vector<std::string>& keys() const noexcept { return keys_; }
private:
    explicit ItemTargets(const ItemModel& model) : dataset_(model) {}
    detail::DatasetRef dataset_;
    std::vector<std::string> keys_;
    std::vector<std::uint64_t> revisions_;
};

// Legacy table contract. Announce data changes via notifyChanged().

class TableModel {

public:

    TableModel() = default;

    virtual ~TableModel() = default;

    TableModel(const TableModel&) = delete;

    TableModel& operator=(const TableModel&) = delete;

    [[nodiscard]] virtual int rowCount() const = 0;

    [[nodiscard]] virtual int columnCount() const = 0;

    [[nodiscard]] virtual std::optional<std::string> rowKey(int) const { return {}; }

    [[nodiscard]] virtual std::string cellText(int row, int column) const = 0;

    [[nodiscard]] virtual std::string headerText(int column) const { (void)column; return {}; }

    // Optional sorting hook; the default implementation is a no-op.

    virtual void sort(int column, bool ascending) { (void)column; (void)ascending; }

    // Optional editing hook. Return true when the model accepted the new value;
    // TableView then refreshes and emits cellEdited. Default is read-only.
    virtual bool setCellText(int row, int column, std::string text) {
        (void)row;
        (void)column;
        (void)text;
        return false;
    }

    // Emitted when row/cell data changes; TableView refreshes automatically.

    void notifyChanged() { changed.emit(); }
    // Keep one changed notification for legacy consumers. Adapters also
    // need to distinguish a dataset replacement from an ordinary refresh.
    void notifyReset() {
        dataset_->reset();
        changed.emit();
    }

    Signal<void()> changed;

private:
    friend struct detail::ModelAccess;
    std::shared_ptr<detail::Dataset> dataset_ = std::make_shared<detail::Dataset>();

};

// Filtering proxy over a source TableModel. TableView paints only visible rows,
// so this also provides a simple virtualization/filter contract.
class FilteredTableModel final : public TableModel {
public:
    using RowFilter = std::function<bool(int source_row)>;

    explicit FilteredTableModel(std::shared_ptr<TableModel> source,
                                RowFilter filter = {});

    void setSource(std::shared_ptr<TableModel> source);

    void setFilter(RowFilter filter);

    void refresh();

    [[nodiscard]] int sourceRow(int visible_row) const;

    [[nodiscard]] int rowCount() const override;
    [[nodiscard]] int columnCount() const override;
    [[nodiscard]] std::optional<std::string> rowKey(int row) const override;
    [[nodiscard]] std::string cellText(int row, int column) const override;
    [[nodiscard]] std::string headerText(int column) const override;
    void sort(int column, bool ascending) override;
    bool setCellText(int row, int column, std::string text) override;

private:
    std::shared_ptr<TableModel> source_;
    SortFilterProxyModel proxy_;
    ScopedConnection source_changed_;
};

// Page window over a source model; useful for large result sets.
class PagedTableModel final : public TableModel {
public:
    explicit PagedTableModel(std::shared_ptr<TableModel> source, int page_size = 100);

    void setSource(std::shared_ptr<TableModel> source);
    void setPageSize(int page_size);
    [[nodiscard]] int pageSize() const noexcept { return page_size_; }

    void setPage(int page);
    [[nodiscard]] int page() const noexcept { return page_; }
    [[nodiscard]] int pageCount() const;
    void refresh();

    [[nodiscard]] int sourceRow(int page_row) const;

    [[nodiscard]] int rowCount() const override;
    [[nodiscard]] int columnCount() const override;
    [[nodiscard]] std::optional<std::string> rowKey(int row) const override;
    [[nodiscard]] std::string cellText(int row, int column) const override;
    [[nodiscard]] std::string headerText(int column) const override;
    void sort(int column, bool ascending) override;
    bool setCellText(int row, int column, std::string text) override;

private:
    std::shared_ptr<TableModel> source_;
    int page_size_ = 100;
    int page_ = 0;
    ScopedConnection source_changed_;
};

// Explicit adapters also allow mixed chains of legacy and role-based models.
[[nodiscard]] std::shared_ptr<ItemModel> asItemModel(std::shared_ptr<TableModel> table);
[[nodiscard]] std::shared_ptr<TableModel> asTableModel(std::shared_ptr<ItemModel> items);

}  // namespace aurora

namespace aurora::detail {
struct ModelAccess {
    static std::size_t changes(const ItemModel& model) { return model.dataset_->changes; }

    template<class Model, class Source>
    static void follow(Model& model, const Source* source) {
        auto& state = *model.dataset_;
        ++state.version;
        state.parent = source ? source->dataset_ : nullptr;
        state.parentVersion = source ? source->dataset_->version : 0;
    }

    template<class Model>
    static void forward(Model& model) {
        if (model.dataset_->current()) model.notifyChanged();
        else model.notifyReset();
    }
};
}  // namespace aurora::detail
