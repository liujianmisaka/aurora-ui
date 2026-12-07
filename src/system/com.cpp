// Aurora UI: COM apartment RAII boundary.
module;

#include <windows.h>
#include <objbase.h>

module aurora;

import std;
import :internal;

namespace aurora {

ComApartment::ComApartment(bool single_threaded) {
    const HRESULT result = ::CoInitializeEx(
        nullptr, single_threaded ? COINIT_APARTMENTTHREADED : COINIT_MULTITHREADED);
    initialized_ = SUCCEEDED(result);
}

ComApartment::~ComApartment() {
    if (initialized_) {
        ::CoUninitialize();
    }
}

}  // namespace aurora
