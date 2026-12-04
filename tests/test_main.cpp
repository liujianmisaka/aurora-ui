#include <exception>
#include <iostream>
#include "aurora_test.hpp"

import aurora;

// Test runner entry point.
//
// The single aurora::Application instance is created here, before the test
// runner executes any test case: window tests create hidden Windows, and text
// tests need GDI+ initialized, so the UI backend must be up for the whole run.



int main(int argc, char** argv) {
    try {
        aurora::Application application("Aurora UI Tests");
        return aurora::test::run(argc, argv);
    } catch (const std::exception& error) {
        std::cerr << "aurora_tests: failed to initialize the UI backend: " << error.what() << '\n';
        return 2;
    }
}
