#pragma once

#include "aurora/core/signal.hpp"
#include "aurora/widgets/widget.hpp"

namespace aurora {

// Single-value slider. Horizontal sliders grow to the right, vertical sliders
// grow upwards (minimum at the bottom). The thumb follows the mouse while the
// button is held; arrows/Home/End/PageUp/PageDown and the wheel step the value.
class Slider : public Widget {
public:
    explicit Slider(Orientation orientation = Orientation::Horizontal);
    ~Slider() override = default;

    // `minimum` > `maximum` is normalized by swapping the two bounds.
    void setRange(float minimum, float maximum);
    [[nodiscard]] float minimum() const noexcept { return minimum_; }
    [[nodiscard]] float maximum() const noexcept { return maximum_; }

    // Clamped to [minimum(), maximum()]; emits valueChanged() when it changes.
    void setValue(float value);
    [[nodiscard]] float value() const noexcept { return value_; }

    // Granularity used by mouse dragging, the keyboard and the wheel. <= 0 means
    // continuous (keyboard/wheel use 1/100 of the range per step).
    void setStep(float step);
    [[nodiscard]] float step() const noexcept { return step_; }

    [[nodiscard]] Size sizeHint() const override;
    void paintEvent(PaintEvent& event) override;

    Signal<void(float)> valueChanged;

protected:
    void mousePressEvent(MouseEvent& event) override;
    void mouseMoveEvent(MouseEvent& event) override;
    void mouseReleaseEvent(MouseEvent& event) override;
    void keyPressEvent(KeyEvent& event) override;
    void wheelEvent(WheelEvent& event) override;

private:
    [[nodiscard]] float valueRatio() const;
    [[nodiscard]] Rect trackRect() const;
    [[nodiscard]] Point thumbCenter() const;
    [[nodiscard]] float positionToValue(Point position) const;
    void updateValue(float value);

    Orientation orientation_ = Orientation::Horizontal;
    float minimum_ = 0.0f;
    float maximum_ = 100.0f;
    float value_ = 0.0f;
    float step_ = 1.0f;
};

}  // namespace aurora
