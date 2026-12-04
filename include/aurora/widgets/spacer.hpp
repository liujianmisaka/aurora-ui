#pragma once

#include "aurora/widgets/widget.hpp"

namespace aurora {

// Empty flexible placeholder. Its sizeHint() is the preferred size passed to
// the constructor; give it a layout stretch to absorb remaining space.
class Spacer : public Widget {
public:
    explicit Spacer(Size preferred = {});
    ~Spacer() override = default;

    void setPreferredSize(Size size);
    [[nodiscard]] Size preferredSize() const noexcept { return preferred_; }

    [[nodiscard]] Size sizeHint() const override;

private:
    Size preferred_;
};

}  // namespace aurora
