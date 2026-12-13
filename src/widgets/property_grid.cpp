// Aurora module implementation unit: reflection-free property grid.
module aurora.ui;

import std;

namespace aurora {

namespace {

constexpr float kCategoryRowHeight = 26.0f;
constexpr float kGridPadding = 6.0f;

struct LayoutRow {
    int item = -1;
    bool category = false;
    std::string label;
};

[[nodiscard]] std::vector<LayoutRow> buildLayout(const std::vector<PropertyEntry>& items) {
    std::vector<LayoutRow> rows;
    rows.reserve(items.size() * 2);
    std::string current_category;
    for (int index = 0; index < static_cast<int>(items.size()); ++index) {
        const PropertyEntry& item = items[static_cast<std::size_t>(index)];
        if (index == 0 || item.category != current_category) {
            current_category = item.category;
            if (!current_category.empty()) {
                rows.push_back(LayoutRow{-1, true, current_category});
            }
        }
        rows.push_back(LayoutRow{index, false, item.name.empty() ? item.key : item.name});
    }
    return rows;
}

[[nodiscard]] std::string_view keyOf(const PropertyEntry& item) {
    return item.key.empty() ? std::string_view(item.name) : std::string_view(item.key);
}

[[nodiscard]] bool isBoolean(const PropertyEntry& item) {
    return item.choices.empty() &&
           (item.value == "true" || item.value == "false");
}

[[nodiscard]] std::string displayValue(const PropertyEntry& item) {
    if (isBoolean(item)) {
        return item.value == "true" ? "On" : "Off";
    }
    return item.value;
}

}  // namespace

PropertyGrid::PropertyGrid() : Widget("PropertyGrid") {
    setFocusPolicy(FocusPolicy::StrongFocus);
    setCursor(CursorShape::Arrow);
}

PropertyGrid::~PropertyGrid() {
    editor_submitted_.disconnect();
}

void PropertyGrid::setProperties(std::vector<PropertyEntry> properties) {
    finishEdit(false);
    ++revision_;
    errors_.clear();
    properties_ = std::move(properties);
    const int previous = selected_;
    selected_ = properties_.empty() ? -1 : 0;
    if (previous != selected_) {
        selectionChanged.emit(selected_);
    }
    update();
}

std::string PropertyGrid::value(std::string_view key) const {
    for (const PropertyEntry& item : properties_) {
        if (keyOf(item) == key) {
            return item.value;
        }
    }
    return {};
}

void PropertyGrid::setEditorFactory(std::string key, EditorFactory factory) {
    finishEdit(false);
    if (factory) editors_[std::move(key)] = std::move(factory);
    else editors_.erase(key);
}

void PropertyGrid::setValidator(std::string key, Validator validator) {
    errors_.erase(key);
    if (validator) validators_[std::move(key)] = std::move(validator);
    else validators_.erase(key);
}

std::string PropertyGrid::validationError(std::string_view key) const {
    auto it = errors_.find(key);
    return it != errors_.end() ? it->second : std::string{};
}

bool PropertyGrid::setValue(std::string_view key, std::string value, bool emit_change) {
    for (PropertyEntry& item : properties_) {
        if (keyOf(item) != key) {
            continue;
        }
        if (item.read_only) {
            return false;
        }
        const auto id = std::string(key);
        if (auto it = validators_.find(id); it != validators_.end()) {
            const auto revision = revision_;
            auto validate = it->second;
            auto result = validate(value);
            if (revision != revision_) return false;
            if (!result) {
                errors_[id] = result.error().message;
                update();
                editRejected.emit(id, result.error().message);
                return false;
            }
        }
        if (errors_.erase(id)) update();
        if (item.value == value) {
            return true;
        }
        ++revision_;
        item.value = std::move(value);
        update();
        if (emit_change) {
            // A slot may replace the entire property list before the next slot runs.
            const std::string changed_key(keyOf(item));
            const std::string changed_value(item.value);
            valueChanged.emit(changed_key, changed_value);
        }
        return true;
    }
    return false;
}

void PropertyGrid::setSelectedIndex(int index) {
    const int clamped = std::clamp(index, properties_.empty() ? -1 : 0,
                                   static_cast<int>(properties_.size()) - 1);
    if (clamped == selected_) {
        return;
    }
    selected_ = clamped;
    update();
    selectionChanged.emit(selected_);
}

void PropertyGrid::setRowHeight(float height) {
    row_height_ = std::max(20.0f, height);
    update();
}

void PropertyGrid::beginEdit(int index) {
    if (index < 0 || index >= static_cast<int>(properties_.size())) {
        return;
    }
    PropertyEntry& item = properties_[static_cast<std::size_t>(index)];
    const auto factory = editors_.find(keyOf(item));
    if (item.read_only || (factory == editors_.end() && (!item.choices.empty() || isBoolean(item)))) {
        return;
    }
    finishEdit(false);
    const Rect area = rowRect(index);
    const Rect value_rect{area.x + area.width * 0.48f, area.y + 2.0f,
                          area.width * 0.52f - 2.0f, area.height - 4.0f};
    if (factory != editors_.end()) {
        session_ = std::make_shared<int>(0);
        const std::weak_ptr<int> session = session_;
        const auto id = std::string(keyOf(item));
        EditorContext context{id, item.value, [this, session, id](std::string next) {
            if (session.expired()) return;
            finishEdit(false);
            setValue(id, std::move(next));
        }, [this, session] { if (!session.expired()) cancelEdit(); }};
        auto create = factory->second;
        auto custom = create(context);
        if (session.expired()) return;
        if (!custom) {
            session_.reset();
            return;
        }
        editing_index_ = index;
        custom_editor_ = &addChild(std::move(custom));
        custom_editor_->setGeometry(value_rect);
        custom_editor_->setFocus();
        setSelectedIndex(index);
        update();
        return;
    }
    TextBox& editor = emplaceChild<TextBox>(item.value);
    editor.setGeometry(value_rect);
    editor.setPlaceholder("value");
    editor.selectRange(0, static_cast<int>(item.value.size()));
    editor_ = &editor;
    editing_index_ = index;
    editor_submitted_ = editor.submitted.connect([this] { commitEdit(); });
    editor.setFocus();
    setSelectedIndex(index);
    update();
}

void PropertyGrid::commitEdit() {
    detail::DispatchScope dispatch;
    if (editor_ == nullptr) {
        return;
    }
    const std::string text = editor_->text();
    const int index = editing_index_;
    const std::string key =
        index >= 0 && index < static_cast<int>(properties_.size())
            ? std::string(keyOf(properties_[static_cast<std::size_t>(index)]))
            : std::string{};
    finishEdit(true);
    if (!key.empty()) {
        setValue(key, text);
    }
}

void PropertyGrid::cancelEdit() {
    finishEdit(false);
}

void PropertyGrid::finishEdit(bool) {
    session_.reset();
    if (custom_editor_) {
        auto* old = std::exchange(custom_editor_, nullptr);
        editing_index_ = -1;
        old->hide();
        old->deleteLater();
        update();
        return;
    }
    if (editor_ == nullptr) {
        return;
    }
    editor_submitted_.disconnect();
    TextBox* editor = editor_;
    editor_ = nullptr;
    const int index = editing_index_;
    editing_index_ = -1;
    if (Widget* parent = editor->parent(); parent != nullptr) {
        editor->deleteLater();
    }
    if (index >= 0) {
        selected_ = index;
    }
    update();
}

void PropertyGrid::activate(int index) {
    if (index < 0 || index >= static_cast<int>(properties_.size())) {
        return;
    }
    PropertyEntry& item = properties_[static_cast<std::size_t>(index)];
    selected_ = index;
    if (item.read_only) {
        update();
        return;
    }
    if (editors_.contains(keyOf(item))) {
        beginEdit(index);
        return;
    }
    if (!item.choices.empty()) {
        const auto found = std::find(item.choices.begin(), item.choices.end(), item.value);
        const std::size_t next =
            found == item.choices.end() ? 0U : (static_cast<std::size_t>(std::distance(
                                                      item.choices.begin(), found)) + 1U) %
                                                         item.choices.size();
        setValue(keyOf(item), item.choices[next]);
        return;
    }
    if (isBoolean(item)) {
        setValue(keyOf(item), item.value == "true" ? "false" : "true");
        return;
    }
    beginEdit(index);
}

void PropertyGrid::paintEvent(PaintEvent& event) {
    Painter& painter = event.painter();
    const Rect area = rect();
    if (area.isEmpty()) {
        return;
    }
    const Theme& current = theme();
    painter.fillRect(area, current.palette.surface);
    painter.drawRect(area, current.palette.border, 1.0f);

    const std::vector<LayoutRow> rows = buildLayout(properties_);
    float y = area.y + kGridPadding;
    for (const LayoutRow& row : rows) {
        const float height = row.category ? kCategoryRowHeight : row_height_;
        if (y >= area.bottom()) {
            break;
        }
        const Rect row_rect{area.x, y, area.width, height};
        if (row.category) {
            painter.fillRect(row_rect, current.palette.surfaceAlt);
            painter.drawText(row_rect.deflated(Insets{0.0f, kGridPadding, 0.0f, kGridPadding}),
                             row.label, current.fonts.bodyStrong,
                             current.palette.textSecondary,
                             TextAlignment{TextHAlign::Left, TextVAlign::Middle}, false, true);
        } else {
            const PropertyEntry& item = properties_[static_cast<std::size_t>(row.item)];
            if (row.item == selected_) {
                painter.fillRect(row_rect, current.palette.selection);
            }
            const Rect label_rect{row_rect.x + kGridPadding, row_rect.y,
                                  row_rect.width * 0.46f, row_rect.height};
            const Rect value_rect{row_rect.x + row_rect.width * 0.48f, row_rect.y,
                                  row_rect.width * 0.52f - kGridPadding, row_rect.height};
            painter.drawText(label_rect, row.label, current.fonts.body,
                             item.read_only ? current.palette.textSecondary : current.palette.text,
                             TextAlignment{TextHAlign::Left, TextVAlign::Middle}, false, true);
            if ((!editor_ && !custom_editor_) || editing_index_ != row.item) {
                std::string value_text = displayValue(item);
                const auto error = validationError(keyOf(item));
                if (!error.empty()) value_text += "  (" + error + ")";
                if (!item.choices.empty()) {
                    value_text += "  \u25BE";
                }
                painter.drawText(value_rect, value_text, current.fonts.body,
                                 item.read_only ? current.palette.textSecondary
                                                : current.palette.text,
                                 TextAlignment{TextHAlign::Left, TextVAlign::Middle}, false, true);
            }
            painter.drawLine({row_rect.x + kGridPadding, row_rect.bottom() - 0.5f},
                             {row_rect.right() - kGridPadding, row_rect.bottom() - 0.5f},
                             current.palette.separator);
        }
        y += height;
    }
}

int PropertyGrid::rowAt(Point point) const {
    const std::vector<LayoutRow> rows = buildLayout(properties_);
    float y = kGridPadding;
    for (const LayoutRow& row : rows) {
        const float height = row.category ? kCategoryRowHeight : row_height_;
        if (point.y >= y && point.y < y + height) {
            return row.category ? -1 : row.item;
        }
        y += height;
    }
    return -1;
}

Rect PropertyGrid::rowRect(int item_index) const {
    const std::vector<LayoutRow> rows = buildLayout(properties_);
    const Rect area = rect();
    float y = area.y + kGridPadding;
    for (const LayoutRow& row : rows) {
        const float height = row.category ? kCategoryRowHeight : row_height_;
        if (row.item == item_index) {
            return {area.x, y, area.width, height};
        }
        y += height;
    }
    return {};
}

void PropertyGrid::mousePressEvent(MouseEvent& event) {
    if (event.button() != MouseButton::Left) {
        Widget::mousePressEvent(event);
        return;
    }
    setFocus();
    const int index = rowAt(event.position());
    if (index >= 0) {
        const std::string key(keyOf(properties_[static_cast<std::size_t>(index)]));
        setSelectedIndex(index);
        if (index < propertyCount() && selected_ == index) {
            const PropertyEntry& item = properties_[static_cast<std::size_t>(index)];
            if (keyOf(item) == key && (!item.choices.empty() || isBoolean(item))) {
                activate(index);
            }
        }
        event.accept();
        return;
    }
    Widget::mousePressEvent(event);
}

void PropertyGrid::mouseDoubleClickEvent(MouseEvent& event) {
    const int index = rowAt(event.position());
    if (index >= 0) {
        const std::string key(keyOf(properties_[static_cast<std::size_t>(index)]));
        setSelectedIndex(index);
        if (index < propertyCount() && selected_ == index &&
            keyOf(properties_[static_cast<std::size_t>(index)]) == key) {
            activate(index);
        }
        event.accept();
        return;
    }
    Widget::mouseDoubleClickEvent(event);
}

int PropertyGrid::nextSelected(int direction) const {
    if (properties_.empty()) {
        return -1;
    }
    const int current = selected_ < 0 ? 0 : selected_;
    return std::clamp(current + direction, 0, static_cast<int>(properties_.size()) - 1);
}

void PropertyGrid::keyPressEvent(KeyEvent& event) {
    if (event.key() == Key::Down) {
        setSelectedIndex(nextSelected(1));
        event.accept();
        return;
    }
    if (event.key() == Key::Up) {
        setSelectedIndex(nextSelected(-1));
        event.accept();
        return;
    }
    if (event.key() == Key::Home) {
        setSelectedIndex(0);
        event.accept();
        return;
    }
    if (event.key() == Key::End) {
        setSelectedIndex(static_cast<int>(properties_.size()) - 1);
        event.accept();
        return;
    }
    if (event.key() == Key::Enter || event.key() == Key::Space) {
        if (selected_ >= 0) {
            activate(selected_);
        }
        event.accept();
        return;
    }
    if (event.key() == Key::Escape) {
        cancelEdit();
        event.accept();
        return;
    }
    Widget::keyPressEvent(event);
}

Size PropertyGrid::sizeHint() const {
    const std::vector<LayoutRow> rows = buildLayout(properties_);
    float height = kGridPadding * 2.0f;
    for (const LayoutRow& row : rows) {
        height += row.category ? kCategoryRowHeight : row_height_;
    }
    return {320.0f, height};
}

}  // namespace aurora



