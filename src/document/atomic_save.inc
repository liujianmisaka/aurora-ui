// Included in the document implementation and the filesystem fault tests.
// The only replaceable operations are the three OS boundaries that can fail
// after a temporary file was successfully opened.
namespace {
struct SaveOperations {
    decltype(&::WriteFile) write = ::WriteFile;
    decltype(&::CloseHandle) close = ::CloseHandle;
    decltype(&::MoveFileExW) replace = ::MoveFileExW;
};

[[nodiscard]] aurora::Status saveAtomically(const std::filesystem::path& destination,
                                            std::string_view text, SaveOperations ops = {}) {
    static std::atomic<unsigned long long> sequence{0};
    std::filesystem::path temporary;
    HANDLE file = INVALID_HANDLE_VALUE;
    for (int attempt = 0; attempt < 32; ++attempt) {
        temporary = destination.parent_path() /
            std::format(L".aurora-{}-{}-{}.tmp", ::GetCurrentProcessId(), ::GetTickCount64(),
                        sequence.fetch_add(1, std::memory_order_relaxed));
        if (temporary == destination) continue;
        file = ::CreateFileW(temporary.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW,
                             FILE_ATTRIBUTE_NORMAL, nullptr);
        if (file != INVALID_HANDLE_VALUE || ::GetLastError() != ERROR_FILE_EXISTS) break;
    }
    if (file == INVALID_HANDLE_VALUE) {
        return std::unexpected(aurora::Error::make(aurora::ErrorCode::Io, "cannot create document temporary file"));
    }

    bool written = true;
    while (!text.empty()) {
        DWORD bytes = 0;
        const auto size = static_cast<DWORD>(std::min<std::size_t>(text.size(), 1024 * 1024));
        if (!ops.write(file, text.data(), size, &bytes, nullptr) || !bytes) {
            written = false;
            break;
        }
        text.remove_prefix(bytes);
    }
    written = written && ::FlushFileBuffers(file);
    const bool closed = ops.close(file) != FALSE;
    if (written && closed && ops.replace(temporary.c_str(), destination.c_str(),
                                          MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        return {};
    }
    ::DeleteFileW(temporary.c_str());
    const char* message = !written ? "cannot write document" :
                          !closed ? "cannot close document" : "cannot replace document";
    return std::unexpected(aurora::Error::make(aurora::ErrorCode::Io, message));
}
}  // namespace
