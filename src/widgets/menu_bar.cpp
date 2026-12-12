module aurora.ui;

import std;
import :control_style;

namespace aurora {

namespace {

constexpr float kTitlePaddingHorizontal = 14.0f;
constexpr float kMinTitleWidth = 56.0f;
constexpr float kMinBarWidth = 48.0f;

constexpr float kItemPaddingHorizontal = 12.0f;
constexpr float kShortcutGap = 28.0f;
constexpr float kPopupPaddingVertical = 6.0f;
constexpr float kMinPopupWidth = 160.0f;
constexpr float kSeparatorHeight = 9.0f;
constexpr float kSuppressedOpenWindowMs = 400.0f;

}  // namespace

// ---------------------------------------------------------------------------
// Menu
// ---------------------------------------------------------------------------

Menu::Menu(MenuBar* owner, std::string title) : owner_(owner), title_(std::move(title)) {}

void Menu::setTitle(std::string title) {
    if (title_ == title) {
        return;
    }
    title_ = std::move(title);
    if (owner_ != nullptr) {
        owner_->markTitleRectsDirty();
        owner_->invalidateLayout();
        owner_->update();
    }
}

Menu& Menu::addItem(std::string label, std::function<void()> action, std::string shortcut) {
    Item item;
    item.label = std::move(label);
    item.shortcut = std::move(shortcut);
    item.action = std::move(action);
    items_.push_back(std::move(item));
    return *this;
}

Menu& Menu::addCommand(std::string label, std::shared_ptr<CommandRouter> router,
                       std::string id, std::string shortcut) {
    addItem(std::move(label), [router, id] {
        if (router) router->execute(id);
    }, std::move(shortcut));
    items_.back().enabled = [router, id] { return router && router->canExecute(id); };
    return *this;
}

bool Menu::isItemEnabled(std::size_t index) const {
    if (index >= items_.size() || items_[index].separator) return false;
    auto enabled = items_[index].enabled;
    return !enabled || enabled();
}

bool Menu::trigger(std::size_t index) {
    if (!isItemEnabled(index)) return false;
    auto action = items_[index].action;
    if (!action) return false;
    action();
    return true;
}

Menu& Menu::addSeparator() {
    Item item;
    item.separator = true;
    items_.push_back(std::move(item));
    return *this;
}

void Menu::clear() {
    items_.clear();
}

}  // namespace aurora

namespace aurora::detail {

namespace {

struct MenuRow {
    bool separator = false;
    std::string label;
    std::string shortcut;
    std::function<void()> action;
    std::function<bool()> enabled;
};

}  // namespace

// Self-painted content of a menu popup window. The rows are a snapshot of the
// menu taken when it opens; activating a row hands the action to the MenuBar,
// which closes the popup before running it.
class MenuPanel final : public Widget {
public:
    MenuPanel(std::vector<MenuRow> rows, std::function<void(std::function<void()>)> activate)
        : Widget("MenuPanel"), rows_(std::move(rows)), activate_(std::move(activate)) {
        setCursor(CursorShape::Hand);
    }

    ~MenuPanel() override = default;

    [[nodiscard]] Size sizeHint() const override {
        ensureMetrics();
        return {preferred_width_, preferred_height_};
    }

    // Replaces the displayed rows in place; used when switching menus while the
    // popup window is already open (the popup content widget stays alive so no
    // window hover/capture state can point at a destroyed widget).
    void setRows(std::vector<MenuRow> rows) {
        rows_ = std::move(rows);
        metrics_dirty_ = true;
        hover_index_ = -1;
        pressed_index_ = -1;
        update();
    }

