// Aurora module implementation unit: defines exported entities of module aurora.
module;

#include "internal/platform_prelude.hpp"

module aurora;

import std;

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
