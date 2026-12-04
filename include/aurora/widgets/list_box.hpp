#pragma once

#include <span>
#include <string>
#include <vector>

#include "aurora/widgets/widget.hpp"

namespace aurora {

// Single-column list with internal vertical scrolling.
//
// The scroll bar is painted by the control itself (no child ScrollBar) so the
// hit-testing and z-order stay trivial; it only appears when the items are
// taller than the viewport. Selection follows click / keyboard; a double click
// or Enter emits itemActivated().
class ListBox : public Widget {
public:
    ListBox();
    ~ListBox() override;

    void addItem(std::string item);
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

    Signal<void(int)> currentChanged;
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

    std::vector<std::string> items_;
    int current_index_ = -1;
    int hover_index_ = -1;
    int pressed_row_ = -1;
    float scroll_offset_ = 0.0f;
    bool dragging_scrollbar_ = false;
    float scrollbar_drag_offset_ = 0.0f;
};

}  // namespace aurora
