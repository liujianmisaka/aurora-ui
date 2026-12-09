// Aurora UI: diagnostics logging and minidump crash handler.
module;

#include <windows.h>
#include <dbghelp.h>
#include <time.h>

module aurora;

import std;
import :internal;

namespace aurora {

namespace {

std::mutex& logMutex() {
    static std::mutex mutex;
    return mutex;
}

std::ofstream& logStream() {
    static std::ofstream stream;
    return stream;
}

std::filesystem::path& logPath() {
    static std::filesystem::path path;
    return path;
}

std::filesystem::path& dumpPath() {
    static std::filesystem::path path;
    return path;
}

std::wstring& dumpDirectoryWide() {
    static std::wstring path;
    return path;
}

LONG WINAPI crashFilter(EXCEPTION_POINTERS* exception) {
    const std::wstring& directory = dumpDirectoryWide();
    if (!directory.empty()) {
        std::error_code error;
        std::filesystem::create_directories(directory, error);
        const auto ticks = std::chrono::steady_clock::now().time_since_epoch().count();
        const std::wstring file =
            directory + L"\\aurora-crash-" + std::to_wstring(ticks) + L".dmp";
        HANDLE handle = ::CreateFileW(file.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                                      FILE_ATTRIBUTE_NORMAL, nullptr);
        if (handle != INVALID_HANDLE_VALUE) {
            MINIDUMP_EXCEPTION_INFORMATION information{};
            information.ThreadId = ::GetCurrentThreadId();
            information.ExceptionPointers = exception;
            information.ClientPointers = FALSE;
            (void)::MiniDumpWriteDump(::GetCurrentProcess(), ::GetCurrentProcessId(), handle,
                                      MiniDumpNormal, &information, nullptr, nullptr);
            ::CloseHandle(handle);
        }
    }
    return EXCEPTION_EXECUTE_HANDLER;
}

}  // namespace

bool Diagnostics::initialize(const std::filesystem::path& log_file) {
    std::lock_guard lock(logMutex());
    logStream().close();
    logPath() = log_file;
    if (log_file.has_parent_path()) {
        std::error_code error;
        std::filesystem::create_directories(log_file.parent_path(), error);
    }
    logStream().open(log_file, std::ios::binary | std::ios::app);
    return logStream().is_open();
}

void Diagnostics::shutdown() {
    std::lock_guard lock(logMutex());
    logStream().flush();
    logStream().close();
}

void Diagnostics::log(std::string_view level, std::string_view message) {
    std::lock_guard lock(logMutex());
    if (!logStream().is_open()) {
        return;
    }
    const auto now = std::chrono::system_clock::now();
    const std::time_t time = std::chrono::system_clock::to_time_t(now);
    std::tm local{};
    ::localtime_s(&local, &time);
    char stamp[32]{};
    std::strftime(stamp, sizeof(stamp), "%Y-%m-%d %H:%M:%S", &local);
    logStream() << '[' << stamp << "][" << level << "] " << message << '\n';
    logStream().flush();
}

void Diagnostics::installCrashHandler(const std::filesystem::path& dump_directory) {
    dumpPath() = dump_directory;
    dumpDirectoryWide() = dump_directory.wstring();
    (void)::SetUnhandledExceptionFilter(crashFilter);
}

std::filesystem::path Diagnostics::logFile() {
    std::lock_guard lock(logMutex());
    return logPath();
}

}  // namespace aurora
