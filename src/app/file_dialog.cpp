// Aurora UI: Win32 common file dialog wrappers.
module;

#include <windows.h>
#include <commdlg.h>

module aurora.ui;

import std;
import :internal;

namespace aurora::detail {

namespace {

std::wstring buildFilter(const std::vector<FileDialogFilter>& filters) {
    if (filters.empty()) {
        return L"All files (*.*)\0*.*\0\0";
    }
    std::wstring result;
    for (const FileDialogFilter& filter : filters) {
        result += utf8ToWide(filter.label);
        result.push_back(L'\0');
        result += utf8ToWide(filter.pattern);
        result.push_back(L'\0');
    }
    result.push_back(L'\0');
    return result;
}

std::optional<std::string> runDialog(Window* owner, const FileDialogOptions& options, bool save) {
    std::array<wchar_t, 32768> path{};
    const std::wstring title = utf8ToWide(options.title);
    const std::wstring filter = buildFilter(options.filters);
    const std::wstring extension = utf8ToWide(options.default_extension);

    OPENFILENAMEW dialog{};
    dialog.lStructSize = sizeof(dialog);
    dialog.hwndOwner = owner != nullptr ? static_cast<HWND>(owner->nativeHandle()) : nullptr;
    dialog.lpstrFile = path.data();
    dialog.nMaxFile = static_cast<DWORD>(path.size());
    dialog.lpstrFilter = filter.c_str();
    dialog.nFilterIndex = 1;
    dialog.lpstrTitle = title.empty() ? nullptr : title.c_str();
    dialog.lpstrDefExt = extension.empty() ? nullptr : extension.c_str();
    dialog.Flags = OFN_EXPLORER | OFN_NOCHANGEDIR | OFN_PATHMUSTEXIST;
    if (save) {
        dialog.Flags |= OFN_OVERWRITEPROMPT;
    } else {
        dialog.Flags |= OFN_FILEMUSTEXIST;
    }

    const BOOL selected = save ? ::GetSaveFileNameW(&dialog) : ::GetOpenFileNameW(&dialog);
    if (selected == FALSE) {
        return std::nullopt;
    }
    return wideToUtf8(path.data());
}

}  // namespace

}  // namespace aurora::detail

namespace aurora {

std::optional<std::string> FileDialog::open(Window* owner, FileDialogOptions options) {
    if (options.title.empty()) {
        options.title = "Open file";
    }
    return detail::runDialog(owner, options, false);
}

std::optional<std::string> FileDialog::save(Window* owner, FileDialogOptions options) {
    if (options.title.empty()) {
        options.title = "Save file";
    }
    return detail::runDialog(owner, options, true);
}

}  // namespace aurora
