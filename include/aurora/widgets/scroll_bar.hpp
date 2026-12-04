#pragma once

#include "aurora/widgets/widget.hpp"

namespace aurora {

// Thin scroll bar with a rounded thumb. Usually created by ScrollView but it
// can also be used standalone (e.g. next to a custom scrolling area).
//
// The scrollable content is modelled as `range() + pageSize()`: the value is a
// scroll offset in [0, range()] and pageSize() is the viewport extent used to
// size the thumb. Both are plain DIP values; the widget never talks to Win32.
class ScrollBar : public Widget {
public:
    explicit ScrollBar(Orientation orientation = Orientation::Vertical);
    ~ScrollBar() override;

    [[nodiscard]] Orientation orientation() const noexcept { return orientation_; }
    void setOrientation(Orientation orientation);

    // Maximum scroll offset; the valid value range is [0, range()].
    [[nodiscard]] float range() const noexcept { return range_; }
    void setRange(float maximum);

    // Viewport extent, used for the thumb-to-track ratio.
    [[nodiscard]] float pageSize() const noexcept { return page_size_; }
    void setPageSize(float page_size);

    [[nodiscard]] float value() const noexcept { return value_; }
    void setValue(float value);

    [[nodiscard]] Size sizeHint() const override;
    void paintEvent(PaintEvent& event) override;

    // Emitted whenever value() changes (user interaction and setValue()).
    Signal<void(float)> valueChanged;

protected:
    void mousePressEvent(MouseEvent& event) override;
    void mouseReleaseEvent(MouseEvent& event) override;
    void mouseMoveEvent(MouseEvent& event) override;
    void wheelEvent(WheelEvent& event) override;
    void cancelInteraction() override;

private:
    [[nodiscard]] float trackLength() const;
    [[nodiscard]] float thumbLength(float track_length) const;
    [[nodiscard]] Rect thumbRect() const;
    void applyValue(float new_value, bool emit_signal);

    Orientation orientation_;
    float range_ = 1.0f;
    float page_size_ = 1.0f;
    float value_ = 0.0f;
    float drag_offset_ = 0.0f;
    bool dragging_ = false;
};

}  // namespace aurora
