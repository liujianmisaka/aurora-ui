// Aurora module implementation unit: defines exported entities of module aurora.
module;

#include "internal/platform_prelude.hpp"

module aurora;

import std;

#include "internal/native.hpp"

namespace aurora::detail {

Key keyFromVirtualKey(WPARAM virtual_key) {
    // Public Key values intentionally mirror Win32 virtual-key codes.
    if (virtual_key <= 0xFEu) {
        return static_cast<Key>(virtual_key);
    }
    return Key::Unknown;
}

}  // namespace aurora::detail
