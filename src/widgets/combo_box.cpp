module aurora.ui;

import std;
import :control_style;

namespace aurora {

namespace {

constexpr float kHorizontalPadding = 10.0f;
constexpr float kChevronReserve = 26.0f;
constexpr float kPopupGap = 2.0f;
constexpr float kMaxPopupHeight = 320.0f;

class ChoiceSearch final : public TextBox {
public:
    ListBox* list = nullptr;
    void keyPressEvent(KeyEvent& event) override {
        if (event.key() == Key::Up || event.key() == Key::Down) {
            const int delta = event.key() == Key::Down ? 1 : -1;
            if (list->count()) list->setCurrentIndex(std::clamp(list->currentIndex()+delta, 0, list->count()-1));
            event.accept();
        } else TextBox::keyPressEvent(event);
    }
};

std::string foldChoice(std::string_view s) {
    std::string result(s);
    for (char& c : result) if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
    return result;
}
}  // namespace

void ComboBox::setSearchable(bool enabled) {
    if (searchable_ != enabled) requestClosePopup();
    searchable_ = enabled;
}

Status ComboBox::replaceChoices(std::vector<std::pair<std::string, std::string>> choices) {
    std::set<std::string> unique;
    std::vector<std::string> values, labels;
    for (auto& [id, label] : choices) {
        if (id.empty() || !unique.insert(id).second)
            return std::unexpected(Error::make(ErrorCode::InvalidArgument, "Empty or duplicate choice ID"));
        values.push_back(std::move(id));
        labels.push_back(std::move(label));
    }
    requestClosePopup();
    auto previous = currentValue();
    const auto index = current_index_;
    items_.swap(labels);
    values_.swap(values);
    current_index_ = indexOfValue(previous);
    update();
    if (index != current_index_ || previous != currentValue()) currentChanged.emit(current_index_);
    return {};
}

std::vector<int> ComboBox::matchingChoices(std::string_view query) const {
    const auto needle = foldChoice(query);
    std::vector<int> result;
    for (int i=0; i<count(); ++i)
        if (needle.empty() || foldChoice(items_[i]).contains(needle) || foldChoice(values_[i]).contains(needle))
            result.push_back(i);
    return result;
}

void ComboBox::filterPopup(std::string_view query) {
    if (!popup_list_) return;
    syncing_popup_ = true;
    popup_list_->clearItems();
    matches_ = matchingChoices(query);
    std::map<std::string, int> counts;
    if (searchable_) for (int i : matches_) ++counts[items_[i]];
    int selected = searchable_ && !matches_.empty() ? 0 : -1;
    for (int i : matches_) {
        if (i == current_index_) selected = popup_list_->count();
        const auto& label = items_[i];
        popup_list_->addItem(searchable_ && counts[label] > 1 ? label + "  [" + values_[i] + "]" : label);
    }
    popup_list_->setCurrentIndex(selected);
    syncing_popup_ = false;
}

ComboBox::ComboBox() : Widget("ComboBox") {
    setFocusPolicy(FocusPolicy::StrongFocus);
    setCursor(CursorShape::Arrow);
    popup_close_timer_.setSingleShot(true);
    close_timer_connection_ = popup_close_timer_.timeout.connect([this] { finishClosePopup(); });
}

ComboBox::~ComboBox() {
    owner_closed_connection_.disconnect();
    if (popup_ != nullptr) {
        popup_->hide();
        popup_.reset();
    }
}

int ComboBox::indexOfValue(std::string_view value) const noexcept {
    if (value.empty()) return -1;
    const auto found = std::ranges::find(values_, value);
    return found == values_.end() ? -1 : static_cast<int>(found - values_.begin());
}

std::string ComboBox::currentValue() const {
    return current_index_ < 0 ? std::string{} : values_[current_index_];
}

void ComboBox::addItem(std::string item) {
    addChoice(item, item);
}

void ComboBox::addChoice(std::string value, std::string item) {
    values_.push_back(std::move(value));
    items_.push_back(std::move(item));
    if (popup_list_ != nullptr) {
        requestClosePopup();
    }
    update();
}

void ComboBox::clearItems() {
    if (popup_ != nullptr) {
        requestClosePopup();
    }
    values_.clear();
    items_.clear();
    const bool had_selection = current_index_ != -1;
    current_index_ = -1;
    update();
    if (had_selection) {
        currentChanged.emit(current_index_);
    }
}

int ComboBox::count() const noexcept {
    return static_cast<int>(items_.size());
}

void ComboBox::setCurrentIndex(int index) {
    const int bounded = (index < 0 || index >= count()) ? -1 : index;
    if (bounded == current_index_) {
        update();
        return;
    }
    current_index_ = bounded;
    update();
    if (popup_list_ != nullptr && !closing_) {
        syncing_popup_ = true;
        auto it = std::ranges::find(matches_, current_index_);
        popup_list_->setCurrentIndex(it == matches_.end() ? -1 : static_cast<int>(it - matches_.begin()));
        syncing_popup_ = false;
    }
    currentChanged.emit(current_index_);
}

std::string ComboBox::currentText() const {
    if (current_index_ < 0 || current_index_ >= count()) {
        return {};
    }
    return items_[static_cast<std::size_t>(current_index_)];
}

std::string ComboBox::placeholder() const {
    return placeholder_;
}

void ComboBox::setPlaceholder(std::string placeholder) {
    placeholder_ = std::move(placeholder);
    update();
}

Size ComboBox::sizeHint() const {
    return {220.0f, std::max(1.0f, theme().metrics.controlHeight)};
}

void ComboBox::paintEvent(PaintEvent& event) {
    Painter& painter = event.painter();
    const Theme& current_theme = theme();
    const Rect area = rect();
    if (area.isEmpty()) {
        return;
    }

    const bool enabled = isEnabled();
    detail::ControlVisualState state;
    state.hovered = isHovered() && enabled;
    state.pressed = isPressed();
    state.focused = hasFocus();
    state.enabled = enabled;

    const StyleProperties style = resolvedStyle();
    const Color fill = detail::interactiveFill(current_theme.palette.surfaceAlt, current_theme, state);
    Color border = current_theme.palette.border;
    if (enabled) {
        if (popup_ != nullptr) {
            border = current_theme.palette.accent;
        } else if (state.hovered || state.focused) {
            border = current_theme.palette.borderStrong;
        }
    }
    detail::paintSurface(painter, area, style.radius.value_or(current_theme.metrics.controlRadius),
                         style.background.value_or(fill),
                         style.border.has_value() ? style.border : std::optional<Color>(border),
                         current_theme);

    const Rect text_area = area.deflated(
        Insets{kHorizontalPadding, 4.0f, kHorizontalPadding + kChevronReserve, 4.0f});
    if (text_area.width > 0.0f) {
        const std::string value = currentText();
        if (!value.empty()) {
            painter.drawText(text_area, value, style.font.value_or(font()),
                             style.text.value_or(enabled ? current_theme.palette.text
                                                         : current_theme.palette.textDisabled),
                             TextAlignment{}, false, true);
        } else if (!placeholder_.empty()) {
            painter.drawText(text_area, placeholder_, style.font.value_or(font()),
                             current_theme.palette.textDisabled, TextAlignment{}, false, true);
        }
    }

    const Point chevron_center{area.right() - 14.0f, area.center().y};
    detail::drawChevron(painter, chevron_center, 8.0f,
                        enabled ? current_theme.palette.textSecondary : current_theme.palette.textDisabled,
                        popup_ != nullptr);
}

void ComboBox::mousePressEvent(MouseEvent& event) {
    Widget::mousePressEvent(event);
    if (event.button() != MouseButton::Left) {
        return;
    }
    if (!isEnabled()) {
        return;
    }
    if (popup_ != nullptr || closing_) {
        requestClosePopup();
        event.accept();
        return;
    }
    setPressed(true);
    event.accept();
}

void ComboBox::mouseReleaseEvent(MouseEvent& event) {
    if (event.button() != MouseButton::Left) {
        return;
    }
    const bool activate = isPressed();
    setPressed(false);
    if (!activate || !isEnabled() || !rect().contains(event.position())) {
        return;
    }
    showPopup();
    event.accept();
}

void ComboBox::keyPressEvent(KeyEvent& event) {
    if (!isEnabled()) {
        return;
    }
    switch (event.key()) {
        case Key::F4:
        case Key::Space:
        case Key::Enter:
            requestClosePopup();
            if (popup_ == nullptr) {
                showPopup();
            }
            event.accept();
            break;
        case Key::Down:
            if (popup_ != nullptr) {
                requestClosePopup();
            } else {
                moveCurrent(1);
            }
            event.accept();
            break;
        case Key::Up:
            if (popup_ != nullptr) {
                requestClosePopup();
            } else {
                moveCurrent(-1);
            }
            event.accept();
            break;
        case Key::Home:
            if (!items_.empty()) {
                setCurrentIndex(0);
            }
            event.accept();
            break;
        case Key::End:
            if (!items_.empty()) {
                setCurrentIndex(count() - 1);
            }
            event.accept();
            break;
        case Key::Escape:
            if (popup_ != nullptr || closing_) {
                requestClosePopup();
                event.accept();
            }
            break;
        default:
            break;
    }
}

void ComboBox::openPopup() {
    showPopup();
}

void ComboBox::closePopup() {
    requestClosePopup();
}
void ComboBox::showPopup() {
    if (popup_ != nullptr || closing_ || !isEnabled()) {
        return;
    }
    if (items_.empty() || size().width <= 1.0f || window() == nullptr) {
        return;
    }

    const float row_height = std::max(1.0f, theme().metrics.listItemHeight);
    const float searchHeight = searchable_ ? 38.0f : 0.0f;
    const float popup_height = searchHeight +
        std::clamp(static_cast<float>(items_.size()) * row_height, row_height, kMaxPopupHeight);

    WindowOptions options;
    options.title = "Aurora ComboBox";
    options.size = {size().width, popup_height};
    options.minimumSize = {1.0f, 1.0f};
    options.resizable = false;
    options.centered = false;
    options.startMaximized = false;
    options.darkTitleBar = true;
    options.frame = WindowFrame::Borderless;
    options.topMost = true;
    options.toolWindow = true;

    auto popup = std::make_unique<Window>(options);
    auto list = std::make_unique<ListBox>();
    ListBox* list_ptr = list.get();
    ChoiceSearch* search = nullptr;
    auto panel = std::make_unique<Panel>();
    if (searchable_) {
        search = &panel->emplaceChild<ChoiceSearch>();
        search->list = list_ptr;
        search->setName("Search choices");
        search->setPlaceholder("Search name or ID");
        search->setGeometry({0,0,size().width,searchHeight});
        search->textChanged.connect([this, search] { filterPopup(search->text()); });
        search->submitted.connect([this] {
            if (popup_list_ && popup_list_->currentIndex() >= 0) commitFromPopup(popup_list_->currentIndex());
        });
        list_ptr->setGeometry({0,searchHeight,size().width,popup_height-searchHeight});
        panel->addChild(std::move(list));
        popup->setContent(std::move(panel));
    } else popup->setContent(std::move(list));
    popup->setSize({size().width, popup_height});
    popup_list_ = list_ptr;
    filterPopup({});
    if (Window* owner = window(); owner != nullptr) {
        const Point anchor = mapToWindow(Point{0.0f, size().height + kPopupGap});
        popup->setPosition(owner->contentToScreen(anchor));
    }

    popup_deactivated_connection_ = popup->deactivated.connect([this] { requestClosePopup(); });
    popup_key_connection_ = popup->keyPressed.connect([this](Key key, Modifier) {
        if (key == Key::Escape) {
            requestClosePopup();
        }
    });
    // Single-click selection commits and closes; keyboard Up/Down only moves
    // the popup's current row and must NOT close it (Enter emits itemActivated).
    popup_current_connection_ = list_ptr->itemClicked.connect([this](int index) {
        if (syncing_popup_) {
            return;
        }
        commitFromPopup(index);
    });
    popup_activated_connection_ = list_ptr->itemActivated.connect([this](int index) {
        if (syncing_popup_) {
            return;
        }
        commitFromPopup(index);
    });
    if (Window* owner = window(); owner != nullptr) {
        owner_closed_connection_ = ScopedConnection(owner->closed.connect([this] { requestClosePopup(); }));
    }

    popup_list_ = list_ptr;
    popup_ = std::move(popup);
    update();
    popup_->show();
    if (search) search->setFocus();
    else list_ptr->setFocus();
}

void ComboBox::requestClosePopup() {
    if (popup_ == nullptr) {
        closing_ = false;
        return;
    }
    if (closing_) {
        return;
    }
    closing_ = true;
    popup_list_ = nullptr;
    popup_->hide();
    // Deleting a Window from inside its own message handling is not safe, so
    // let the message loop deliver a timer tick first.
    popup_close_timer_.start(std::chrono::milliseconds(1));
    update();
}

void ComboBox::finishClosePopup() {
    owner_closed_connection_.disconnect();
    popup_.reset();
    popup_list_ = nullptr;
    closing_ = false;
    update();
}

void ComboBox::moveCurrent(int delta) {
    if (items_.empty()) {
        return;
    }
    int next = current_index_;
    if (next < 0) {
        next = delta > 0 ? 0 : count() - 1;
    } else {
        next = std::clamp(next + delta, 0, count() - 1);
    }
    setCurrentIndex(next);
}

void ComboBox::commitFromPopup(int index) {
    if (!popup_list_ || index < 0 || std::cmp_greater_equal(index, matches_.size())) return;
    index = matches_[index];
    if (index >= 0 && index < count() && index != current_index_) {
        current_index_ = index;
        update();
        // Close before emitting so a slot may safely destroy the ComboBox.
        requestClosePopup();
        currentChanged.emit(current_index_);
        return;
    }
    requestClosePopup();
}

AccessibleInfo ComboBox::accessibility() {
    AccessibleInfo info;
    info.role = AccessibleRole::ComboBox;
    info.text = [this] { return currentText(); };
    info.value_pattern = true;
    info.expanded = isPopupOpen();
    info.expand = [this](bool expand) {
        if (expand) openPopup();
        else closePopup();
    };
    return info;
}

}  // namespace aurora
