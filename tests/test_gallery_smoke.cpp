#include "aurora_test.hpp"
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <iostream>
#include <iterator>
#include <string>
#include <vector>
#include <windows.h>

import aurora;

// Gallery screenshot smoke test.
//
// Builds on examples/gallery: in `--screenshot <dir>` mode the gallery renders
// light/dark and 1x/1.5x screenshots plus interaction states without showing a
// window. This test launches that binary (GUI subsystem, so only the exit code
// and the produced files are inspected), enforces a 30 s timeout and verifies
// that all eight expected PNG files exist and are non-empty.
//
// The screenshots are written inside this build tree (next to the test binary)
// rather than the system temp directory, so the test also works in sandboxed CI
// environments that only permit writes below the workspace.


// windows.h must come after the standard/aurora headers: NOMINMAX keeps the
// min/max macros out of the C++ standard library headers.
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

namespace {

constexpr DWORD kGalleryTimeoutMs = 30000;
constexpr std::size_t kExpectedPngCount = 8;

// Absolute path of the directory that contains this test executable
// (build/<preset>/bin); gallery.exe is produced next to it.
std::filesystem::path executableDirectory() {
    wchar_t buffer[32768] = {};
    const DWORD length = ::GetModuleFileNameW(nullptr, buffer, static_cast<DWORD>(std::size(buffer)));
    if (length == 0) {
        return {};
    }
    return std::filesystem::path(std::wstring(buffer, buffer + length)).parent_path();
}

std::wstring quoted(const std::filesystem::path& path) {
    return L"\"" + path.wstring() + L"\"";
}

}  // namespace

TEST_CASE("gallery.screenshot_smoke") {
    const std::filesystem::path exe_dir = executableDirectory();
    REQUIRE(!exe_dir.empty());
    const std::filesystem::path gallery = exe_dir / "gallery.exe";
    if (!std::filesystem::exists(gallery)) {
        std::cout << std::format(
            "  SKIPPED gallery smoke test: '{}' is missing (build the 'gallery' target with "
            "AURORA_BUILD_EXAMPLES=ON).\n",
            gallery.string());
        return;
    }

    const std::filesystem::path output_dir =
        exe_dir / "test-artifacts" /
        std::format("gallery-smoke-{}-{}", static_cast<unsigned long>(::GetCurrentProcessId()),
                    static_cast<unsigned long long>(::GetTickCount64()));

    const std::wstring command_line = quoted(gallery) + L" --screenshot " + quoted(output_dir);
    std::vector<wchar_t> mutable_command_line(command_line.begin(), command_line.end());
    mutable_command_line.push_back(L'\0');

    STARTUPINFOW startup_info{};
    startup_info.cb = sizeof(startup_info);
    PROCESS_INFORMATION process_info{};
    const BOOL created = ::CreateProcessW(gallery.c_str(), mutable_command_line.data(), nullptr, nullptr, FALSE,
                                          CREATE_NO_WINDOW, nullptr, nullptr, &startup_info, &process_info);
    if (created == FALSE) {
        std::cout << std::format("  failed to start '{}' (Win32 error {})\n", gallery.string(),
                                 static_cast<unsigned long>(::GetLastError()));
        CHECK(false);
        return;
    }
    CHECK(process_info.hProcess != nullptr);
    ::CloseHandle(process_info.hThread);

    const DWORD wait_result = ::WaitForSingleObject(process_info.hProcess, kGalleryTimeoutMs);
    if (wait_result == WAIT_TIMEOUT) {
        // Never hang the test runner on a broken gallery build.
        (void)::TerminateProcess(process_info.hProcess, 1);
        (void)::WaitForSingleObject(process_info.hProcess, 5000);
        ::CloseHandle(process_info.hProcess);
        std::cout << std::format("  gallery --screenshot timed out after {} ms; process terminated\n",
                                 static_cast<unsigned long>(kGalleryTimeoutMs));
        CHECK(false);
        return;
    }

    DWORD exit_code = 1;
    (void)::GetExitCodeProcess(process_info.hProcess, &exit_code);
    ::CloseHandle(process_info.hProcess);
    if (exit_code != 0) {
        std::cout << std::format("  gallery --screenshot exited with code {}\n",
                                 static_cast<unsigned long>(exit_code));
    }
    CHECK_EQ(exit_code, 0UL);

    // All eight documented screenshots must have been written.
    const char* expected_files[] = {
        "gallery-light.png",       "gallery-light@1.5x.png", "gallery-dark.png",
        "gallery-dark@1.5x.png",   "gallery-light-hover.png", "gallery-light-focus.png",
        "gallery-dark-hover.png",  "gallery-dialog.png",
    };
    std::error_code file_error;
    for (const char* name : expected_files) {
        const std::filesystem::path file = output_dir / name;
        const bool exists = std::filesystem::exists(file);
        CHECK(exists);
        if (exists) {
            const std::uintmax_t size = std::filesystem::file_size(file, file_error);
            CHECK(size > 0);
            if (file_error) {
                std::cout << std::format("  cannot stat '{}': {}\n", file.string(), file_error.message());
                file_error.clear();
            }
        } else {
            std::cout << std::format("  missing screenshot '{}'\n", file.string());
        }
    }

    // No extra or truncated artefacts beyond the eight expected PNGs.
    std::size_t png_count = 0;
    if (std::filesystem::exists(output_dir)) {
        for (const std::filesystem::directory_entry& entry :
             std::filesystem::directory_iterator(output_dir, file_error)) {
            if (entry.path().extension() == ".png") {
                ++png_count;
            }
        }
    } else {
        std::cout << std::format("  screenshot directory '{}' was not created\n", output_dir.string());
    }
    CHECK_EQ(png_count, kExpectedPngCount);

    // Best-effort cleanup of this run's artefacts.
    std::error_code cleanup_error;
    std::filesystem::remove_all(output_dir, cleanup_error);
}
