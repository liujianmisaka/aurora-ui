// Column order, frozen columns and horizontal scrolling.
module aurora.ui;

import std;

namespace aurora {

std::string TableView::columnFilter(std::string_view field) const {
    auto it = column_filters_.find(field);
    return it == column_filters_.end() ? std::string{} : it->second;
}

Status TableView::prepareColumnFilters() {
    if (!item_model_ || mapped_.empty())
        return std::unexpected(Error::make(ErrorCode::InvalidArgument, "Expected a mapped model"));
    if (filter_proxy_) return {};
    auto projection = std::make_shared<SortFilterProxyModel>(item_model_);
    auto old = selection_;
    bindModels(asTableModel(projection), projection);
    filter_proxy_ = projection;
    if (old) selection_->replaceSelection(old->selectedRows(), old->currentRow());
    return {};
}

Status TableView::setColumnFilter(std::string_view field, std::string query) {
    if (!item_model_ || std::ranges::find(mapped_, field, &TableColumnSpec::key) == mapped_.end())
        return std::unexpected(Error::make(ErrorCode::NotFound, "Unknown column"));
    if (columnFilter(field) == query) return {};
    auto filters = column_filters_;
    if (query.empty()) filters.erase(std::string(field));
    else filters[std::string(field)] = std::move(query);
    if (auto ready = prepareColumnFilters(); !ready) return ready;
    auto proxy = filter_proxy_;
    column_filters_ = std::move(filters);
    std::vector<std::pair<int,std::string>> terms;
    for (auto& [key, text] : column_filters_) {
        auto col = std::ranges::find(mapped_, key, &TableColumnSpec::key);
        terms.emplace_back(static_cast<int>(col - mapped_.begin()), text);
    }
    if (terms.empty()) proxy->clearFilter();
    else proxy->setFilter([terms, source=proxy->source()](const ItemIndex& row) {
        for (const auto& [col, text] : terms)
            if (!source->text({row.row, col}).value_or("").contains(text)) return false;
        return true;
    });
    return {};
}

std::string TableView::saveColumnState() const {
    if (mapped_.empty()) return {};
    std::ostringstream out;
    out.imbue(std::locale::classic());
    out << "columns1" << std::setprecision(std::numeric_limits<float>::max_digits10);
    for (int i : columnOrder())
        out << ' ' << std::quoted(mapped_.at(i).key) << ' ' << columnWidth(i);
    return out.str();
}

Status TableView::restoreColumnState(std::string_view state) {
    auto invalid = []() -> Status {
        return std::unexpected(Error::make(ErrorCode::InvalidFormat, "Invalid column state"));
    };
    std::istringstream in{std::string(state)};
    in.imbue(std::locale::classic());
    std::string key;
    if (mapped_.empty() || !(in >> key) || key != "columns1") return invalid();
    std::vector<float> widths(mapped_.size());
    std::vector<int> order;
    while (order.size() < mapped_.size()) {
        float width{};
        if (!(in >> std::quoted(key) >> width) || !std::isfinite(width) || width <= 0 || width > 65536)
            return invalid();
        auto col = std::ranges::find(mapped_, key, &TableColumnSpec::key);
        const auto index = static_cast<int>(col - mapped_.begin());
        if (col == mapped_.end() || widths[index] != 0) return invalid();
        widths[index] = width;
        order.push_back(index);
    }
    if (in >> key) return invalid();
    column_order_ = std::move(order);
    column_widths_ = std::move(widths);
    columnsChanged();
    return {};
}

Status TableView::setColumnSpecs(std::vector<TableColumnSpec> columns) {
    std::set<std::string> unique;
    for (auto& spec : columns)
        if (spec.key.empty() || !unique.insert(spec.key).second || !std::isfinite(spec.width) || spec.width <= 0)
            return std::unexpected(Error::make(ErrorCode::InvalidArgument, "invalid or duplicate column: " + spec.key));
    if (model_) return std::unexpected(Error::make(ErrorCode::InvalidArgument, "define columns before the model"));
    specs_ = std::move(columns);
    return {};
}

Status TableView::setMappedModel(std::shared_ptr<TableModel> model, std::span<const std::string> keys) {
    if (!model || !std::cmp_equal(model->columnCount(), keys.size()) || keys.size() != specs_.size())
        return std::unexpected(Error::make(ErrorCode::InvalidArgument, "column count mismatch"));
    std::vector<TableColumnSpec> mapped(keys.size());
    std::vector<int> order;
    std::vector<float> widths(keys.size());
    for (const auto& spec : specs_) {
        const auto pos = std::ranges::find(keys, spec.key);
        if (pos == keys.end())
            return std::unexpected(Error::make(ErrorCode::NotFound, "missing field: " + spec.key));
        const int index = static_cast<int>(pos - keys.begin());
        mapped[index] = spec;
        widths[index] = spec.width;
        order.push_back(index);
    }
    mapped_ = std::move(mapped);
    column_order_ = std::move(order);
    column_widths_ = std::move(widths);
    bindModels(model, asItemModel(model));
    columnsChanged();
    return {};
}

float TableView::columnWidthFor(int column) const {
    const Rect area = rect();
    const int columns = model_ != nullptr ? std::max(1, model_->columnCount()) : 1;
    if (column < 0 || column >= columns) {
        return 0.0f;
    }
    if (static_cast<int>(column_widths_.size()) == columns &&
        column_widths_[static_cast<std::size_t>(column)] > 0.0f) {
        return column_widths_[static_cast<std::size_t>(column)];
    }
    return area.width / static_cast<float>(columns);
}

float TableView::columnOffsetForVisual(int visual_column) const {
    float offset = 0.0f;
    for (int index = 0; index < visual_column; ++index) {
        offset += columnWidthFor(modelColumnForVisual(index));
    }
    return offset;
}

float TableView::maxHorizontalOffset() const {
    const int columns = model_ != nullptr ? model_->columnCount() : 0;
    float total = 0.0f;
    for (int index = 0; index < columns; ++index) {
        total += columnWidthFor(modelColumnForVisual(index));
    }
    return std::max(0.0f, total - rect().width);
}

float TableView::columnXForVisual(int visual_column) const {
    return rect().x + columnOffsetForVisual(visual_column) -
           (visual_column < frozen_columns_ ? 0.0f : horizontal_offset_);
}

std::vector<TableView::ColumnLayout> TableView::visibleColumns() const {
    std::vector<ColumnLayout> result;
    const int count = model_ ? model_->columnCount() : 0;
    const int frozen = std::clamp(frozen_columns_, 0, count);
    const Rect area = rect();
    const float split = std::min(area.right(), area.x + columnOffsetForVisual(frozen));
    const Rect pinned{area.x, area.y, split - area.x, area.height};
    const Rect scrolling{split, area.y, area.right() - split, area.height};
    float offset = 0;
    for (int visual = 0; visual < count; ++visual) {
        const int column = modelColumnForVisual(visual);
        const float width = columnWidthFor(column);
        const Rect band = visual < frozen ? pinned : scrolling;
        const float x = area.x + offset - (visual < frozen ? 0.0f : horizontal_offset_);
        const Rect logical{x, area.y, width, area.height};
        if (!logical.intersected(band).isEmpty()) result.push_back({visual, column, logical, band});
        offset += width;
    }
    return result;
}

int TableView::visualColumnAtX(float x) const {
    for (const auto& slot : visibleColumns()) {
        if (slot.logical.intersected(slot.band).contains(Point{x, rect().y})) return slot.visual;
    }
    return -1;
}

void TableView::columnsChanged() {
    horizontal_offset_ = std::clamp(horizontal_offset_, 0.0f, maxHorizontalOffset());
    positionEditor();
    update();
}

void TableView::setFrozenColumnCount(int count) {
    const int columns = model_ != nullptr ? model_->columnCount() : 0;
    frozen_columns_ = std::clamp(count, 0, columns);
    columnsChanged();
}

void TableView::setHorizontalOffset(float offset) {
    horizontal_offset_ = offset;
    columnsChanged();
}

void TableView::ensureColumnOrder() const {
    const int columns = model_ != nullptr ? model_->columnCount() : 0;
    if (static_cast<int>(column_order_.size()) != columns) {
        column_order_.resize(static_cast<std::size_t>(columns));
        for (int index = 0; index < columns; ++index) {
            column_order_[static_cast<std::size_t>(index)] = index;
        }
    }
}

int TableView::modelColumnForVisual(int visual_column) const {
    ensureColumnOrder();
    if (visual_column < 0 || visual_column >= static_cast<int>(column_order_.size())) {
        return -1;
    }
    return column_order_[static_cast<std::size_t>(visual_column)];
}

int TableView::visualColumnForModel(int model_column) const {
    ensureColumnOrder();
    for (int index = 0; index < static_cast<int>(column_order_.size()); ++index) {
        if (column_order_[static_cast<std::size_t>(index)] == model_column) {
            return index;
        }
    }
    return 0;
}

void TableView::moveColumn(int from_visual, int to_visual) {
    const int columns = model_ != nullptr ? model_->columnCount() : 0;
    if (from_visual < 0 || to_visual < 0 || from_visual >= columns || to_visual >= columns ||
        from_visual == to_visual) {
        return;
    }
    ensureColumnOrder();
    const int moved = column_order_[static_cast<std::size_t>(from_visual)];
    column_order_.erase(column_order_.begin() + from_visual);
    column_order_.insert(column_order_.begin() + to_visual, moved);
    columnsChanged();
}

void TableView::resetColumnOrder() {
    column_order_.clear();
    ensureColumnOrder();
    columnsChanged();
}

std::vector<int> TableView::columnOrder() const {
    ensureColumnOrder();
    return column_order_;
}

void TableView::setColumnWidth(int column, float width) {
    const int columns = model_ != nullptr ? std::max(1, model_->columnCount()) : 0;
    if (column < 0 || column >= columns || width <= 0.0f) {
        return;
    }
    column_widths_.resize(static_cast<std::size_t>(columns), 0.0f);
    column_widths_[static_cast<std::size_t>(column)] = width;
    columnsChanged();
}

float TableView::columnWidth(int column) const {
    return columnWidthFor(column);
}

void TableView::resetColumnWidths() {
    column_widths_.clear();
    columnsChanged();
}

}  // namespace aurora
