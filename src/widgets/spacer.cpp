// Aurora module implementation unit: defines exported entities of module aurora.
module;

#include <windows.h>
#include <objidl.h>
#include <gdiplus.h>
#include <dwmapi.h>
#include <windowsx.h>
#include <shellapi.h>
#include <uxtheme.h>
#include <imm.h>
#include <objbase.h>

module aurora.ui;

import std;
import :internal;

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
