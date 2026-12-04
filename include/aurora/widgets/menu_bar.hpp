#pragma once

#include <chrono>
#include <cstddef>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "aurora/core/signal.hpp"
#include "aurora/widgets/widget.hpp"

namespace aurora {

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
