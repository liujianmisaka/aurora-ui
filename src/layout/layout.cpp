module aurora.ui;

import std;

namespace aurora {

Size Layout::measureChild(const Widget& child, Constraints constraints) const {
    return child.measure(constraints);
}

}  // namespace aurora