    void paintEvent(PaintEvent& event) override {
        Painter& painter = event.painter();
        const Theme& current_theme = theme();
        const Rect area = rect();
        painter.fillRect(area, current_theme.palette.surface);
        painter.drawRect(area.deflated(Insets::all(0.5f)), current_theme.palette.border,
                         current_theme.metrics.borderWidth);
        ensureMetrics();
        const Font& body_font = current_theme.fonts.body;
        const Font& small_font = current_theme.fonts.smallText;
        const TextAlignment left_alignment{TextHAlign::Left, TextVAlign::Middle};
        const TextAlignment right_alignment{TextHAlign::Right, TextVAlign::Middle};
        for (std::size_t index = 0; index < rows_.size() && index < row_tops_.size(); ++index) {
            const Rect row = rowRect(static_cast<int>(index));
            if (rows_[index].separator) {
                const float center_y = row.y + row.height * 0.5f;
                painter.drawLine({row.x + 10.0f, center_y}, {row.right() - 10.0f, center_y},
                                 current_theme.palette.separator, current_theme.metrics.borderWidth);
                continue;
            }
            const bool enabled = !rows_[index].enabled || rows_[index].enabled();
            const bool hovered = static_cast<int>(index) == hover_index_;
            const bool pressed = static_cast<int>(index) == pressed_index_;
            if (hovered || pressed) {
                const Rect pill = row.deflated(Insets{4.0f, 1.0f, 4.0f, 1.0f});
                painter.fillRoundedRect(pill, 4.0f,
                                        pressed ? current_theme.palette.surfaceAlt
                                                : current_theme.palette.surfaceHover);
            }
            const float text_width = std::max(0.0f, row.width - 2.0f * kItemPaddingHorizontal);
            painter.drawText({row.x + kItemPaddingHorizontal, row.y, text_width, row.height}, rows_[index].label,
                             body_font, enabled ? current_theme.palette.text : current_theme.palette.textDisabled,
                             left_alignment);
            if (!rows_[index].shortcut.empty()) {
                const Rect shortcut_rect{row.x, row.y, std::max(0.0f, row.width - kItemPaddingHorizontal), row.height};
                painter.drawText(shortcut_rect, rows_[index].shortcut, small_font,
                                 enabled ? current_theme.palette.textSecondary : current_theme.palette.textDisabled,
                                 right_alignment);
            }
        }
    }

protected:
    void mousePressEvent(MouseEvent& event) override {
        Widget::mousePressEvent(event);
        if (event.button() != MouseButton::Left) {
            return;
        }
        pressed_index_ = itemAt(event.position());
        hover_index_ = pressed_index_;
        update();
        event.accept();
    }

    void mouseReleaseEvent(MouseEvent& event) override {
        if (event.button() != MouseButton::Left) {
            return;
        }
        const int index = itemAt(event.position());
        const int pressed = pressed_index_;
        pressed_index_ = -1;
        if (index >= 0 && index == pressed) {
            hover_index_ = index;
            update();
            event.accept();
            activateItem(index);
            return;
        }
        update();
    }

    void mouseMoveEvent(MouseEvent& event) override {
        const int index = itemAt(event.position());
        if (index != hover_index_) {
            hover_index_ = index;
            update();
        }
        setCursor(index >= 0 ? CursorShape::Hand : CursorShape::Arrow);
    }

    void mouseLeaveEvent(MouseEvent& event) override {
        (void)event;
        if (hover_index_ != -1) {
            hover_index_ = -1;
            update();
        }
    }

private:
    void ensureMetrics() const {
        if (!metrics_dirty_) {
            return;
        }
        metrics_dirty_ = false;
        const Theme& current_theme = theme();
        const Font& body_font = current_theme.fonts.body;
        const Font& small_font = current_theme.fonts.smallText;
        row_tops_.assign(rows_.size(), 0.0f);
        row_heights_.assign(rows_.size(), 0.0f);
        float widest = 0.0f;
        float y = kPopupPaddingVertical;
        for (std::size_t index = 0; index < rows_.size(); ++index) {
            const MenuRow& row = rows_[index];
            const float row_height =
                row.separator ? kSeparatorHeight : std::max(current_theme.metrics.listItemHeight, 20.0f);
            row_tops_[index] = y;
            row_heights_[index] = row_height;
            y += row_height;
            if (row.separator) {
                continue;
            }
            float width = measureText(row.label, body_font).width;
            if (!row.shortcut.empty()) {
                width += kShortcutGap + measureText(row.shortcut, small_font).width;
            }
            widest = std::max(widest, width);
        }
        preferred_width_ = std::max(kMinPopupWidth, widest + 2.0f * kItemPaddingHorizontal);
        preferred_height_ = y + kPopupPaddingVertical;
    }

    [[nodiscard]] Rect rowRect(int index) const {
        const Rect area = rect();
        return {0.0f, row_tops_[static_cast<std::size_t>(index)], area.width,
                row_heights_[static_cast<std::size_t>(index)]};
    }

