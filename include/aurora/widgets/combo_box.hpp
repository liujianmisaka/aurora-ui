#pragma once

#include <memory>
#include <string>
#include <vector>

#include "aurora/app/timer.hpp"
#include "aurora/widgets/widget.hpp"

namespace aurora {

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
    ComboBox();
    ~ComboBox() override;

    void addItem(std::string item);
    void clearItems();
    [[nodiscard]] int count() const noexcept;
    [[nodiscard]] int currentIndex() const noexcept { return current_index_; }
    // -1 clears the selection; values outside [-1, count) are treated as -1.
    void setCurrentIndex(int index);
    [[nodiscard]] std::string currentText() const;

    [[nodiscard]] std::string placeholder() const;
    void setPlaceholder(std::string placeholder);

    [[nodiscard]] bool isPopupOpen() const noexcept { return popup_ != nullptr; }

    [[nodiscard]] Size sizeHint() const override;
    void paintEvent(PaintEvent& event) override;

    Signal<void(int)> currentChanged;

protected:
    void mousePressEvent(MouseEvent& event) override;
    void mouseReleaseEvent(MouseEvent& event) override;
    void keyPressEvent(KeyEvent& event) override;

private:
    void showPopup();
    void requestClosePopup();
    void finishClosePopup();
    void moveCurrent(int delta);
    void commitFromPopup(int index);

    std::vector<std::string> items_;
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

}  // namespace aurora
