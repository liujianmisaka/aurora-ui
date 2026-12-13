// Only call from an automated entry point, before creating an Aurora window.
// The process environment also reaches DLL builds and child probes.
#pragma once
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace aurora_test {
inline bool backgroundWindows() {
    constexpr auto name = "AURORA_TEST_WINDOW_MODE";
    char mode[32]{};
    size_t length = 0;
    if (::getenv_s(&length, mode, sizeof(mode), name) == 0) {
        if (std::strcmp(mode, "interactive") == 0) return false;
        if (std::strcmp(mode, "background") == 0) return true;
    }
    if (::_putenv_s(name, "background") != 0) {
        std::fputs("Cannot enable background test windows\n", stderr);
        std::exit(EXIT_FAILURE);
    }
    return true;
}
}  // namespace aurora_test
