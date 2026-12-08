// Standalone OLE clipboard smoke test (separate process from aurora_tests to
// avoid OLE/D2D global-state interactions).
#include <cstdio>

import std;
import aurora;

int main() {
    aurora::Application application("Aurora OLE clipboard test");
    aurora::OleScope scope;
    if (!scope.isValid()) {
        std::printf("OLE initialization unavailable\n");
        return 1;
    }
    if (!aurora::OleClipboard::setText("aurora ole text")) {
        std::printf("OleClipboard::setText failed\n");
        return 1;
    }
    const std::optional<std::string> text = aurora::OleClipboard::text();
    if (!text.has_value() || *text != "aurora ole text") {
        std::printf("OleClipboard text mismatch\n");
        aurora::OleClipboard::clear();
        return 1;
    }
    aurora::OleClipboard::clear();
    std::printf("OLE clipboard ok\n");
    return 0;
}
