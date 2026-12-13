#include "../tools/test_windows.inc"
#include <cstdio>

import std;
import aurora;

#include "aurora_test.inc"

// Test runner entry point.
//
// The single aurora::Application instance is created here, before the test
// runner executes any test case: window tests create hidden Windows, and text
// tests need GDI+ initialized, so the UI backend must be up for the whole run.



int main(int argc, char** argv) {
    aurora_test::backgroundWindows();
    try {
        aurora::Application application("Aurora UI Tests");
        return aurora::test::run(argc, argv);
    } catch (const std::exception& error) {
        std::cerr << "aurora_tests: failed to initialize the UI backend: " << error.what() << '\n';
        return 2;
    }
}



