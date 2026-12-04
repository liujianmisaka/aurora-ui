#include "aurora/widgets/spacer.hpp"

namespace aurora {

Spacer::Spacer(Size preferred) : Widget("Spacer"), preferred_(preferred) {
    setFocusPolicy(FocusPolicy::None);
}

void Spacer::setPreferredSize(Size size) {
    if (preferred_ == size) {
        return;
    }
    preferred_ = size;
    invalidateLayout();
    update();
}

Size Spacer::sizeHint() const {
    return preferred_;
}

}  // namespace aurora
