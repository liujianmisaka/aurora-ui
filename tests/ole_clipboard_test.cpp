// Standalone OLE clipboard smoke test (separate process from aurora_tests to
// avoid OLE/D2D global-state interactions).
#include <cstdio>
#include <windows.h>

import std;
import aurora;

bool isolateClipboard() {
    // Clipboard data is shared per window station. Never clear the user's
    // clipboard, even when this test is started from an interactive shell.
    const HWINSTA original = ::GetProcessWindowStation();
    const auto name = std::format(L"AuroraOle-{}-{}", ::GetCurrentProcessId(), ::GetTickCount64());
    constexpr DWORD access = WINSTA_ACCESSCLIPBOARD | WINSTA_CREATEDESKTOP |
                             WINSTA_ACCESSGLOBALATOMS | WINSTA_READATTRIBUTES;
    const HWINSTA isolated = ::CreateWindowStationW(name.c_str(), 0, access, nullptr);
    if (!isolated) {
        std::fprintf(stderr, "CreateWindowStationW failed: %lu\n", ::GetLastError());
        return false;
    }
    if (!original || !::SetProcessWindowStation(isolated)) {
        std::fprintf(stderr, "SetProcessWindowStation failed: %lu\n", ::GetLastError());
        return false;
    }
    wchar_t actual[128]{};
    DWORD needed = 0;
    if (!::GetUserObjectInformationW(::GetProcessWindowStation(), UOI_NAME, actual,
                                     sizeof(actual), &needed) || name != actual) {
        std::fprintf(stderr, "private window station not active\n");
        return false;
    }
    const HDESK desktop = ::CreateDesktopW(L"AuroraOle", nullptr, nullptr, 0,
                                           GENERIC_ALL, nullptr);
    if (!desktop || !::SetThreadDesktop(desktop)) {
        std::fprintf(stderr, "cannot isolate clipboard (desktop): %lu\n", ::GetLastError());
        return false;
    }
    // Keep both handles alive until process exit, including OLE shutdown.
    std::printf("Using private window station and desktop\n");
    return true;
}

int main() {
    // A disposable CI runner has its own clipboard. All other test hosts
    // must be able to create a private station before using the OLE API.
    wchar_t runner[64]{};
    ::GetEnvironmentVariableW(L"RUNNER_ENVIRONMENT", runner, 64);
    if (std::wstring_view(runner) != L"github-hosted" && !isolateClipboard()) {
        std::fprintf(stderr, "SKIP: private window station unavailable\n");
        return 77;
    }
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
