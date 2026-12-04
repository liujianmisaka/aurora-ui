#include "aurora/core/signal.hpp"

#include <memory>

#include "aurora/layout/layout.hpp"
#include "aurora/widgets/widget.hpp"

namespace aurora {

Size Layout::measureChild(const Widget& child, Constraints constraints) const {
    return child.measure(constraints);
}

}  // namespace aurora
