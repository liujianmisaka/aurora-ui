// Aurora UI: deployment dependency inspection.
module;

#include <windows.h>

module aurora.ui;

import std;
import :internal;

namespace aurora {

namespace {

bool libraryPresent(const wchar_t* name) {
    HMODULE module = ::LoadLibraryW(name);
    if (module == nullptr) {
        return false;
    }
    ::FreeLibrary(module);
    return true;
}

}  // namespace

DeploymentReport Deployment::inspect() {
    DeploymentReport report;
    const auto add = [&report](std::string name, bool required, const wchar_t* library,
                               std::string detail) {
        const bool present = libraryPresent(library);
        report.checks.push_back(
            {std::move(name), required, present, present ? std::move(detail) : "not loadable"});
    };
    add("WinHTTP", true, L"winhttp.dll", "system component");
    add("Direct2D", true, L"d2d1.dll", "system component");
    add("DirectWrite", true, L"dwrite.dll", "system component");
    add("D3D11", true, L"d3d11.dll", "system component");
    add("Winsqlite3", true, L"winsqlite3.dll", "Windows 10+ system component");
    add("MCIWnd", true, L"msvfw32.dll", "multimedia component");
    add("WebView2Loader", false, L"WebView2Loader.dll",
        "optional; required only for aurora:webview");
    return report;
}

std::vector<std::string> Deployment::missingRequiredDependencies() {
    std::vector<std::string> missing;
    for (const DeploymentCheck& check : inspect().checks) {
        if (check.required && !check.present) {
            missing.push_back(check.name);
        }
    }
    return missing;
}

}  // namespace aurora
