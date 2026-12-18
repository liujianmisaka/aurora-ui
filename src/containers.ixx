export module aurora.ui:containers;

import std;
import aurora.core;
import :events;
import :accessibility;
import :paint;
import :theme;
import :widget;
import :basic_controls;

export {
namespace aurora {

// Single-column list with internal vertical scrolling.
//
// The scroll bar is painted by the control itself (no child ScrollBar) so the
// hit-testing and z-order stay trivial; it only appears when the items are
// taller than the viewport. Selection follows click / keyboard; a double click
// or Enter emits itemActivated().
class ListBox : public Widget {
public:
    [[nodiscard]] AccessibleInfo accessibility() override {
        AccessibleInfo info;
        info.role = AccessibleRole::List;
        return info;
    }
    ListBox();
    ~ListBox() override;

    void addItem(std::string item);
    void addChoice(std::string value, std::string label);
    [[nodiscard]] int indexOfValue(std::string_view value) const noexcept;
    [[nodiscard]] std::string currentValue() const;
    void insertItem(int index, std::string item);
    bool removeItem(int index);
    void clearItems();

    [[nodiscard]] std::span<const std::string> items() const noexcept;
    [[nodiscard]] int count() const noexcept;

    // -1 clears the selection; values outside [-1, count) are treated as -1.
    [[nodiscard]] int currentIndex() const noexcept { return current_index_; }
    void setCurrentIndex(int index);
    [[nodiscard]] std::string currentText() const;

    [[nodiscard]] Size sizeHint() const override;
    void paintEvent(PaintEvent& event) override;

    // Geometry of one row in local coordinates; used by UI Automation. Returns
    // an empty rect for out-of-range indices.
    [[nodiscard]] Rect itemRect(int index) const;

    Signal<void(int)> currentChanged;
    // Also reports index shifts when the same selected item moves.
    Signal<void(int)> currentIndexChanged;
    // Emitted on a left click that selects a row (single click commit).
    Signal<void(int)> itemClicked;
    Signal<void(int)> itemActivated;

protected:
    void mousePressEvent(MouseEvent& event) override;
    void mouseReleaseEvent(MouseEvent& event) override;
    void mouseMoveEvent(MouseEvent& event) override;
    void mouseDoubleClickEvent(MouseEvent& event) override;
    void mouseLeaveEvent(MouseEvent& event) override;
    void wheelEvent(WheelEvent& event) override;
    void keyPressEvent(KeyEvent& event) override;
    void focusInEvent(FocusEvent& event) override;
    void focusOutEvent(FocusEvent& event) override;
    void layoutEvent() override;
    void cancelInteraction() override;

private:
    [[nodiscard]] float rowHeight() const;
    [[nodiscard]] float viewportHeight() const;
    [[nodiscard]] float contentHeight() const;
    [[nodiscard]] float maximumScroll() const;
    [[nodiscard]] bool scrollbarVisible() const;
    [[nodiscard]] float scrollbarWidth() const;
    [[nodiscard]] Rect scrollbarThumbRect() const;
    [[nodiscard]] int rowAt(float y) const;
    [[nodiscard]] int pageStep() const;

    void setCurrentIndexInternal(int index, bool emit_signal);
    void setScrollOffset(float offset);
    void ensureVisible(int index);
    void clampScrollOffset();

    std::vector<std::string> items_, values_;
    int current_index_ = -1;
    int hover_index_ = -1;
    int pressed_row_ = -1;
    float scroll_offset_ = 0.0f;
    bool dragging_scrollbar_ = false;
    float scrollbar_drag_offset_ = 0.0f;
};

class ScrollBar;

// Clipping container with overlay scroll bars.
//
// The content widget is laid out at its sizeHint() (expanded to at least the
// viewport) and shifted by -scrollOffset(); the ScrollBar children are drawn on
// top and only appear when the content overflows. Wheel scrolling is consumed
// when it actually changes the offset, so a ScrollView nested in another one
// still bubbles at its edges.
class ScrollView : public Widget {
public:
    ScrollView();
    ~ScrollView() override;

    // Takes ownership; replacing the content destroys the previous one.
    void setContent(std::unique_ptr<Widget> content);
    [[nodiscard]] Widget* content() noexcept { return content_; }
    [[nodiscard]] const Widget* content() const noexcept { return content_; }

    void setScrollOffset(Point offset);
    [[nodiscard]] Point scrollOffset() const noexcept { return offset_; }

    [[nodiscard]] Size sizeHint() const override;
    void paintEvent(PaintEvent& event) override;

protected:
    void wheelEvent(WheelEvent& event) override;
    void layoutEvent() override;

private:
    void applyOffset(Point offset);
    void updateScrollBars();
    void onBarValueChanged(Orientation orientation, float value);

    Widget* content_ = nullptr;
    ScrollBar* vertical_bar_ = nullptr;
    ScrollBar* horizontal_bar_ = nullptr;
    Point offset_;
    bool syncing_bars_ = false;
    Connection vertical_bar_connection_;
    Connection horizontal_bar_connection_;
    // The content child is destroyed after ScrollView members; a ScopedConnection
    // prevents a dangling [this] callback during base-class destruction.
    ScopedConnection content_connection_;
};

class ListBox;
class Window;

// Drop-down selection control.
//
// The closed state paints like a text field with a chevron. Opening creates a
// borderless top-most popup Window whose content is a ListBox; the popup closes
// itself on selection, Escape or deactivation. Popup destruction is deferred by
// one millisecond (Timer) so the Window is never deleted from inside its own
// event dispatch.
class ComboBox : public Widget {
public:
    [[nodiscard]] AccessibleInfo accessibility() override;
    ComboBox();
    ~ComboBox() override;

    void setSearchable(bool enabled);
    [[nodiscard]] bool isSearchable() const noexcept { return searchable_; }
    Status replaceChoices(std::vector<std::pair<std::string, std::string>> choices);
    [[nodiscard]] std::vector<int> matchingChoices(std::string_view query) const;
    void addItem(std::string item);
    void addChoice(std::string value, std::string label);
    [[nodiscard]] int indexOfValue(std::string_view value) const noexcept;
    [[nodiscard]] std::string currentValue() const;
    void clearItems();
    [[nodiscard]] int count() const noexcept;
    [[nodiscard]] int currentIndex() const noexcept { return current_index_; }
    // -1 clears the selection; values outside [-1, count) are treated as -1.
    void setCurrentIndex(int index);
    [[nodiscard]] std::string currentText() const;

    [[nodiscard]] std::string placeholder() const;
    void setPlaceholder(std::string placeholder);

    [[nodiscard]] bool isPopupOpen() const noexcept { return popup_ != nullptr; }
    // Open/close the drop-down programmatically (also used by UI Automation).
    void openPopup();
    void closePopup();

    [[nodiscard]] Size sizeHint() const override;
    void paintEvent(PaintEvent& event) override;

    Signal<void(int)> currentChanged;

protected:
    void mousePressEvent(MouseEvent& event) override;
    void mouseReleaseEvent(MouseEvent& event) override;
    void keyPressEvent(KeyEvent& event) override;

private:
    bool searchable_ = false;
    std::vector<int> matches_;
    void filterPopup(std::string_view query);
    void showPopup();
    void requestClosePopup();
    void finishClosePopup();
    void moveCurrent(int delta);
    void commitFromPopup(int index);

    std::vector<std::string> items_, values_;
    int current_index_ = -1;
    std::string placeholder_;
    std::unique_ptr<Window> popup_;
    ListBox* popup_list_ = nullptr;
    Timer popup_close_timer_;
    Connection close_timer_connection_;
    Connection popup_deactivated_connection_;
    Connection popup_key_connection_;
    Connection popup_current_connection_;
    Connection popup_activated_connection_;
    ScopedConnection owner_closed_connection_;
    bool closing_ = false;
    bool syncing_popup_ = false;
};

// Tabbed page container. Pages are ordinary widgets owned by the TabView; only
// the current page is visible. The tab strip is self-painted and can be aligned
// to the start, the center or the end of the widget (or stretched to fill it).
//
// Interaction:
//  - Left click on a tab activates it.
//  - Mouse hover highlights the tab under the cursor.
//  - With keyboard focus: Left/Right/Home/End change the current tab and
//    Ctrl+Tab / Ctrl+Shift+Tab cycle through the pages.
class TabView : public Widget {
public:
    [[nodiscard]] AccessibleInfo accessibility() override {
        AccessibleInfo info;
        info.role = AccessibleRole::Tab;
        return info;
    }
    TabView();
    ~TabView() override;

    // Appends a page, takes ownership and returns its index. The first page
    // becomes current automatically.
    int addTab(std::string title, std::unique_ptr<Widget> page);

    // Adds a translated tab; the title is re-resolved on language changes.
    int addTabKey(std::string title_key, std::unique_ptr<Widget> page);

    void retranslate() override;
    // Removes the tab at `index` (the page is destroyed). Returns false when the
    // index is out of range.
    bool removeTab(int index);
    // Removes and destroys every tab.
    void clearTabs();

    [[nodiscard]] int tabCount() const noexcept;
    [[nodiscard]] std::string_view tabTitle(int index) const;
    void setTabTitle(int index, std::string title);

    // -1 means "no page"; values above the last index clamp to the last page.
    void setCurrentIndex(int index);
    [[nodiscard]] int currentIndex() const noexcept;
    [[nodiscard]] Widget* currentPage() const noexcept;
    // Page widget at `index`, or nullptr when the index is out of range.
    [[nodiscard]] Widget* page(int index) const noexcept;

    void setTabAlignment(Align alignment);
    [[nodiscard]] Align tabAlignment() const noexcept { return alignment_; }

    // Height of the tab strip in DIPs (theme.metrics.tabHeight).
    [[nodiscard]] float tabHeaderHeight() const;

    // Emitted whenever the current index changes (including -1 when the last
    // tab is removed). The argument is the new current index.
    Signal<void(int)> currentChanged;

    [[nodiscard]] Size sizeHint() const override;
    void paintEvent(PaintEvent& event) override;

protected:
    void mousePressEvent(MouseEvent& event) override;
    void mouseMoveEvent(MouseEvent& event) override;
    void mouseLeaveEvent(MouseEvent& event) override;
    void keyPressEvent(KeyEvent& event) override;
    void layoutEvent() override;

private:
    struct Tab {
        std::string title;
        Widget* page = nullptr;
        std::string translation_key;
    };

    // Recomputes the cached tab rectangles for the current geometry/alignment.
    void ensureTabRects() const;
    void markTabRectsDirty();
    void layoutPages();
    void updatePageVisibility();
    void synchronizeCurrentIndex(bool emit_change);
    [[nodiscard]] int tabIndexAt(Point point) const;
    [[nodiscard]] Rect headerRect() const;
    [[nodiscard]] Rect pageRect() const;

    std::vector<Tab> tabs_;
    int current_index_ = -1;
    int hover_index_ = -1;
    Align alignment_ = Align::Start;

    // Cached tab strip layout; mutable so painting and hit testing can refresh
    // it without logical state changes.
    mutable std::vector<Rect> tab_rects_;
    mutable bool tab_rects_dirty_ = true;
};

// Tabbed command ribbon: each tab is a ToolBar page. A compact stand-in for
// the MFC/Qt ribbon/toolbar pattern.
class Ribbon final : public TabView {
public:
    Ribbon();
    ~Ribbon() override = default;

    ToolBar& addTab(std::string title);
};

class MenuBar;
class Window;

namespace detail {
class MenuPanel;
}

// A single drop-down menu owned by a MenuBar. Items are plain label/action/
// shortcut triples; separators are horizontal dividers.
class Menu {
public:
    Menu(const Menu&) = delete;
    Menu& operator=(const Menu&) = delete;
    Menu(Menu&&) = delete;
    Menu& operator=(Menu&&) = delete;

    void setTitle(std::string title);
    [[nodiscard]] const std::string& title() const noexcept { return title_; }

    Menu& addItem(std::string label, std::function<void()> action = {}, std::string shortcut = {});
    Menu& addCommand(std::string label, std::shared_ptr<CommandRouter> router,
                     std::string id, std::string shortcut = {});
    [[nodiscard]] bool isItemEnabled(std::size_t index) const;
    bool trigger(std::size_t index);
    Menu& addSeparator();
    void clear();

    [[nodiscard]] std::size_t itemCount() const noexcept { return items_.size(); }
    [[nodiscard]] bool isEmpty() const noexcept { return items_.empty(); }

private:
    struct Item {
        bool separator = false;
        std::string label;
        std::string shortcut;
        std::function<void()> action;
        std::function<bool()> enabled;
    };

    friend class MenuBar;

    Menu(MenuBar* owner, std::string title);

    MenuBar* owner_ = nullptr;
    std::string title_;
    std::vector<Item> items_;
};

// A horizontal menu bar: self-painted titles that open a borderless popup
// window containing the menu items. Clicking a title opens its menu; while a
// menu is open moving over another title switches to it. The popup closes on
// item activation, on Escape and when it loses activation (click elsewhere).
class MenuBar : public Widget {
public:
    [[nodiscard]] AccessibleInfo accessibility() override {
        AccessibleInfo info;
        info.role = AccessibleRole::MenuBar;
        return info;
    }
    MenuBar();
    ~MenuBar() override;

    // Appends a menu and returns it. The MenuBar owns the Menu.
    Menu& addMenu(std::string title);
    void clearMenus();
    [[nodiscard]] int menuCount() const noexcept;
    [[nodiscard]] Menu* menuAt(int index) noexcept;
    [[nodiscard]] const Menu* menuAt(int index) const noexcept;

    [[nodiscard]] Size sizeHint() const override;
    void paintEvent(PaintEvent& event) override;

protected:
    void mousePressEvent(MouseEvent& event) override;
    void mouseMoveEvent(MouseEvent& event) override;
    void mouseLeaveEvent(MouseEvent& event) override;
    void keyPressEvent(KeyEvent& event) override;
    void layoutEvent() override;

private:
    friend class Menu;

    void ensurePopup();
    void openMenu(int index);
    void closePopup();
    void handlePopupDeactivated();
    void handlePopupKey(Key key);
    void handleItemActivated(std::function<void()> action);

    void markTitleRectsDirty();
    void ensureTitleRects() const;
    [[nodiscard]] Rect titleRect(int index) const;
    [[nodiscard]] int menuIndexAt(Point point) const;

    void suppressNextOpen(int index);
    [[nodiscard]] bool consumeSuppressedOpen(int index);

    std::vector<std::unique_ptr<Menu>> menus_;
    mutable std::vector<Rect> title_rects_;
    mutable bool title_rects_dirty_ = true;

    int hover_index_ = -1;
    int open_index_ = -1;
    int suppressed_index_ = -1;
    std::chrono::steady_clock::time_point suppressed_until_{};
    bool closing_ = false;

    std::unique_ptr<Window> popup_;
    detail::MenuPanel* panel_ = nullptr;
    Connection popup_deactivated_;
    Connection popup_key_pressed_;
    // Disconnects automatically if this MenuBar is destroyed while the owner
    // window is still alive (content replacement / tab removal).
    ScopedConnection window_closed_;
};

}  // namespace aurora
}  // export
