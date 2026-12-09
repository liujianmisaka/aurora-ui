// Aurora UI: COM ownership helpers.
module;

#include <windows.h>
#include <ole2.h>

module aurora.com;

import std;
import aurora.core;
import aurora.ui;

namespace aurora {

OleScope::OleScope() {
    initialized_ = ::OleInitialize(nullptr) == S_OK;
}

OleScope::~OleScope() {
    if (initialized_) {
        ::OleUninitialize();
    }
}

}  // namespace aurora
