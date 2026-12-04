#pragma once

#include <memory>

#include "aurora/widgets/widget.hpp"

namespace aurora {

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

}  // namespace aurora
