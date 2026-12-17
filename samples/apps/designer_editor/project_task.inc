namespace project {
File env(const wchar_t *name) {
    std::wstring value(32768, 0);
    auto n = GetEnvironmentVariableW(name, value.data(), static_cast<DWORD>(value.size()));
    if (!n || n >= value.size())
        return {};
    value.resize(n);
    return value;
}
File tools() {
    std::wstring value(32768, 0);
    auto n = GetModuleFileNameW(nullptr, value.data(), static_cast<DWORD>(value.size()));
    check(n > 0 && n < value.size(), "Cannot find designer directory");
    value.resize(n);
    return File(value).parent_path().parent_path();
}
std::wstring quote(const File &path) {
    auto value = path.wstring();
    check(value.find_first_of(L"\"\r\n") == std::wstring::npos, "Invalid path");
    size_t end = value.size();
    while (end && value[end - 1] == L'\\')
        --end;
    return L"\"" + value + std::wstring(value.size() - end, L'\\') + L"\"";
}
struct Handle {
    HANDLE h{};
    Handle() = default;
    Handle(const Handle &) = delete;
    ~Handle() {
        if (h && h != INVALID_HANDLE_VALUE)
            CloseHandle(h);
    }
};
// Only the bundled CLI is launched. Do not evaluate paths or commands from project data.
struct Task {
    Handle job, process;
    File log;
    Task(const File &root, const File &sdk, string action, string config, string kind) {
        check(action == "new" || action == "build" || action == "run" || action == "test" ||
                  action == "publish" || action == "doctor",
              "Invalid action");
        check(config == "Release" || config == "Debug", "Invalid configuration");
        check(kind == "device-manager" || kind == "desktop" || kind == "devices" || kind == "monitor",
              "Invalid template");
        const auto kit = tools(), cli = kit / "aurora.ps1";
        check(fs::is_regular_file(cli), "Open designer_editor in the extracted tools ZIP");
        std::wstring ps(32768, 0);
        auto count = SearchPathW(env(L"PATH").c_str(), L"pwsh.exe", nullptr, static_cast<DWORD>(ps.size()),
                                 ps.data(), nullptr);
        check(count && count < ps.size(), "PowerShell 7 required");
        ps.resize(count);
        auto line = quote(ps) + L" -NoProfile -NonInteractive -File " + quote(cli) + L" " +
                    File(action == "test" ? "run" : action).wstring() + L" -Config " + File(config).wstring();
        if (action != "doctor")
            line += L" -Project " + quote(fs::absolute(root));
        if (!sdk.empty())
            line += L" -Sdk " + quote(fs::absolute(sdk));
        if (!sdk.empty() && action != "new" && action != "doctor")
            line += L" -RememberSdk";
        if (action == "new")
            line += L" -Template " + File(kind).wstring();
        if (action == "test")
            line += L" -SelfTest";
        job.h = CreateJobObjectW(nullptr, nullptr);
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
        limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        check(job.h &&
                  SetInformationJobObject(job.h, JobObjectExtendedLimitInformation, &limits, sizeof limits),
              "Cannot create build job");
        log = uniquePath(fs::temp_directory_path());
        log.replace_extension(".log");
        SECURITY_ATTRIBUTES security{sizeof(SECURITY_ATTRIBUTES), nullptr, TRUE};
        Handle output, input;
        output.h = CreateFileW(log.c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, &security,
                               CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
        input.h = CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &security,
                              OPEN_EXISTING, 0, nullptr);
        check(output.h != INVALID_HANDLE_VALUE && input.h != INVALID_HANDLE_VALUE, "Cannot create build log");
        STARTUPINFOW start{};
        start.cb = sizeof start;
        start.dwFlags = STARTF_USESTDHANDLES;
        start.hStdOutput = start.hStdError = output.h;
        start.hStdInput = input.h;
        PROCESS_INFORMATION info{};
        check(CreateProcessW(ps.c_str(), line.data(), nullptr, nullptr, TRUE,
                             CREATE_SUSPENDED | CREATE_NO_WINDOW, nullptr, kit.c_str(), &start, &info) != 0,
              "Cannot start PowerShell");
        Handle thread;
        thread.h = info.hThread;
        process.h = info.hProcess;
        if (!AssignProcessToJobObject(job.h, process.h) || ResumeThread(thread.h) == DWORD(-1)) {
            TerminateProcess(process.h, 1);
            throw std::runtime_error("Cannot supervise tool process");
        }
    }
    bool done() const { return WaitForSingleObject(process.h, 0) == WAIT_OBJECT_0; }
    void cancel() {
        if (!done()) {
            TerminateJobObject(job.h, 1223);
            WaitForSingleObject(process.h, 2000);
        }
    }
    bool success() const {
        DWORD code = 1;
        return done() && GetExitCodeProcess(process.h, &code) && code == 0;
    }
    string tail() const {
        std::ifstream in(log, std::ios::binary | std::ios::ate);
        if (!in)
            return {};
        auto end = static_cast<std::streamoff>(in.tellg());
        in.seekg(end > 6000 ? end - 6000 : 0);
        string out;
        for (string line; std::getline(in, line);) {
            if (line.ends_with('\r'))
                line.pop_back();
            if (!line.empty())
                out += line + "\n";
        }
        return out;
    }
};
} // namespace project
