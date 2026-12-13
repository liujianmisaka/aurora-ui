// IUIAutomationElement::SetFocus can activate the top-level HWND before it
// calls our fragment provider. Veto just that native step on the test thread.
#pragma once

namespace aurora_test {
inline LRESULT CALLBACK preventTestActivation(int code, WPARAM wparam, LPARAM lparam) {
    if ((code == HCBT_ACTIVATE || code == HCBT_SETFOCUS) &&
        (::GetWindowLongPtrW(reinterpret_cast<HWND>(wparam), GWL_EXSTYLE) & WS_EX_NOACTIVATE)) {
        return 1;
    }
    return ::CallNextHookEx(nullptr, code, wparam, lparam);
}

inline HRESULT focusElement(IUIAutomationElement* element) {
    if (!backgroundWindows()) return element->SetFocus();
    const auto active = ::GetActiveWindow();
    const auto focus = ::GetFocus();
    struct Guard {
        HHOOK hook = ::SetWindowsHookExW(WH_CBT, preventTestActivation, nullptr, ::GetCurrentThreadId());
        ~Guard() { if (hook) ::UnhookWindowsHookEx(hook); }
    } guard;
    if (!guard.hook) return HRESULT_FROM_WIN32(::GetLastError());
    const HRESULT result = element->SetFocus();
    return ::GetActiveWindow() == active && ::GetFocus() == focus ? result : E_UNEXPECTED;
}
}  // namespace aurora_test
