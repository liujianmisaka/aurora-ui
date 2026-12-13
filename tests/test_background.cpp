#include <windows.h>
#include <dwmapi.h>
#include <cstdio>

import std;
import aurora;

#include "aurora_test.inc"

namespace {
namespace ui = aurora;

HWND handle(ui::Window& window) {
    return static_cast<HWND>(window.nativeHandle());
}

bool backgroundStyle(HWND hwnd) {
    const auto ex = ::GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
    return (ex & WS_EX_NOACTIVATE) && (ex & WS_EX_TOOLWINDOW) && !(ex & (WS_EX_TOPMOST | WS_EX_APPWINDOW));
}
}  // namespace

TEST_CASE("window.background.activation_input_and_modal_owner") {
    wchar_t mode[32]{};
    REQUIRE(::GetEnvironmentVariableW(L"AURORA_TEST_WINDOW_MODE", mode, 32) > 0);
    const HWND active = ::GetActiveWindow();
    const HWND focus = ::GetFocus();
    const HWND capture = ::GetCapture();
    int activations = 0;
    auto onActivation = [&] { ++activations; };
    ui::Window owner({.size = {320, 180}, .startMaximized = true, .topMost = true});
    HWND hwnd = handle(owner);
    if (std::wstring_view(mode) == L"interactive") {
        const auto ex = ::GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
        CHECK(ex & WS_EX_APPWINDOW);
        CHECK(ex & WS_EX_TOPMOST);
        CHECK(!(ex & WS_EX_NOACTIVATE));
        return;
    }
    owner.activated.connect(onActivation);
    REQUIRE(backgroundStyle(hwnd));
    auto undisturbed = [&] {
        CHECK_EQ(activations, 0);
        CHECK(::GetActiveWindow() == active);
        CHECK(::GetFocus() == focus);
        CHECK(::GetCapture() == capture);
        DWORD process = 0;
        ::GetWindowThreadProcessId(::GetForegroundWindow(), &process);
        CHECK(process != ::GetCurrentProcessId());
    };

    auto& button = owner.content().emplaceChild<ui::Button>("Press");
    button.setGeometry({10, 10, 100, 30});
    int clicks = 0;
    button.clicked.connect([&] { ++clicks; });
    owner.dispatchMousePress({25, 20});
    CHECK(button.isPressed());
    CHECK(button.hasFocus());
    undisturbed();
    owner.dispatchMouseRelease({25, 20});
    CHECK_EQ(clicks, 1);
    CHECK(!owner.isVisible());
    owner.show();
    CHECK(owner.isVisible());
    owner.dispatchMousePress({25, 20});
    owner.dispatchMouseRelease({260, 100});
    CHECK(!button.isPressed());
    CHECK_EQ(clicks, 1);
    CHECK(!::IsZoomed(hwnd));
    DWORD cloak = 0;
    if (SUCCEEDED(::DwmGetWindowAttribute(hwnd, DWMWA_CLOAKED, &cloak, sizeof(cloak)))) {
        CHECK((cloak & DWM_CLOAKED_APP) != 0);
    }
    CHECK(::SendMessageW(hwnd, WM_MOUSEACTIVATE, reinterpret_cast<WPARAM>(hwnd),
                         MAKELPARAM(HTCLIENT, WM_LBUTTONDOWN)) == MA_NOACTIVATEANDEAT);
    CHECK(backgroundStyle(hwnd));
    undisturbed();

    ui::Window popup({.frame = ui::WindowFrame::Borderless, .topMost = true});
    popup.activated.connect(onActivation);
    REQUIRE(backgroundStyle(handle(popup)));
    popup.show();
    CHECK(popup.isVisible());
    CHECK(backgroundStyle(handle(popup)));
    undisturbed();
    popup.hide();

    ui::Dialog dialog("Background", {220, 120});
    dialog.activated.connect(onActivation);
    REQUIRE(backgroundStyle(handle(dialog)));
    ui::Timer close;
    close.setSingleShot(true);
    close.timeout.connect([&] {
        CHECK(dialog.isModal() && dialog.isVisible());
        CHECK(!::IsWindowEnabled(hwnd));
        undisturbed();
        dialog.accept();
    });
    close.start(std::chrono::milliseconds{10});
    CHECK(dialog.exec(&owner) == ui::DialogResult::Accepted);
    CHECK(::IsWindowEnabled(hwnd));
    undisturbed();
}