    [[nodiscard]] int itemAt(Point point) const {
        ensureMetrics();
        for (std::size_t index = 0; index < rows_.size(); ++index) {
            if (rows_[index].separator) {
                continue;
            }
            if (rows_[index].enabled && !rows_[index].enabled()) continue;
            if (rowRect(static_cast<int>(index)).contains(point)) {
                return static_cast<int>(index);
            }
        }
        return -1;
    }

    void activateItem(int index) {
        std::function<void()> action = rows_[static_cast<std::size_t>(index)].action;
        hover_index_ = -1;
        pressed_index_ = -1;
        update();
        if (activate_) {
            activate_(std::move(action));
        }
    }

    std::vector<MenuRow> rows_;
    std::function<void(std::function<void()>)> activate_;

    mutable bool metrics_dirty_ = true;
    mutable float preferred_width_ = kMinPopupWidth;
    mutable float preferred_height_ = 2.0f * kPopupPaddingVertical;
    mutable std::vector<float> row_tops_;
    mutable std::vector<float> row_heights_;

    int hover_index_ = -1;
    int pressed_index_ = -1;
};

}  // namespace aurora::detail

namespace aurora {

// ---------------------------------------------------------------------------
// MenuBar
// ---------------------------------------------------------------------------

MenuBar::MenuBar() : Widget("MenuBar") {
    setFocusPolicy(FocusPolicy::StrongFocus);
    setCursor(CursorShape::Arrow);
}

MenuBar::~MenuBar() = default;

Menu& MenuBar::addMenu(std::string title) {
    auto owned = std::unique_ptr<Menu>(new Menu(this, std::move(title)));
    Menu& reference = *owned;
    menus_.push_back(std::move(owned));
    markTitleRectsDirty();
    invalidateLayout();
    update();
    return reference;
}

void MenuBar::clearMenus() {
    closePopup();
    if (menus_.empty()) {
        return;
    }
    menus_.clear();
    hover_index_ = -1;
    markTitleRectsDirty();
    invalidateLayout();
    update();
}

int MenuBar::menuCount() const noexcept {
    return static_cast<int>(menus_.size());
}

Menu* MenuBar::menuAt(int index) noexcept {
    if (index < 0 || index >= menuCount()) {
        return nullptr;
    }
    return menus_[static_cast<std::size_t>(index)].get();
}

const Menu* MenuBar::menuAt(int index) const noexcept {
    if (index < 0 || index >= menuCount()) {
        return nullptr;
    }
    return menus_[static_cast<std::size_t>(index)].get();
}

Size MenuBar::sizeHint() const {
    const Font& text_font = theme().fonts.body;
    float width = 0.0f;
    for (const auto& menu : menus_) {
        const float text_width = measureText(menu->title_, text_font).width;
        width += std::max(kMinTitleWidth, text_width + 2.0f * kTitlePaddingHorizontal);
    }
    return {std::max(width, kMinBarWidth), theme().metrics.menuBarHeight};
}

void MenuBar::paintEvent(PaintEvent& event) {
    Painter& painter = event.painter();
    const Theme& current_theme = theme();
    const Rect area = rect();
    const bool widget_enabled = isEnabled();
    painter.fillRect(area, current_theme.palette.surfaceAlt);
    ensureTitleRects();
    const Font& text_font = current_theme.fonts.body;
    const TextAlignment centered{TextHAlign::Center, TextVAlign::Middle};
    for (std::size_t index = 0; index < menus_.size() && index < title_rects_.size(); ++index) {
        const Rect title = title_rects_[index];
        if (title.width <= 0.0f || title.height <= 0.0f) {
            continue;
        }
        const int menu_index = static_cast<int>(index);
        const bool open = menu_index == open_index_;
        const bool hovered = menu_index == hover_index_;
        const Rect pill{title.x + 2.0f, title.y + 5.0f, std::max(0.0f, title.width - 4.0f),
                        std::max(0.0f, title.height - 10.0f)};
        if (widget_enabled && (open || hovered)) {
            painter.fillRoundedRect(pill, current_theme.metrics.controlRadius, current_theme.palette.surfaceHover);
        }
        const Color text_color = widget_enabled ? current_theme.palette.text : current_theme.palette.textDisabled;
        painter.drawText(title, menus_[index]->title_, text_font, text_color, centered);
        if (open && widget_enabled) {
            const float indicator_width = std::max(0.0f, title.width - 16.0f);
            if (indicator_width > 0.0f) {
                const Rect indicator{title.x + 8.0f, title.y + title.height - 3.0f, indicator_width, 3.0f};
                painter.fillRoundedRect(indicator, 1.5f, current_theme.palette.accent);
            }
        }
        if (hovered && hasFocus() && widget_enabled && !open) {
            detail::paintFocusRing(painter, pill, current_theme.metrics.controlRadius, current_theme);
        }
    }
    if (area.height > 0.0f) {
        painter.drawLine({0.0f, area.height - 0.5f}, {area.width, area.height - 0.5f},
                         current_theme.palette.border, current_theme.metrics.borderWidth);
    }
}

void MenuBar::mousePressEvent(MouseEvent& event) {
    Widget::mousePressEvent(event);
    if (event.button() != MouseButton::Left || !isEnabled()) {
        return;
    }
    const int index = menuIndexAt(event.position());
    if (index < 0) {
        if (open_index_ >= 0) {
            closePopup();
        }
        event.accept();
        return;
    }
    if (consumeSuppressedOpen(index)) {
        event.accept();
        return;
    }
    if (open_index_ == index) {
        closePopup();
        event.accept();
        return;
    }
    openMenu(index);
    event.accept();
}

void MenuBar::mouseMoveEvent(MouseEvent& event) {
    if (!isEnabled()) {
        return;
    }
    const int index = menuIndexAt(event.position());
    if (index != hover_index_) {
        hover_index_ = index;
        update();
    }
    if (open_index_ >= 0 && index >= 0 && index != open_index_) {
        openMenu(index);
    }
}

void MenuBar::mouseLeaveEvent(MouseEvent& event) {
    (void)event;
    if (hover_index_ != -1) {
        hover_index_ = -1;
        update();
    }
}

void MenuBar::keyPressEvent(KeyEvent& event) {
    if (!isEnabled() || menus_.empty()) {
        return;
    }
    const int count = menuCount();
    if (hover_index_ < 0) {
        hover_index_ = open_index_ >= 0 ? open_index_ : 0;
    }
    bool handled = true;
    switch (event.key()) {
        case Key::Left:
            hover_index_ = (hover_index_ + count - 1) % count;
            update();
            if (open_index_ >= 0) {
                openMenu(hover_index_);
            }
            break;
        case Key::Right:
            hover_index_ = (hover_index_ + 1) % count;
            update();
            if (open_index_ >= 0) {
                openMenu(hover_index_);
            }
            break;
        case Key::Down:
        case Key::Enter:
        case Key::Space:
            openMenu(hover_index_);
            break;
        case Key::Escape:
            closePopup();
            break;
        default:
            handled = false;
            break;
    }
    if (handled) {
        event.accept();
    }
}

void MenuBar::layoutEvent() {
    markTitleRectsDirty();
}

void MenuBar::ensurePopup() {
    if (popup_) {
        return;
    }
    WindowOptions options;
    options.title = "Aurora Menu";
    options.size = {kMinPopupWidth, 24.0f};
    options.minimumSize = {1.0f, 1.0f};
    options.resizable = false;
    options.centered = false;
    options.darkTitleBar = false;
    options.frame = WindowFrame::Borderless;
    options.topMost = true;
    options.toolWindow = true;
    popup_ = std::make_unique<Window>(options);
    popup_deactivated_ = popup_->deactivated.connect([this] { handlePopupDeactivated(); });
    popup_key_pressed_ = popup_->keyPressed.connect([this](Key key, Modifier) { handlePopupKey(key); });
    if (!window_closed_.connected() && window() != nullptr) {
        window_closed_ = window()->closed.connect([this] {
            // The owner window is going away: drop the popup so it cannot keep
            // Application::windows() non-empty (and the app running).
            closePopup();
            panel_ = nullptr;
            popup_.reset();
        });
    }
}

void MenuBar::openMenu(int index) {
    if (!isEnabled() || window() == nullptr || index < 0 || index >= menuCount()) {
        return;
    }
    const Menu& menu = *menus_[static_cast<std::size_t>(index)];
    std::vector<detail::MenuRow> rows;
    rows.reserve(menu.items_.size());
    for (const Menu::Item& item : menu.items_) {
        detail::MenuRow row;
        row.separator = item.separator;
        row.label = item.label;
        row.shortcut = item.shortcut;
        row.action = item.action;
        row.enabled = item.enabled;
        rows.push_back(std::move(row));
    }
    ensurePopup();
    if (panel_ == nullptr) {
        auto panel = std::make_unique<detail::MenuPanel>(
            std::move(rows), [this](std::function<void()> action) { handleItemActivated(std::move(action)); });
        panel_ = panel.get();
        popup_->setContent(std::move(panel));
    } else {
        panel_->setRows(std::move(rows));
    }
    const Size panel_size = panel_->sizeHint();
    popup_->setSize({std::max(panel_size.width, 1.0f), std::max(panel_size.height, 1.0f)});
    const Rect title = titleRect(index);
    const Point anchor = window()->contentToScreen(mapToWindow(Point{title.x + 2.0f, size().height}));
    popup_->setPosition(anchor);
    open_index_ = index;
    hover_index_ = index;
    suppressed_index_ = -1;
    if (!popup_->isVisible()) {
        popup_->show();
    }
    update();
}

void MenuBar::closePopup() {
    if (closing_) {
        return;
    }
    if (!popup_) {
        open_index_ = -1;
        return;
    }
    closing_ = true;
    if (popup_->isVisible()) {
        popup_->hide();
    }
    open_index_ = -1;
    closing_ = false;
    update();
}

void MenuBar::handlePopupDeactivated() {
    if (closing_ || open_index_ < 0) {
        return;
    }
    suppressNextOpen(open_index_);
    closePopup();
}

void MenuBar::handlePopupKey(Key key) {
    if (key == Key::Escape) {
        closePopup();
        return;
    }
    if (menus_.empty() || open_index_ < 0) {
        return;
    }
    const int count = menuCount();
    if (key == Key::Left) {
        openMenu((open_index_ + count - 1) % count);
    } else if (key == Key::Right) {
        openMenu((open_index_ + 1) % count);
    }
}

void MenuBar::handleItemActivated(std::function<void()> action) {
    closePopup();
    suppressed_index_ = -1;
    if (action) {
        action();
    }
}

void MenuBar::markTitleRectsDirty() {
    title_rects_dirty_ = true;
}

void MenuBar::ensureTitleRects() const {
    if (!title_rects_dirty_ && title_rects_.size() == menus_.size()) {
        return;
    }
    title_rects_.assign(menus_.size(), Rect{});
    title_rects_dirty_ = false;
    if (menus_.empty()) {
        return;
    }
    const float height = rect().height > 0.0f ? rect().height : theme().metrics.menuBarHeight;
    const Font& text_font = theme().fonts.body;
    float x = 0.0f;
    for (std::size_t index = 0; index < menus_.size(); ++index) {
        const float text_width = measureText(menus_[index]->title_, text_font).width;
        const float title_width = std::max(kMinTitleWidth, text_width + 2.0f * kTitlePaddingHorizontal);
        title_rects_[index] = {x, 0.0f, title_width, height};
        x += title_width;
    }
}

Rect MenuBar::titleRect(int index) const {
    ensureTitleRects();
    if (index < 0 || index >= static_cast<int>(title_rects_.size())) {
        return {};
    }
    return title_rects_[static_cast<std::size_t>(index)];
}

int MenuBar::menuIndexAt(Point point) const {
    ensureTitleRects();
    for (std::size_t index = 0; index < title_rects_.size(); ++index) {
        if (title_rects_[index].contains(point)) {
            return static_cast<int>(index);
        }
    }
    return -1;
}

void MenuBar::suppressNextOpen(int index) {
    suppressed_index_ = index;
    suppressed_until_ = std::chrono::steady_clock::now() + std::chrono::milliseconds(static_cast<int>(kSuppressedOpenWindowMs));
}

bool MenuBar::consumeSuppressedOpen(int index) {
    if (suppressed_index_ != index) {
        suppressed_index_ = -1;
        return false;
    }
    const bool within_window = std::chrono::steady_clock::now() <= suppressed_until_;
    suppressed_index_ = -1;
    return within_window;
}

}  // namespace aurora
