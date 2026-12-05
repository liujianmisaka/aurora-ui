// Aurora module implementation unit: defines exported entities of module aurora.
module;

#include "internal/platform_prelude.hpp"

module aurora;

import std;

namespace aurora {

Size Layout::measureChild(const Widget& child, Constraints constraints) const {
    return child.measure(constraints);
}

}  // namespace aurora
