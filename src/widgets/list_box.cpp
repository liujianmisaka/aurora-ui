module aurora.ui;

import std;

namespace aurora {

namespace {

constexpr float kRowHorizontalPadding = 10.0f;
constexpr float kRowRightPadding = 6.0f;
constexpr float kScrollbarInset = 2.0f;
constexpr float kMinimumThumbLength = 24.0f;

}  // namespace

ListBox::ListBox() : Widget("ListBox") {
    currentChanged.connect([this](int index) { currentIndexChanged.emit(index); });
    setFocusPolicy(FocusPolicy::StrongFocus);
    setCursor(CursorShape::Arrow);
}

ListBox::~ListBox() = default;

int ListBox::indexOfValue(std::string_view value) const noexcept {
    if (value.empty()) return -1;
    const auto found = std::ranges::find(values_, value);
    return found == values_.end() ? -1 : static_cast<int>(found - values_.begin());
}

std::string ListBox::currentValue() const {
    return current_index_ < 0 ? std::string{} : values_[current_index_];
}

void ListBox::addItem(std::string item) {
    addChoice(item, item);
}

void ListBox::addChoice(std::string value, std::string item) {
    values_.push_back(std::move(value));
    items_.push_back(std::move(item));
    invalidateLayout();
    update();
}

void ListBox::insertItem(int index, std::string item) {
    const int bounded = std::clamp(index, 0, static_cast<int>(items_.size()));
    values_.insert(values_.begin() + bounded, item);
    items_.insert(items_.begin() + bounded, std::move(item));
    const bool moved = current_index_ >= bounded;
    if (moved) ++current_index_;
    invalidateLayout();
    update();
    if (moved) currentIndexChanged.emit(current_index_);
}

bool ListBox::removeItem(int index) {
    if (index < 0 || index >= static_cast<int>(items_.size())) {
        return false;
    }
    values_.erase(values_.begin() + index);
    items_.erase(items_.begin() + index);
    if (current_index_ == index) {
        current_index_ = -1;
        clampScrollOffset();
        invalidateLayout();
        update();
        currentChanged.emit(current_index_);
        return true;
    }
    const bool moved = current_index_ > index;
    if (moved) --current_index_;
    clampScrollOffset();
    invalidateLayout();
    update();
    if (moved) currentIndexChanged.emit(current_index_);
    return true;
}

void ListBox::clearItems() {
    values_.clear();
    items_.clear();
    scroll_offset_ = 0.0f;
    hover_index_ = -1;
    const bool had_selection = current_index_ != -1;
    current_index_ = -1;
    invalidateLayout();
    update();
    if (had_selection) {
        currentChanged.emit(current_index_);
    }
}

std::span<const std::string> ListBox::items() const noexcept {
    return std::span<const std::string>(items_);
}

int ListBox::count() const noexcept {
    return static_cast<int>(items_.size());
}

void ListBox::setCurrentIndex(int index) {
    setCurrentIndexInternal(index, true);
}

std::string ListBox::currentText() const {
    if (current_index_ < 0 || current_index_ >= static_cast<int>(items_.size())) {
        return {};
    }
    return items_[static_cast<std::size_t>(current_index_)];
}

Size ListBox::sizeHint() const {
    const int visible_rows = std::clamp(count(), 3, 8);
    return {240.0f, rowHeight() * static_cast<float>(visible_rows)};
}

float ListBox::rowHeight() const {
    return std::max(1.0f, theme().metrics.listItemHeight);
}

Rect ListBox::itemRect(int index) const {
    if (index < 0 || index >= count()) {
        return {};
    }
    const float height = rowHeight();
    return {0.0f, static_cast<float>(index) * height - scroll_offset_, size().width, height};
}

float ListBox::viewportHeight() const {
    return size().height;
}

float ListBox::contentHeight() const {
    return rowHeight() * static_cast<float>(items_.size());
}

float ListBox::maximumScroll() const {
    return std::max(0.0f, contentHeight() - viewportHeight());
}

bool ListBox::scrollbarVisible() const {
    return maximumScroll() > 0.0f && size().width > scrollbarWidth() && size().height > 0.0f;
}

float ListBox::scrollbarWidth() const {
    return std::min(std::max(1.0f, theme().metrics.scrollbarWidth), std::max(1.0f, size().width));
}

Rect ListBox::scrollbarThumbRect() const {
    const float bar = scrollbarWidth();
    const float track_length = std::max(0.0f, size().height - 2.0f * kScrollbarInset);
    const float total = contentHeight();
    float ratio = 1.0f;
    if (total > kEpsilon) {
        ratio = clampf(viewportHeight() / total, 0.0f, 1.0f);
    }
    const float thumb_length =
        clampf(ratio * track_length, std::min(kMinimumThumbLength, track_length), track_length);
    const float travel = track_length - thumb_length;
    float top = kScrollbarInset;
    const float maximum = maximumScroll();
    if (maximum > kEpsilon && travel > 0.0f) {
        top += (scroll_offset_ / maximum) * travel;
    }
    return {size().width - bar + kScrollbarInset, top, std::max(1.0f, bar - 2.0f * kScrollbarInset), thumb_length};
}

int ListBox::rowAt(float y) const {
    const float scrolled = y + scroll_offset_;
    if (scrolled < 0.0f || scrolled >= contentHeight()) {
        return -1;
    }
    const int index = static_cast<int>(std::floor(scrolled / rowHeight()));
    if (index < 0 || index >= static_cast<int>(items_.size())) {
        return -1;
    }
    return index;
}

int ListBox::pageStep() const {
    const int rows = static_cast<int>(viewportHeight() / rowHeight()) - 1;
    return std::max(1, rows);
}

void ListBox::setCurrentIndexInternal(int index, bool emit_signal) {
    const int count_value = static_cast<int>(items_.size());
    const int bounded = (index < 0 || index >= count_value) ? -1 : index;
    if (bounded >= 0) {
        ensureVisible(bounded);
    }
    if (bounded == current_index_) {
        update();
        return;
    }
    current_index_ = bounded;
    update();
    if (emit_signal) {
        currentChanged.emit(current_index_);
    }
}

void ListBox::setScrollOffset(float offset) {
    const float clamped = clampf(offset, 0.0f, maximumScroll());
    if (nearlyEqual(clamped, scroll_offset_)) {
        return;
    }
    scroll_offset_ = clamped;
    update();
}

void ListBox::ensureVisible(int index) {
    if (index < 0 || index >= static_cast<int>(items_.size())) {
        return;
    }
    if (viewportHeight() <= 0.0f) {
        return;
    }
    const float row_top = static_cast<float>(index) * rowHeight();
    const float row_bottom = row_top + rowHeight();
    if (row_top < scroll_offset_) {
        setScrollOffset(row_top);
    } else if (row_bottom > scroll_offset_ + viewportHeight()) {
        setScrollOffset(row_bottom - viewportHeight());
    }
}

void ListBox::clampScrollOffset() {
    const float clamped = clampf(scroll_offset_, 0.0f, maximumScroll());
    if (!nearlyEqual(clamped, scroll_offset_)) {
        scroll_offset_ = clamped;
        update();
    }
    if (hover_index_ >= static_cast<int>(items_.size())) {
        hover_index_ = -1;
    }
}

void ListBox::paintEvent(PaintEvent& event) {
    Painter& painter = event.painter();
    const Theme& current_theme = theme();
    const Rect area = rect();
    if (area.isEmpty()) {
        return;
    }
    const StyleProperties style = resolvedStyle();
    painter.fillRect(area, style.background.value_or(isEnabled() ? current_theme.palette.surface
                                                               : current_theme.palette.surfaceAlt));
    if (style.border) {
        painter.drawRect(area.deflated(Insets::all(0.5f)), *style.border);
    }

    const float row_h = rowHeight();
    const bool bar_visible = scrollbarVisible();
    const float bar = bar_visible ? scrollbarWidth() : 0.0f;
    const Rect list_area{0.0f, 0.0f, std::max(0.0f, area.width - bar), area.height};
    const Color text_color = style.text.value_or(isEnabled() ? current_theme.palette.text
                                                             : current_theme.palette.textDisabled);

    if (!items_.empty() && list_area.width > 0.0f && list_area.height > 0.0f) {
        painter.save();
        painter.clipRect(list_area);
        const int first = std::max(0, static_cast<int>(std::floor(scroll_offset_ / row_h)));
        const int last = std::min(static_cast<int>(items_.size()) - 1,
                                  static_cast<int>(std::floor((scroll_offset_ + list_area.height) / row_h)));
        for (int index = first; index <= last; ++index) {
            const Rect row_rect{0.0f, static_cast<float>(index) * row_h - scroll_offset_, list_area.width, row_h};
            if (index == current_index_) {
                painter.fillRect(row_rect, current_theme.palette.selection);
            } else if (isEnabled() && isHovered() && index == hover_index_) {
                painter.fillRect(row_rect, current_theme.palette.surfaceHover);
            }
            const Rect text_rect =
                row_rect.deflated(Insets{kRowHorizontalPadding, 0.0f, kRowRightPadding, 0.0f});
            painter.drawText(text_rect, items_[static_cast<std::size_t>(index)], font(), text_color,
                             TextAlignment{}, false, true);
        }
        painter.restore();
    }

    if (bar_visible) {
        const Rect track{area.width - bar, 0.0f, bar, area.height};
        if (isHovered() || dragging_scrollbar_) {
            painter.fillRect(track, current_theme.palette.surfaceHover.withAlphaF(0.5f));
        }
        const Rect thumb = scrollbarThumbRect();
        if (!thumb.isEmpty()) {
            const Color thumb_color = (isHovered() || dragging_scrollbar_)
                                          ? current_theme.palette.scrollbarThumbHover
                                          : current_theme.palette.scrollbarThumb;
            painter.fillRoundedRect(thumb, std::min(thumb.width, thumb.height) * 0.5f, thumb_color);
        }
    }
    if (hasFocus()) {
        painter.drawRoundedRect(area.deflated(Insets::all(1.0f)), current_theme.metrics.cornerRadius,
                                current_theme.palette.focusRing, current_theme.metrics.focusRingWidth);
    }
}

void ListBox::mousePressEvent(MouseEvent& event) {
    Widget::mousePressEvent(event);
    if (!isEnabled() || event.button() != MouseButton::Left) {
        return;
    }
    const Point position = event.position();
    if (scrollbarVisible() && position.x >= size().width - scrollbarWidth()) {
        const Rect thumb = scrollbarThumbRect();
        if (thumb.contains(position)) {
            dragging_scrollbar_ = true;
            scrollbar_drag_offset_ = position.y - thumb.y;
        } else {
            const float page = std::max(rowHeight(), viewportHeight() - rowHeight());
            setScrollOffset(scroll_offset_ + (position.y < thumb.y ? -page : page));
        }
        setPressed(true);
        event.accept();
        return;
    }
    const int row = rowAt(position.y);
    if (row >= 0) {
        setCurrentIndexInternal(row, true);
        setPressed(true);
        pressed_row_ = row;
    }
    event.accept();
}

void ListBox::mouseReleaseEvent(MouseEvent& event) {
    if (event.button() != MouseButton::Left) {
        return;
    }
    const bool was_active = dragging_scrollbar_ || isPressed();
    dragging_scrollbar_ = false;
    setPressed(false);
    const int released_row = rect().contains(event.position()) ? rowAt(event.position().y) : -1;
    const bool clicked = pressed_row_ >= 0 && released_row == pressed_row_;
    pressed_row_ = -1;
    if (was_active) {
        update();
    }
    event.accept();
    if (clicked) {
        itemClicked.emit(released_row);
    }
}

void ListBox::mouseMoveEvent(MouseEvent& event) {
    if (dragging_scrollbar_ && isEnabled()) {
        const float track_length = std::max(0.0f, size().height - 2.0f * kScrollbarInset);
        const float maximum = maximumScroll();
        const float total = contentHeight();
        float ratio = 1.0f;
        if (total > kEpsilon) {
            ratio = clampf(viewportHeight() / total, 0.0f, 1.0f);
        }
        const float thumb_length =
            clampf(ratio * track_length, std::min(kMinimumThumbLength, track_length), track_length);
        const float travel = track_length - thumb_length;
        if (travel > 0.0f && maximum > 0.0f) {
            const float pointer = event.position().y - scrollbar_drag_offset_ - kScrollbarInset;
            setScrollOffset(clampf(pointer / travel, 0.0f, 1.0f) * maximum);
        }
        event.accept();
        return;
    }
    const int row = rect().contains(event.position()) ? rowAt(event.position().y) : -1;
    if (row != hover_index_) {
        hover_index_ = row;
        update();
    }
}

void ListBox::mouseDoubleClickEvent(MouseEvent& event) {
    Widget::mouseDoubleClickEvent(event);
    if (!isEnabled() || event.button() != MouseButton::Left) {
        return;
    }
    if (scrollbarVisible() && event.position().x >= size().width - scrollbarWidth()) {
        return;
    }
    const int row = rowAt(event.position().y);
    if (row >= 0) {
        setCurrentIndexInternal(row, true);
        itemActivated.emit(row);
        event.accept();
    }
}

void ListBox::mouseLeaveEvent(MouseEvent& event) {
    Widget::mouseLeaveEvent(event);
    if (hover_index_ != -1) {
        hover_index_ = -1;
        update();
    }
}

void ListBox::wheelEvent(WheelEvent& event) {
    if (!isEnabled() || maximumScroll() <= 0.0f) {
        return;
    }
    const float delta = event.deltaY();
    if (nearlyEqual(delta, 0.0f)) {
        return;
    }
    const float previous = scroll_offset_;
    setScrollOffset(scroll_offset_ - delta * rowHeight() * 3.0f);
    if (!nearlyEqual(previous, scroll_offset_)) {
        event.accept();
    }
}

void ListBox::keyPressEvent(KeyEvent& event) {
    if (!isEnabled()) {
        return;
    }
    const int item_count = count();
    switch (event.key()) {
        case Key::Up:
            if (item_count > 0) {
                const int next = current_index_ < 0 ? 0 : std::max(0, current_index_ - 1);
                setCurrentIndexInternal(next, true);
            }
            event.accept();
            break;
        case Key::Down:
            if (item_count > 0) {
                const int next = current_index_ < 0 ? 0 : std::min(item_count - 1, current_index_ + 1);
                setCurrentIndexInternal(next, true);
            }
            event.accept();
            break;
        case Key::Home:
            if (item_count > 0) {
                setCurrentIndexInternal(0, true);
            }
            event.accept();
            break;
        case Key::End:
            if (item_count > 0) {
                setCurrentIndexInternal(item_count - 1, true);
            }
            event.accept();
            break;
        case Key::PageUp:
            if (item_count > 0) {
                const int origin = current_index_ < 0 ? 0 : current_index_;
                setCurrentIndexInternal(std::max(0, origin - pageStep()), true);
            }
            event.accept();
            break;
        case Key::PageDown:
            if (item_count > 0) {
                const int origin = current_index_ < 0 ? 0 : current_index_;
                setCurrentIndexInternal(std::min(item_count - 1, origin + pageStep()), true);
            }
            event.accept();
            break;
        case Key::Enter:
            if (current_index_ >= 0 && current_index_ < item_count) {
                itemActivated.emit(current_index_);
            }
            event.accept();
            break;
        default:
            break;
    }
}

void ListBox::focusInEvent(FocusEvent& event) {
    Widget::focusInEvent(event);
    update();
}

void ListBox::focusOutEvent(FocusEvent& event) {
    Widget::focusOutEvent(event);
    update();
}

void ListBox::layoutEvent() {
    clampScrollOffset();
}

void ListBox::cancelInteraction() {
    dragging_scrollbar_ = false;
    pressed_row_ = -1;
    setPressed(false);
    update();
}

}  // namespace aurora
