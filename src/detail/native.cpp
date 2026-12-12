module;

#include <windows.h>

module aurora.ui;

import std;
import :win_window;

namespace aurora::detail {

Key keyFromVirtualKey(WPARAM virtual_key) {
    // Public Key values intentionally mirror Win32 virtual-key codes.
    if (virtual_key <= 0xFEu) {
        return static_cast<Key>(virtual_key);
    }
    return Key::Unknown;
}

}  // namespace aurora::detail
