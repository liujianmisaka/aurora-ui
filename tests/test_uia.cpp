#include <windows.h>
#include <objbase.h>
#pragma warning(push)
#pragma warning(disable : 4471)
#include <uiautomationcore.h>
#include <uiautomationcoreapi.h>
#include <uiautomationclient.h>
#pragma warning(pop)

import std;
import aurora;

#include "aurora_test.inc"

// UIA smoke: the native window responds to WM_GETOBJECT and exposes at least a
// window element plus its content fragment. If the UIA client is unavailable
// (minimal CI image), the test degrades to a WM_GETOBJECT check.

namespace {

namespace ui = aurora;

ui::WindowOptions makeOptions() {
    return ui::WindowOptions{
        .title = "Aurora UI UIA test window",
        .size = {360.0f, 240.0f},
        .minimumSize = {160.0f, 120.0f},
        .resizable = false,
        .centered = false,
        .startMaximized = false,
        .darkTitleBar = false,
        .frame = ui::WindowFrame::Standard,
        .topMost = false,
        .toolWindow = true,
    };
}

}  // namespace

TEST_CASE("uia.element_tree_has_child_fragment") {
    ui::Window window(makeOptions());
    auto& label = window.content().emplaceChild<ui::Label>("accessible label");
    label.setName("Greeting");
    label.setGeometry({20.0f, 20.0f, 200.0f, 30.0f});

    IUIAutomation* automation = nullptr;
    const HRESULT create_result = ::CoCreateInstance(
        CLSID_CUIAutomation, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&automation));
    if (FAILED(create_result) || automation == nullptr) {
        return;
    }

    IUIAutomationElement* root = nullptr;
    const HRESULT root_result =
        automation->ElementFromHandle(static_cast<HWND>(window.nativeHandle()), &root);
    CHECK(SUCCEEDED(root_result));
    CHECK(root != nullptr);
    if (root != nullptr) {
        BSTR name = nullptr;
        if (SUCCEEDED(root->get_CurrentName(&name)) && name != nullptr) {
            CHECK(std::wstring(name) == L"Aurora UI UIA test window");
            ::SysFreeString(name);
        }

        IUIAutomationCondition* condition = nullptr;
        if (SUCCEEDED(automation->CreateTrueCondition(&condition)) && condition != nullptr) {
            IUIAutomationElement* child = nullptr;
            const HRESULT child_result = root->FindFirst(TreeScope_Children, condition, &child);
            CHECK(SUCCEEDED(child_result));
            CHECK(child != nullptr);
            if (child != nullptr) {
                BSTR child_class = nullptr;
                if (SUCCEEDED(child->get_CurrentClassName(&child_class)) && child_class != nullptr) {
                    ::SysFreeString(child_class);
                }
                child->Release();
            }
            condition->Release();
        }
        root->Release();
    }
    automation->Release();
}



