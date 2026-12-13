// Aurora UI: page window proxy model.
module aurora.models;

import std;

namespace aurora {

PagedTableModel::PagedTableModel(std::shared_ptr<TableModel> source, int page_size)
    : source_(std::move(source)), page_size_(std::max(1, page_size)) {
    detail::ModelAccess::follow(*this, source_.get());
    if (source_ != nullptr) {
        source_changed_ = source_->changed.connect([this] { refresh(); });
    }
}

void PagedTableModel::setSource(std::shared_ptr<TableModel> source) {
    source_changed_ = ScopedConnection();
    source_ = std::move(source);
    detail::ModelAccess::follow(*this, source_.get());
    if (source_ != nullptr) {
        source_changed_ = source_->changed.connect([this] { refresh(); });
    }
    page_ = 0;
    notifyReset();
}

void PagedTableModel::setPageSize(int page_size) {
    page_size_ = std::max(1, page_size);
    page_ = 0;
    refresh();
}

void PagedTableModel::setPage(int page) {
    page_ = std::clamp(page, 0, std::max(0, pageCount() - 1));
    refresh();
}

int PagedTableModel::pageCount() const {
    if (source_ == nullptr) {
        return 0;
    }
    return 1 + (std::max(1, source_->rowCount()) - 1) / page_size_;
}

void PagedTableModel::refresh() {
    page_ = std::clamp(page_, 0, std::max(0, pageCount() - 1));
    detail::ModelAccess::forward(*this);
}

int PagedTableModel::sourceRow(int page_row) const {
    if (page_row < 0 || page_row >= rowCount()) {
        return -1;
    }
    return page_ * page_size_ + page_row;
}

int PagedTableModel::rowCount() const {
    if (source_ == nullptr) {
        return 0;
    }
    const int total = source_->rowCount();
    const int start = page_ * page_size_;
    return std::clamp(total - start, 0, page_size_);
}

int PagedTableModel::columnCount() const {
    return source_ != nullptr ? source_->columnCount() : 0;
}

std::optional<std::string> PagedTableModel::rowKey(int row) const {
    const int index = sourceRow(row);
    return index < 0 || !source_ ? std::nullopt : source_->rowKey(index);
}

std::string PagedTableModel::cellText(int row, int column) const {
    const int mapped = sourceRow(row);
    return mapped >= 0 ? source_->cellText(mapped, column) : std::string{};
}

std::string PagedTableModel::headerText(int column) const {
    return source_ != nullptr ? source_->headerText(column) : std::string{};
}

void PagedTableModel::sort(int column, bool ascending) {
    if (source_ != nullptr) {
        bool notified = false;
        ScopedConnection watch(source_->changed.connect([&] { notified = true; }));
        source_->sort(column, ascending);
        if (!notified) refresh();
    }
}

bool PagedTableModel::setCellText(int row, int column, std::string text) {
    const int mapped = sourceRow(row);
    return mapped >= 0 && source_ != nullptr &&
           source_->setCellText(mapped, column, std::move(text));
}

}  // namespace aurora
