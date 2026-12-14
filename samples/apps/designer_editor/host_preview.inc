// No host is discovered from the document. Only an explicit executable can run.
struct HostPreview {
    std::filesystem::path dir;
    HANDLE process = nullptr;
    HostPreview() {
        auto base = std::filesystem::temp_directory_path();
        auto candidate = base / std::format("aurora-preview-{}-{}", GetCurrentProcessId(),
                                            std::chrono::steady_clock::now().time_since_epoch().count());
        if (!std::filesystem::create_directory(candidate)) throw std::runtime_error("Cannot create preview workspace");
        dir = candidate;
    }
    HostPreview(const HostPreview&) = delete;
    ~HostPreview() {
        if (process) {
            if (WaitForSingleObject(process, 0) == WAIT_TIMEOUT) {
                TerminateProcess(process, 1);
                WaitForSingleObject(process, 1500);
            }
            CloseHandle(process);
        }
        std::error_code ec;
        std::filesystem::remove_all(dir, ec);
    }
    void start(const std::filesystem::path& exe, const std::string& draft, const aurora::UiBindings& bindings,
               bool live) {
        if (!exe.is_absolute() || !std::filesystem::is_regular_file(exe) || exe.extension() != L".exe")
            throw std::runtime_error("Pass --preview-host with a trusted preview executable");
        std::ofstream form(dir / "draft.aurora.ui", std::ios::binary);
        form << draft;
        form.close();
        std::ofstream data(dir / "fields.txt", std::ios::binary);
        for (const auto& [k, v] : bindings)
            data << std::quoted(k) << ' ' << std::quoted(v) << '\n';
        data.close();
        if (!form || !data) throw std::runtime_error("Cannot write preview snapshot");
        auto line = L"\"" + exe.wstring() + (live ? L"\" --live \"" : L"\" --render \"") + dir.wstring() + L"\"";
        STARTUPINFOW startup{};
        startup.cb = sizeof(startup);
        PROCESS_INFORMATION info{};
        if (!CreateProcessW(exe.c_str(), line.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, dir.c_str(),
                            &startup, &info))
            throw std::runtime_error("Cannot launch preview host");
        process = info.hProcess;
        CloseHandle(info.hThread);
    }

    void finish(aurora::Window& owner, bool live, std::chrono::seconds limit) {
        aurora::Dialog wait("External preview", {430, 165});
        wait.setBodyWidget(std::make_unique<aurora::Label>(live ? "Close the host window to return" : "Rendering..."));
        wait.addButton("Cancel", aurora::DialogResult::Rejected);
        const auto deadline = std::chrono::steady_clock::now() + limit;
        aurora::Timer timer;
        bool timeout = false;
        timer.timeout.connect([&] {
            if (WaitForSingleObject(process, 0) == WAIT_OBJECT_0)
                wait.accept();
            else if (std::chrono::steady_clock::now() > deadline &&
                     !(live && std::filesystem::is_regular_file(dir / "geometry.txt"))) {
                timeout = true;
                wait.reject();
            }
        });
        timer.start(std::chrono::milliseconds(60));
        auto result = wait.exec(&owner);
        timer.stop();
        if (result != aurora::DialogResult::Accepted)
            throw std::runtime_error(timeout ? "Preview timed out" : "Preview cancelled");
        DWORD code{};
        if (!GetExitCodeProcess(process, &code) || code != 0 ||
            !std::filesystem::is_regular_file(dir / "geometry.txt")) {
            std::ifstream error(dir / "error.txt");
            std::string message;
            std::getline(error, message);
            throw std::runtime_error(message.empty() ? "Preview host failed" : message);
        }
    }
};
