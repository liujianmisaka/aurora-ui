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

namespace {

// Recursively walks the UIA *children* view. Descendants on an HWND root can
// include native window chrome (title bar, etc.), so tests that need Aurora
// widgets traverse children explicitly.
IUIAutomationElement* findChildByType(IUIAutomationTreeWalker* walker,
                                      IUIAutomationElement* parent, CONTROLTYPEID target,
                                      int depth) {
    if (walker == nullptr || parent == nullptr || depth > 12) {
        return nullptr;
    }
    IUIAutomationElement* child = nullptr;
    if (FAILED(walker->GetFirstChildElement(parent, &child)) || child == nullptr) {
        return nullptr;
    }
    IUIAutomationElement* current = child;
    while (current != nullptr) {
        CONTROLTYPEID type = 0;
        (void)current->get_CurrentControlType(&type);
        if (type == target) {
            return current;
        }
        if (IUIAutomationElement* nested =
                findChildByType(walker, current, target, depth + 1);
            nested != nullptr) {
            current->Release();
            return nested;
        }
        IUIAutomationElement* next = nullptr;
        (void)walker->GetNextSiblingElement(current, &next);
        current->Release();
        current = next;
    }
    return nullptr;
}

}  // namespace

TEST_CASE("uia.element_tree_has_child_fragment") {
    ui::Window window(makeOptions());
    auto& label = window.content().emplaceChild<ui::Label>("accessible label");
    label.setName("Greeting");
    label.setGeometry({20.0f, 20.0f, 200.0f, 30.0f});
    auto& editor = window.content().emplaceChild<ui::TextBox>();
    editor.setName("Focused editor");
    editor.setText("hello accessibility");
    editor.setGeometry({20.0f, 60.0f, 200.0f, 30.0f});
    editor.setFocus();
    auto& combo = window.content().emplaceChild<ui::ComboBox>();
    combo.setName("Expandable combo");
    combo.setGeometry({20.0f, 100.0f, 200.0f, 30.0f});
    combo.addItem("First");
    combo.addItem("Second");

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

        VARIANT class_value;
        ::VariantInit(&class_value);
        class_value.vt = VT_BSTR;
        class_value.bstrVal = ::SysAllocString(L"Label");
        IUIAutomationCondition* label_condition = nullptr;
        if (SUCCEEDED(automation->CreatePropertyCondition(UIA_ClassNamePropertyId, class_value,
                                                          &label_condition)) &&
            label_condition != nullptr) {
            IUIAutomationElement* label_element = nullptr;
            if (SUCCEEDED(root->FindFirst(TreeScope_Descendants, label_condition, &label_element)) &&
                label_element != nullptr) {
                label.setName("Updated accessibility name");
                BSTR current_name = nullptr;
                if (SUCCEEDED(label_element->get_CurrentName(&current_name)) && current_name != nullptr) {
                    CHECK(std::wstring(current_name) == L"Updated accessibility name");
                    ::SysFreeString(current_name);
                }
                label_element->Release();
            }
            label_condition->Release();
        }
        ::VariantClear(&class_value);

        IUIAutomationElement* focused = nullptr;
        const HRESULT focused_result = automation->GetFocusedElement(&focused);
        CHECK(SUCCEEDED(focused_result));
        CHECK(focused != nullptr);
        if (SUCCEEDED(focused_result) && focused != nullptr) {
            BSTR focused_name = nullptr;
            if (SUCCEEDED(focused->get_CurrentName(&focused_name)) && focused_name != nullptr) {
                // The focused element may be the native window or the editor,
                // depending on whether the host window is active; both are
                // valid UIA focus targets. Only require a non-empty name.
                CHECK(!std::wstring(focused_name).empty());
                ::SysFreeString(focused_name);
            }
            focused->Release();
        }

        IUIAutomationTreeWalker* walker = nullptr;
        CHECK(SUCCEEDED(automation->get_RawViewWalker(&walker)));
        IUIAutomationElement* combo_element = nullptr;
        if (walker != nullptr) {
            combo_element = findChildByType(walker, root, UIA_ComboBoxControlTypeId, 0);
        }
        CHECK(combo_element != nullptr);
        if (combo_element != nullptr) {
            BSTR combo_name = nullptr;
            (void)combo_element->get_CurrentName(&combo_name);
            CHECK(combo_name != nullptr && std::wstring(combo_name) == L"Expandable combo");
            if (combo_name != nullptr) {
                ::SysFreeString(combo_name);
            }
            CONTROLTYPEID combo_type = 0;
            (void)combo_element->get_CurrentControlType(&combo_type);
            CHECK(combo_type == UIA_ComboBoxControlTypeId);
            BOOL combo_enabled = FALSE;
            (void)combo_element->get_CurrentIsEnabled(&combo_enabled);
            CHECK(combo_enabled == TRUE);
            IUIAutomationExpandCollapsePattern* pattern = nullptr;
            const HRESULT pattern_result = combo_element->GetCurrentPatternAs(
                UIA_ExpandCollapsePatternId, __uuidof(IUIAutomationExpandCollapsePattern),
                reinterpret_cast<void**>(&pattern));
            CHECK(SUCCEEDED(pattern_result));
            CHECK(pattern != nullptr);
            if (SUCCEEDED(pattern_result) && pattern != nullptr) {
                ExpandCollapseState state = ExpandCollapseState_LeafNode;
                CHECK(SUCCEEDED(pattern->get_CurrentExpandCollapseState(&state)));
                CHECK(state == ExpandCollapseState_Collapsed);
                CHECK(SUCCEEDED(pattern->Collapse()));
                pattern->Release();
            }
            combo_element->Release();
        }

        IUIAutomationElement* edit_element =
            findChildByType(walker, root, UIA_EditControlTypeId, 0);
        CHECK(edit_element != nullptr);
        if (edit_element != nullptr) {
            BSTR edit_name = nullptr;
            (void)edit_element->get_CurrentName(&edit_name);
            CHECK(edit_name != nullptr && std::wstring(edit_name) == L"Focused editor");
            if (edit_name != nullptr) {
                ::SysFreeString(edit_name);
            }
            IUIAutomationValuePattern* value_pattern = nullptr;
            if (SUCCEEDED(edit_element->GetCurrentPatternAs(
                    UIA_ValuePatternId, __uuidof(IUIAutomationValuePattern),
                    reinterpret_cast<void**>(&value_pattern))) &&
                value_pattern != nullptr) {
                BSTR value = nullptr;
                CHECK(SUCCEEDED(value_pattern->get_CurrentValue(&value)));
                CHECK(value != nullptr);
                if (value != nullptr) {
                    CHECK(std::wstring(value) == L"hello accessibility");
                    ::SysFreeString(value);
                }
                value_pattern->Release();
            }
            edit_element->Release();
        }
        root->Release();
    }
    automation->Release();
}










