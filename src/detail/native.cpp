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


namespace aurora::detail {

Key keyFromVirtualKey(WPARAM virtual_key) {
    // Public Key values intentionally mirror Win32 virtual-key codes.
    if (virtual_key <= 0xFEu) {
        return static_cast<Key>(virtual_key);
    }
    return Key::Unknown;
}

}  // namespace aurora::detail
