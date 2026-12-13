module aurora.models;

import std;

namespace aurora {
namespace {

class ItemModelTableAdapter final : public TableModel {
public:
    explicit ItemModelTableAdapter(std::shared_ptr<ItemModel> source)
        : source_(std::move(source)) {
        detail::ModelAccess::follow(*this, source_.get());
        if (source_ != nullptr) {
            changed_connection_ = source_->changed.connect([this] { detail::ModelAccess::forward(*this); });
        }
    }

    std::optional<std::string> rowKey(int row) const override { return source_->rowKey(row); }
    std::shared_ptr<ItemModel> items() const { return source_; }

    [[nodiscard]] int rowCount() const override {
        return source_ != nullptr ? source_->rowCount() : 0;
    }
    [[nodiscard]] int columnCount() const override {
        return source_ != nullptr ? source_->columnCount() : 0;
    }
    [[nodiscard]] std::string cellText(int row, int column) const override {
        if (source_ == nullptr) {
            return {};
        }
        return source_->data(ItemIndex{row, column}, ItemRole::Display).value_or("");
    }
    [[nodiscard]] std::string headerText(int column) const override {
        if (source_ == nullptr) {
            return {};
        }
        return source_->headerData(column).value_or("");
    }
    void sort(int column, bool ascending) override {
        if (source_ != nullptr) {
            source_->sort(column, ascending);
        }
    }
    bool setCellText(int row, int column, std::string text) override {
        if (source_ == nullptr) {
            return false;
        }
        const ItemIndex index{row, column};
        const detail::DatasetRef dataset(*source_);
        if (!dataset.current()) return false;
        const auto changes = detail::ModelAccess::changes(*source_);
        if (source_->setData(index, ItemRole::Edit, text)) return true;
        // Display-only models still get a fallback. A rejecting Edit handler
        // can synchronously move the row or even replace the entire source.
        return dataset.current() && detail::ModelAccess::changes(*source_) == changes &&
               source_->setData(index, ItemRole::Display, std::move(text));
    }

private:
    std::shared_ptr<ItemModel> source_;
    ScopedConnection changed_connection_;
};

class TableItemAdapter final : public ItemModel {
public:
    explicit TableItemAdapter(std::shared_ptr<TableModel> model) : table_(std::move(model)) {
        detail::ModelAccess::follow(*this, table_.get());
        connection_ = table_->changed.connect([this] { detail::ModelAccess::forward(*this); });
    }
    std::optional<std::string> rowKey(int row) const override { return table_->rowKey(row); }
    int rowCount() const override { return table_->rowCount(); }
    int columnCount() const override { return table_->columnCount(); }
    std::optional<std::string> data(const ItemIndex& index, ItemRole role) const override {
        if (!contains(index) || (role != ItemRole::Display && role != ItemRole::Edit)) return std::nullopt;
        return table_->cellText(index.row, index.column);
    }
    bool setData(const ItemIndex& index, ItemRole role, std::string value) override {
        return role == ItemRole::Edit && contains(index) &&
               table_->setCellText(index.row, index.column, std::move(value));
    }
    std::optional<std::string> headerData(int column) const override {
        if (column < 0 || column >= columnCount()) return std::nullopt;
        return table_->headerText(column);
    }
    void sort(int column, bool ascending) override { table_->sort(column, ascending); }

private:
    bool contains(const ItemIndex& index) const {
        return index.isValid() && index.row < rowCount() && index.column < columnCount();
    }
    std::shared_ptr<TableModel> table_;
    ScopedConnection connection_;
};
}  // namespace

std::shared_ptr<ItemModel> asItemModel(std::shared_ptr<TableModel> table) {
    if (const auto adapter = std::dynamic_pointer_cast<ItemModelTableAdapter>(table))
        return adapter->items();
    return table ? std::make_shared<TableItemAdapter>(std::move(table)) : nullptr;
}

std::shared_ptr<TableModel> asTableModel(std::shared_ptr<ItemModel> items) {
    return items ? std::make_shared<ItemModelTableAdapter>(std::move(items)) : nullptr;
}

}  // namespace aurora
