#include "../tools/test_windows.inc"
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

#include "../tools/uia_test_focus.inc"

#include "aurora_test.inc"

// UIA smoke: the native window responds to WM_GETOBJECT and exposes at least a
// window element plus its content fragment. If the UIA client is unavailable
// (minimal CI image), the test must report an explicit skip.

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
        SKIP_TEST("UI Automation unavailable");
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

        if (aurora_test::backgroundWindows()) {
            // A desktop-wide query could return another application's editor.
            CHECK(window.focusWidget() == &editor);
            CHECK(editor.hasFocus());
            CHECK(::GetFocus() != window.nativeHandle());
        } else {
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











TEST_CASE("uia.scroll_view_pattern") {
    ui::Window window(makeOptions());
    auto& scroller = window.content().emplaceChild<ui::ScrollView>();
    scroller.setName("Scroller");
    scroller.setGeometry({20.0f, 20.0f, 200.0f, 100.0f});
    struct BigWidget final : ui::Widget {
        BigWidget() : Widget("BigWidget") {}
        [[nodiscard]] ui::Size sizeHint() const override { return {400.0f, 400.0f}; }
    };
    scroller.setContent(std::make_unique<BigWidget>());
    CHECK(scroller.content() != nullptr);
    CHECK_NEAR(scroller.rect().height, 100.0f, 0.1f);
    CHECK(scroller.content() != nullptr && scroller.content()->sizeHint().height > 300.0f);

    IUIAutomation* automation = nullptr;
    if (FAILED(::CoCreateInstance(CLSID_CUIAutomation, nullptr, CLSCTX_INPROC_SERVER,
                                  IID_PPV_ARGS(&automation))) ||
        automation == nullptr) {
        SKIP_TEST("UI Automation unavailable");
    }
    IUIAutomationElement* root = nullptr;
    REQUIRE(SUCCEEDED(automation->ElementFromHandle(static_cast<HWND>(window.nativeHandle()), &root)));
    REQUIRE(root != nullptr);
    {
        IUIAutomationTreeWalker* walker = nullptr;
        (void)automation->get_RawViewWalker(&walker);
        IUIAutomationElement* element =
            walker != nullptr ? findChildByType(walker, root, UIA_PaneControlTypeId, 0) : nullptr;
        CHECK(element != nullptr);
        if (element != nullptr) {
            IUIAutomationScrollPattern* pattern = nullptr;
            const HRESULT result = element->GetCurrentPatternAs(
                UIA_ScrollPatternId, __uuidof(IUIAutomationScrollPattern),
                reinterpret_cast<void**>(&pattern));
            CHECK(SUCCEEDED(result));
            CHECK(pattern != nullptr);
            if (SUCCEEDED(result) && pattern != nullptr) {
                BOOL vertical = FALSE;
                CHECK(SUCCEEDED(pattern->get_CurrentVerticallyScrollable(&vertical)));
                CHECK(vertical == TRUE);
                CHECK(SUCCEEDED(pattern->Scroll(ScrollAmount_NoAmount,
                                                ScrollAmount_SmallIncrement)));
                CHECK(scroller.scrollOffset().y > 0.0f);
                CHECK(SUCCEEDED(pattern->SetScrollPercent(-1.0, 50.0)));
                CHECK(scroller.scrollOffset().y > 0.0f);
                pattern->Release();
            }
            element->Release();
        }
        if (walker != nullptr) {
            walker->Release();
        }
        root->Release();
    }
    automation->Release();
}




TEST_CASE("uia.list_box_selection_pattern") {
    ui::Window window(makeOptions());
    auto& list = window.content().emplaceChild<ui::ListBox>();
    list.setName("Accessible list");
    list.setGeometry({20.0f, 20.0f, 200.0f, 120.0f});
    list.addItem("Alpha");
    list.addItem("Beta");
    list.setCurrentIndex(0);

    IUIAutomation* automation = nullptr;
    if (FAILED(::CoCreateInstance(CLSID_CUIAutomation, nullptr, CLSCTX_INPROC_SERVER,
                                  IID_PPV_ARGS(&automation))) ||
        automation == nullptr) {
        SKIP_TEST("UI Automation unavailable");
    }
    IUIAutomationElement* root = nullptr;
    REQUIRE(SUCCEEDED(automation->ElementFromHandle(static_cast<HWND>(window.nativeHandle()), &root)));
    REQUIRE(root != nullptr);
    {
        VARIANT name_value;
        ::VariantInit(&name_value);
        name_value.vt = VT_BSTR;
        name_value.bstrVal = ::SysAllocString(L"Accessible list");
        IUIAutomationCondition* condition = nullptr;
        (void)automation->CreatePropertyCondition(UIA_NamePropertyId, name_value, &condition);
        IUIAutomationElement* element = nullptr;
        if (condition != nullptr) {
            (void)root->FindFirst(TreeScope_Descendants, condition, &element);
            condition->Release();
        }
        ::VariantClear(&name_value);
        CHECK(element != nullptr);
        if (element != nullptr) {
            IUIAutomationSelectionPattern* pattern = nullptr;
            const HRESULT result = element->GetCurrentPatternAs(
                UIA_SelectionPatternId, __uuidof(IUIAutomationSelectionPattern),
                reinterpret_cast<void**>(&pattern));
            CHECK(SUCCEEDED(result));
            CHECK(pattern != nullptr);
            if (SUCCEEDED(result) && pattern != nullptr) {
                BOOL multiple = TRUE;
                CHECK(SUCCEEDED(pattern->get_CurrentCanSelectMultiple(&multiple)));
                CHECK(multiple == FALSE);
                IUIAutomationElementArray* selection = nullptr;
                CHECK(SUCCEEDED(pattern->GetCurrentSelection(&selection)));
                CHECK(selection != nullptr);
                if (selection != nullptr) {
                    int length = 0;
                    CHECK(SUCCEEDED(selection->get_Length(&length)));
                    CHECK_EQ(length, 1);
                    IUIAutomationElement* item = nullptr;
                    if (length == 1) {
                        CHECK(SUCCEEDED(selection->GetElement(0, &item)));
                    }
                    if (item != nullptr) {
                        BSTR item_name = nullptr;
                        (void)item->get_CurrentName(&item_name);
                        CHECK(item_name != nullptr && std::wstring(item_name) == L"Alpha");
                        if (item_name != nullptr) {
                            ::SysFreeString(item_name);
                        }
                        item->Release();
                    }
                    selection->Release();
                }
                pattern->Release();
            }
            element->Release();
        }
        root->Release();
    }
    automation->Release();
}


namespace {

IUIAutomationElement* findByName(IUIAutomation* automation, IUIAutomationElement* root,
                                 const wchar_t* name) {
    if (automation == nullptr || root == nullptr || name == nullptr) {
        return nullptr;
    }
    VARIANT value;
    ::VariantInit(&value);
    value.vt = VT_BSTR;
    value.bstrVal = ::SysAllocString(name);
    IUIAutomationCondition* condition = nullptr;
    (void)automation->CreatePropertyCondition(UIA_NamePropertyId, value, &condition);
    IUIAutomationElement* element = nullptr;
    if (condition != nullptr) {
        (void)root->FindFirst(TreeScope_Descendants, condition, &element);
        condition->Release();
    }
    ::VariantClear(&value);
    return element;
}

}  // namespace

TEST_CASE("uia.table_view_selection_pattern") {
    ui::Window window(makeOptions());
    auto& table = window.content().emplaceChild<ui::TableView>();
    table.setName("Accessible table");
    table.setGeometry({20.0f, 20.0f, 320.0f, 180.0f});
    class UiaTableModel final : public ui::TableModel {
    public:
        [[nodiscard]] int rowCount() const override { return 3; }
        [[nodiscard]] int columnCount() const override { return 2; }
        [[nodiscard]] std::string cellText(int row, int column) const override {
            return std::to_string(row) + ":" + std::to_string(column);
        }
        [[nodiscard]] std::string headerText(int column) const override {
            return column == 0 ? "Name" : "Value";
        }
    };
    auto model = std::make_shared<UiaTableModel>();
    table.setModel(model);
    table.setCurrentRow(1);

    IUIAutomation* automation = nullptr;
    if (FAILED(::CoCreateInstance(CLSID_CUIAutomation, nullptr, CLSCTX_INPROC_SERVER,
                                  IID_PPV_ARGS(&automation))) ||
        automation == nullptr) {
        SKIP_TEST("UI Automation unavailable");
    }
    IUIAutomationElement* root = nullptr;
    REQUIRE(SUCCEEDED(automation->ElementFromHandle(static_cast<HWND>(window.nativeHandle()), &root)));
    REQUIRE(root != nullptr);
    {
        IUIAutomationElement* element = findByName(automation, root, L"Accessible table");
        CHECK(element != nullptr);
        if (element != nullptr) {
            IUIAutomationSelectionPattern* pattern = nullptr;
            if (SUCCEEDED(element->GetCurrentPatternAs(
                    UIA_SelectionPatternId, __uuidof(IUIAutomationSelectionPattern),
                    reinterpret_cast<void**>(&pattern))) &&
                pattern != nullptr) {
                IUIAutomationElementArray* selection = nullptr;
                CHECK(SUCCEEDED(pattern->GetCurrentSelection(&selection)));
                CHECK(selection != nullptr);
                if (selection != nullptr) {
                    int length = 0;
                    CHECK(SUCCEEDED(selection->get_Length(&length)));
                    CHECK_EQ(length, 1);
                    IUIAutomationElement* item = nullptr;
                    if (length == 1) {
                        CHECK(SUCCEEDED(selection->GetElement(0, &item)));
                    }
                    if (item != nullptr) {
                        BSTR name = nullptr;
                        (void)item->get_CurrentName(&name);
                        CHECK(name != nullptr && std::wstring(name) == L"1:0");
                        if (name != nullptr) {
                            ::SysFreeString(name);
                        }
                        item->Release();
                    }
                    selection->Release();
                }
                pattern->Release();
            }
            element->Release();
        }
        root->Release();
    }
    automation->Release();
}

TEST_CASE("uia.property_toast_dock_types") {
    ui::Window window(makeOptions());
    auto& grid = window.content().emplaceChild<ui::PropertyGrid>();
    grid.setName("Accessible property grid");
    grid.setGeometry({10.0f, 10.0f, 200.0f, 120.0f});
    grid.setProperties({{"General", "Name", "Aurora", "name"}});
    auto& toast = window.content().emplaceChild<ui::Toast>("Saved");
    toast.setName("Accessible toast");
    toast.setGeometry({10.0f, 140.0f, 200.0f, 60.0f});
    toast.present();
    auto& docks = window.content().emplaceChild<ui::DockContainer>();
    docks.setName("Accessible docks");
    docks.setGeometry({220.0f, 10.0f, 120.0f, 180.0f});

    IUIAutomation* automation = nullptr;
    if (FAILED(::CoCreateInstance(CLSID_CUIAutomation, nullptr, CLSCTX_INPROC_SERVER,
                                  IID_PPV_ARGS(&automation))) ||
        automation == nullptr) {
        SKIP_TEST("UI Automation unavailable");
    }
    IUIAutomationElement* root = nullptr;
    REQUIRE(SUCCEEDED(automation->ElementFromHandle(static_cast<HWND>(window.nativeHandle()), &root)));
    REQUIRE(root != nullptr);
    {
        const auto check_type = [&](const wchar_t* name, CONTROLTYPEID expected) {
            IUIAutomationElement* element = findByName(automation, root, name);
            CHECK(element != nullptr);
            if (element != nullptr) {
                CONTROLTYPEID type = 0;
                CHECK(SUCCEEDED(element->get_CurrentControlType(&type)));
                CHECK_EQ(type, expected);
                element->Release();
            }
        };
        check_type(L"Accessible property grid", UIA_TableControlTypeId);
        check_type(L"Accessible toast", UIA_TextControlTypeId);
        check_type(L"Accessible docks", UIA_PaneControlTypeId);
        root->Release();
    }
    automation->Release();
}

TEST_CASE("uia.tree_view_selection_and_expand") {
    ui::Window window(makeOptions());
    auto& tree = window.content().emplaceChild<ui::TreeView>();
    tree.setName("Accessible tree");
    tree.setCheckable(true);
    tree.setGeometry({20.0f, 20.0f, 320.0f, 220.0f});
    tree.root().setExpanded(true);
    ui::TreeNode& child = tree.root().addChild("child");
    tree.setCurrentNode(&child);

    IUIAutomation* automation = nullptr;
    if (FAILED(::CoCreateInstance(CLSID_CUIAutomation, nullptr, CLSCTX_INPROC_SERVER,
                                  IID_PPV_ARGS(&automation))) ||
        automation == nullptr) {
        SKIP_TEST("UI Automation unavailable");
    }
    IUIAutomationElement* root = nullptr;
    REQUIRE(SUCCEEDED(automation->ElementFromHandle(static_cast<HWND>(window.nativeHandle()), &root)));
    REQUIRE(root != nullptr);
    {
        IUIAutomationElement* element = findByName(automation, root, L"Accessible tree");
        CHECK(element != nullptr);
        if (element != nullptr) {
            IUIAutomationSelectionPattern* selection_pattern = nullptr;
            if (SUCCEEDED(element->GetCurrentPatternAs(
                    UIA_SelectionPatternId, __uuidof(IUIAutomationSelectionPattern),
                    reinterpret_cast<void**>(&selection_pattern))) &&
                selection_pattern != nullptr) {
                IUIAutomationElementArray* selection = nullptr;
                CHECK(SUCCEEDED(selection_pattern->GetCurrentSelection(&selection)));
                CHECK(selection != nullptr);
                if (selection != nullptr) {
                    int length = 0;
                    CHECK(SUCCEEDED(selection->get_Length(&length)));
                    CHECK_EQ(length, 1);
                    IUIAutomationElement* item = nullptr;
                    if (length == 1) {
                        CHECK(SUCCEEDED(selection->GetElement(0, &item)));
                    }
                    if (item != nullptr) {
                        BSTR name = nullptr;
                        (void)item->get_CurrentName(&name);
                        CHECK(name != nullptr && std::wstring(name) == L"child");
                        if (name != nullptr) {
                            ::SysFreeString(name);
                        }
                        item->Release();
                    }
                    selection->Release();
                }
                selection_pattern->Release();
            }
            IUIAutomationCondition* condition = nullptr;
            if (SUCCEEDED(automation->CreateTrueCondition(&condition)) && condition != nullptr) {
                IUIAutomationElement* root_item = nullptr;
                (void)element->FindFirst(TreeScope_Children, condition, &root_item);
                condition->Release();
                if (root_item != nullptr) {
                    IUIAutomationTogglePattern* toggle = nullptr;
                    CHECK(SUCCEEDED(root_item->GetCurrentPatternAs(UIA_TogglePatternId,
                        __uuidof(IUIAutomationTogglePattern), reinterpret_cast<void**>(&toggle))));
                    if (toggle) {
                        CHECK(SUCCEEDED(toggle->Toggle()));
                        ToggleState checked = ToggleState_Off;
                        CHECK(SUCCEEDED(toggle->get_CurrentToggleState(&checked)));
                        CHECK(checked == ToggleState_On);
                        CHECK(child.checkState() == ui::TreeCheckState::Checked);
                        toggle->Release();
                    }
                    IUIAutomationExpandCollapsePattern* expand = nullptr;
                    if (SUCCEEDED(root_item->GetCurrentPatternAs(
                            UIA_ExpandCollapsePatternId,
                            __uuidof(IUIAutomationExpandCollapsePattern),
                            reinterpret_cast<void**>(&expand))) &&
                        expand != nullptr) {
                        ExpandCollapseState state = ExpandCollapseState_LeafNode;
                        CHECK(SUCCEEDED(expand->get_CurrentExpandCollapseState(&state)));
                        CHECK(state == ExpandCollapseState_Expanded);
                        expand->Release();
                    }
                    root_item->Release();
                }
            }
            element->Release();
        }
        root->Release();
    }
    automation->Release();
}



TEST_CASE("uia.table_and_grid_pattern") {
    ui::Window window(makeOptions());
    auto& table = window.content().emplaceChild<ui::TableView>();
    table.setName("Grid table");
    table.setGeometry({20.0f, 20.0f, 320.0f, 180.0f});
    class GridModel final : public ui::TableModel {
    public:
        [[nodiscard]] int rowCount() const override { return 3; }
        [[nodiscard]] int columnCount() const override { return 2; }
        [[nodiscard]] std::string cellText(int row, int column) const override {
            return std::to_string(row) + ":" + std::to_string(column);
        }
        [[nodiscard]] std::string headerText(int column) const override {
            return column == 0 ? "Name" : "Value";
        }
    };
    table.setModel(std::make_shared<GridModel>());

    IUIAutomation* automation = nullptr;
    if (FAILED(::CoCreateInstance(CLSID_CUIAutomation, nullptr, CLSCTX_INPROC_SERVER,
                                  IID_PPV_ARGS(&automation))) ||
        automation == nullptr) {
        SKIP_TEST("UI Automation unavailable");
    }
    IUIAutomationElement* root = nullptr;
    REQUIRE(SUCCEEDED(automation->ElementFromHandle(static_cast<HWND>(window.nativeHandle()), &root)));
    REQUIRE(root != nullptr);
    {
        IUIAutomationElement* element = findByName(automation, root, L"Grid table");
        CHECK(element != nullptr);
        if (element != nullptr) {
            table.setMultiSelect(true);
            table.selectRow(0);
            table.selectRow(2, ui::Modifier::Control);
            IUIAutomationSelectionPattern* multi = nullptr;
            REQUIRE(SUCCEEDED(element->GetCurrentPatternAs(UIA_SelectionPatternId,
                __uuidof(IUIAutomationSelectionPattern), reinterpret_cast<void**>(&multi))) && multi);
            BOOL allowed = FALSE;
            CHECK(SUCCEEDED(multi->get_CurrentCanSelectMultiple(&allowed)) && allowed);
            IUIAutomationElementArray* rows_selected = nullptr;
            REQUIRE(SUCCEEDED(multi->GetCurrentSelection(&rows_selected)) && rows_selected);
            int row_count = 0;
            CHECK(SUCCEEDED(rows_selected->get_Length(&row_count)) && row_count == 2);
            rows_selected->Release();
            multi->Release();
            IUIAutomationTablePattern* table_pattern = nullptr;
            if (SUCCEEDED(element->GetCurrentPatternAs(
                    UIA_TablePatternId, __uuidof(IUIAutomationTablePattern),
                    reinterpret_cast<void**>(&table_pattern))) &&
                table_pattern != nullptr) {
                RowOrColumnMajor major = RowOrColumnMajor_RowMajor;
                CHECK(SUCCEEDED(table_pattern->get_CurrentRowOrColumnMajor(&major)));
                CHECK(major == RowOrColumnMajor_RowMajor);
                table_pattern->Release();
            }
            IUIAutomationGridPattern* grid_pattern = nullptr;
            if (SUCCEEDED(element->GetCurrentPatternAs(
                    UIA_GridPatternId, __uuidof(IUIAutomationGridPattern),
                    reinterpret_cast<void**>(&grid_pattern))) &&
                grid_pattern != nullptr) {
                int rows = 0;
                int columns = 0;
                CHECK(SUCCEEDED(grid_pattern->get_CurrentRowCount(&rows)));
                CHECK(SUCCEEDED(grid_pattern->get_CurrentColumnCount(&columns)));
                CHECK_EQ(rows, 3);
                CHECK_EQ(columns, 2);
                IUIAutomationElement* cell = nullptr;
                CHECK(SUCCEEDED(grid_pattern->GetItem(1, 0, &cell)));
                CHECK(cell != nullptr);
                if (cell != nullptr) {
                    BSTR name = nullptr;
                    (void)cell->get_CurrentName(&name);
                    CHECK(name != nullptr && std::wstring(name) == L"1:0");
                    if (name != nullptr) {
                        ::SysFreeString(name);
                    }
                    cell->Release();
                }
                grid_pattern->Release();
            }
            element->Release();
        }
        root->Release();
    }
    automation->Release();
}


TEST_CASE("uia.text_pattern_document_range") {
    ui::Window window(makeOptions());
    auto& box = window.content().emplaceChild<ui::TextBox>();
    box.setName("Text editor");
    box.setGeometry({20.0f, 20.0f, 260.0f, 34.0f});
    box.setText("hello");
    auto& area = window.content().emplaceChild<ui::TextArea>("line1\nline2");
    area.setName("Text area");
    area.setGeometry({20.0f, 70.0f, 260.0f, 100.0f});

    IUIAutomation* automation = nullptr;
    if (FAILED(::CoCreateInstance(CLSID_CUIAutomation, nullptr, CLSCTX_INPROC_SERVER,
                                  IID_PPV_ARGS(&automation))) ||
        automation == nullptr) {
        SKIP_TEST("UI Automation unavailable");
    }
    IUIAutomationElement* root = nullptr;
    REQUIRE(SUCCEEDED(automation->ElementFromHandle(static_cast<HWND>(window.nativeHandle()), &root)));
    REQUIRE(root != nullptr);
    {
        IUIAutomationElement* edit = findByName(automation, root, L"Text editor");
        CHECK(edit != nullptr);
        if (edit != nullptr) {
            IUIAutomationTextPattern* pattern = nullptr;
            if (SUCCEEDED(edit->GetCurrentPatternAs(
                    UIA_TextPatternId, __uuidof(IUIAutomationTextPattern),
                    reinterpret_cast<void**>(&pattern))) &&
                pattern != nullptr) {
                IUIAutomationTextRange* range = nullptr;
                CHECK(SUCCEEDED(pattern->get_DocumentRange(&range)));
                CHECK(range != nullptr);
                if (range != nullptr) {
                    BSTR text = nullptr;
                    CHECK(SUCCEEDED(range->GetText(-1, &text)));
                    CHECK(text != nullptr && std::wstring(text) == L"hello");
                    if (text != nullptr) {
                        ::SysFreeString(text);
                    }
                    range->Release();
                }
                pattern->Release();
            }
            edit->Release();
        }
        IUIAutomationElement* area_element = findByName(automation, root, L"Text area");
        CHECK(area_element != nullptr);
        if (area_element != nullptr) {
            IUIAutomationTextPattern* pattern = nullptr;
            if (SUCCEEDED(area_element->GetCurrentPatternAs(
                    UIA_TextPatternId, __uuidof(IUIAutomationTextPattern),
                    reinterpret_cast<void**>(&pattern))) &&
                pattern != nullptr) {
                IUIAutomationTextRange* range = nullptr;
                CHECK(SUCCEEDED(pattern->get_DocumentRange(&range)));
                CHECK(range != nullptr);
                if (range != nullptr) {
                    BSTR text = nullptr;
                    CHECK(SUCCEEDED(range->GetText(-1, &text)));
                    CHECK(text != nullptr && std::wstring(text) == L"line1\nline2");
                    if (text != nullptr) {
                        ::SysFreeString(text);
                    }
                    range->Release();
                }
                pattern->Release();
            }
            area_element->Release();
        }
        root->Release();
    }
    automation->Release();
}

TEST_CASE("uia.screen_reader_audit") {
    ui::Window window(makeOptions());
    auto& button = window.content().emplaceChild<ui::Button>("Run");
    button.setName("Audit button");
    button.setGeometry({10.0f, 10.0f, 80.0f, 28.0f});
    auto& box = window.content().emplaceChild<ui::TextBox>();
    box.setName("Audit text");
    box.setText("value");
    box.setGeometry({100.0f, 10.0f, 100.0f, 28.0f});
    auto& area = window.content().emplaceChild<ui::TextArea>("note");
    area.setName("Audit area");
    area.setGeometry({10.0f, 45.0f, 100.0f, 60.0f});
    auto& list = window.content().emplaceChild<ui::ListBox>();
    list.setName("Audit list");
    list.addItem("item");
    list.setGeometry({120.0f, 45.0f, 100.0f, 60.0f});
    auto& table = window.content().emplaceChild<ui::TableView>();
    table.setName("Audit table");
    table.setGeometry({10.0f, 115.0f, 200.0f, 80.0f});
    class AuditModel final : public ui::TableModel {
    public:
        [[nodiscard]] int rowCount() const override { return 1; }
        [[nodiscard]] int columnCount() const override { return 1; }
        [[nodiscard]] std::string cellText(int, int) const override { return "cell"; }
        [[nodiscard]] std::string headerText(int) const override { return "Header"; }
    };
    table.setModel(std::make_shared<AuditModel>());
    auto& tree = window.content().emplaceChild<ui::TreeView>();
    tree.setName("Audit tree");
    tree.root().setExpanded(true);
    (void)tree.root().addChild("child");
    tree.setGeometry({220.0f, 115.0f, 120.0f, 80.0f});
    auto& scroll = window.content().emplaceChild<ui::ScrollView>();
    scroll.setName("Audit scroll");
    scroll.setGeometry({10.0f, 205.0f, 150.0f, 60.0f});
    auto& combo = window.content().emplaceChild<ui::ComboBox>();
    combo.setName("Audit combo");
    combo.addItem("choice");
    combo.setGeometry({170.0f, 205.0f, 120.0f, 28.0f});
    auto& rich = window.content().emplaceChild<ui::RichTextEditor>();
    rich.setName("Audit rich");
    rich.setRuns({ui::TextRun{.text = "rich"}});
    rich.setGeometry({300.0f, 205.0f, 50.0f, 28.0f});

    IUIAutomation* automation = nullptr;
    if (FAILED(::CoCreateInstance(CLSID_CUIAutomation, nullptr, CLSCTX_INPROC_SERVER,
                                  IID_PPV_ARGS(&automation))) ||
        automation == nullptr) {
        SKIP_TEST("UI Automation unavailable");
    }
    IUIAutomationElement* root = nullptr;
    REQUIRE(SUCCEEDED(automation->ElementFromHandle(static_cast<HWND>(window.nativeHandle()), &root)));
    REQUIRE(root != nullptr);
    {
        const auto has_pattern = [&](const wchar_t* name, PATTERNID pattern,
                                     REFIID iid) -> bool {
            IUIAutomationElement* element = findByName(automation, root, name);
            if (element == nullptr) {
                return false;
            }
            IUnknown* provider = nullptr;
            const HRESULT result = element->GetCurrentPatternAs(pattern, iid, reinterpret_cast<void**>(&provider));
            if (provider != nullptr) {
                provider->Release();
            }
            element->Release();
            return SUCCEEDED(result) && provider != nullptr;
        };
        CHECK(has_pattern(L"Audit button", UIA_InvokePatternId, __uuidof(IUIAutomationInvokePattern)));
        CHECK(has_pattern(L"Audit text", UIA_ValuePatternId, __uuidof(IUIAutomationValuePattern)));
        CHECK(has_pattern(L"Audit text", UIA_TextPatternId, __uuidof(IUIAutomationTextPattern)));
        CHECK(has_pattern(L"Audit area", UIA_TextPatternId, __uuidof(IUIAutomationTextPattern)));
        CHECK(has_pattern(L"Audit list", UIA_SelectionPatternId, __uuidof(IUIAutomationSelectionPattern)));
        CHECK(has_pattern(L"Audit table", UIA_TablePatternId, __uuidof(IUIAutomationTablePattern)));
        CHECK(has_pattern(L"Audit table", UIA_GridPatternId, __uuidof(IUIAutomationGridPattern)));
        CHECK(has_pattern(L"Audit tree", UIA_SelectionPatternId, __uuidof(IUIAutomationSelectionPattern)));
        CHECK(has_pattern(L"Audit scroll", UIA_ScrollPatternId, __uuidof(IUIAutomationScrollPattern)));
        CHECK(has_pattern(L"Audit combo", UIA_ExpandCollapsePatternId, __uuidof(IUIAutomationExpandCollapsePattern)));
        CHECK(has_pattern(L"Audit rich", UIA_TextPatternId, __uuidof(IUIAutomationTextPattern)));
        root->Release();
    }
    automation->Release();
}

TEST_CASE("uia.p18.detached_subtree_invalidates_element_and_pattern") {
    IUIAutomation* client = nullptr;
    if (FAILED(::CoCreateInstance(CLSID_CUIAutomation, nullptr, CLSCTX_INPROC_SERVER,
                                  IID_PPV_ARGS(&client)))) {
        SKIP_TEST("UI Automation unavailable");
    }
    for (int mode = 0; mode < 3; ++mode) {
        auto window = std::make_unique<ui::Window>(makeOptions());
        auto& panel = window->content().emplaceChild<ui::Panel>();
        panel.setGeometry({0, 0, 200, 100});
        auto& button = panel.emplaceChild<ui::Button>("old");
        button.setGeometry({5, 5, 120, 36});
        button.setName("old button");
        button.setFocus();
        IUIAutomationElement* root = nullptr;
        REQUIRE(SUCCEEDED(client->ElementFromHandle(static_cast<HWND>(window->nativeHandle()), &root)));
        IUIAutomationElement* element = findByName(client, root, L"old button");
        REQUIRE(element != nullptr);
        IUIAutomationInvokePattern* invoke = nullptr;
        REQUIRE(SUCCEEDED(element->GetCurrentPatternAs(UIA_InvokePatternId, IID_PPV_ARGS(&invoke))));
        REQUIRE(invoke != nullptr);
        std::unique_ptr<ui::Widget> detached;
        if (mode == 0) {
            detached = window->content().takeChild(panel);
        } else if (mode == 1) {
            window->setContent(std::make_unique<ui::Panel>());
        } else {
            window.reset();
        }
        BSTR name = nullptr;
        const HRESULT result = element->get_CurrentName(&name);
        ::SysFreeString(name);
        REQUIRE(result == UIA_E_ELEMENTNOTAVAILABLE);
        CHECK(invoke->Invoke() == UIA_E_ELEMENTNOTAVAILABLE);
        if (window) {
            CHECK(window->focusWidget() == nullptr);
            auto& replacement = window->content().emplaceChild<ui::Button>("new");
            replacement.setName("replacement");
            replacement.setGeometry({5, 5, 120, 36});
            auto* fresh = findByName(client, root, L"replacement");
            REQUIRE(fresh != nullptr);
            fresh->Release();
        }
        invoke->Release();
        element->Release();
        root->Release();
    }
    client->Release();
}

TEST_CASE("uia.p18.property_values_and_toast_invoke") {
    ui::Window window(makeOptions());
    auto& grid = window.content().emplaceChild<ui::PropertyGrid>();
    grid.setGeometry({0, 0, 300, 150});
    grid.setName("Properties");
    grid.setProperties({{"General", "Name", "Aurora", "name"},
                        {"General", "Id", "10", "id", true}});
    auto& toast = window.content().emplaceChild<ui::Toast>("Saved", std::chrono::milliseconds{0});
    toast.setActionText("Undo");
    toast.setGeometry({0, 160, 280, 60});
    int invoked = 0;
    auto action = toast.actionTriggered.connect([&] { ++invoked; });
    toast.present();
    IUIAutomation* client = nullptr;
    if (FAILED(::CoCreateInstance(CLSID_CUIAutomation, nullptr, CLSCTX_INPROC_SERVER,
                                  IID_PPV_ARGS(&client))) || !client) {
        SKIP_TEST("UI Automation unavailable");
    }
    IUIAutomationElement* root = nullptr;
    REQUIRE(SUCCEEDED(client->ElementFromHandle(static_cast<HWND>(window.nativeHandle()), &root)));
    REQUIRE(root != nullptr);
    IUIAutomationElement* properties = findByName(client, root, L"Properties");
    REQUIRE(properties != nullptr);
    IUIAutomationGridPattern* pattern = nullptr;
    REQUIRE(SUCCEEDED(properties->GetCurrentPatternAs(UIA_GridPatternId, IID_PPV_ARGS(&pattern))));
    REQUIRE(pattern != nullptr);
    int rows = 0, columns = 0;
    CHECK(SUCCEEDED(pattern->get_CurrentRowCount(&rows)) && rows == 2);
    CHECK(SUCCEEDED(pattern->get_CurrentColumnCount(&columns)) && columns == 2);
    for (int row : {0, 1}) {
        IUIAutomationElement* cell = nullptr;
        REQUIRE(SUCCEEDED(pattern->GetItem(row, 1, &cell)) && cell);
        IUIAutomationValuePattern* value = nullptr;
        REQUIRE(SUCCEEDED(cell->GetCurrentPatternAs(UIA_ValuePatternId, IID_PPV_ARGS(&value))) && value);
        BOOL locked = FALSE;
        CHECK(SUCCEEDED(value->get_CurrentIsReadOnly(&locked)) && (locked != FALSE) == (row == 1));
        BSTR old = nullptr;
        REQUIRE(SUCCEEDED(value->get_CurrentValue(&old)) && old);
        CHECK(std::wstring_view(old) == (row == 0 ? L"Aurora" : L"10"));
        ::SysFreeString(old);
        BSTR next = ::SysAllocString(L"New");
        CHECK(SUCCEEDED(value->SetValue(next)) == (row == 0));
        ::SysFreeString(next);
        if (row == 0) CHECK_EQ(grid.value("name"), "New");
        if (row == 1) {
            grid.setProperties({{"General", "Name", "New", "name"},
                                {"General", "Replacement", "safe", "replacement"}});
            BSTR wrong = ::SysAllocString(L"wrong row");
            CHECK(FAILED(value->SetValue(wrong)));
            ::SysFreeString(wrong);
            CHECK_EQ(grid.value("replacement"), "safe");
        }
        value->Release();
        cell->Release();
    }
    CHECK_EQ(grid.value("name"), "New");
    pattern->Release();
    properties->Release();
    IUIAutomationElement* button = findByName(client, root, L"Undo");
    REQUIRE(button != nullptr);
    CONTROLTYPEID type = 0;
    CHECK(SUCCEEDED(button->get_CurrentControlType(&type)) && type == UIA_ButtonControlTypeId);
    IUIAutomationInvokePattern* invoke = nullptr;
    REQUIRE(SUCCEEDED(button->GetCurrentPatternAs(UIA_InvokePatternId, IID_PPV_ARGS(&invoke))) && invoke);
    CHECK(SUCCEEDED(invoke->Invoke()));
    CHECK(!toast.isPresented());
    (void)invoke->Invoke();
    CHECK_EQ(invoked, 1);
    invoke->Release();
    button->Release();
    root->Release();
    client->Release();
}

TEST_CASE("uia.p19.range_capabilities") {
    ui::Window window(makeOptions());
    auto& bar = window.content().emplaceChild<ui::ProgressBar>();
    bar.setGeometry({10, 10, 200, 30});
    bar.setName("Locked");
    bar.setValue(0.25f);
    auto& slider = window.content().emplaceChild<ui::Slider>();
    slider.setGeometry({10, 60, 200, 30});
    slider.setName("Adjustable");
    slider.setRange(0, 1);
    IUIAutomation* client = nullptr;
    REQUIRE(SUCCEEDED(::CoCreateInstance(CLSID_CUIAutomation, nullptr, CLSCTX_INPROC_SERVER,
                                        IID_PPV_ARGS(&client))) && client);
    IUIAutomationElement* root = nullptr;
    REQUIRE(SUCCEEDED(client->ElementFromHandle(static_cast<HWND>(window.nativeHandle()), &root)) && root);
    for (const bool locked : {true, false}) {
        auto* element = findByName(client, root, locked ? L"Locked" : L"Adjustable");
        REQUIRE(element != nullptr);
        IUIAutomationRangeValuePattern* range = nullptr;
        REQUIRE(SUCCEEDED(element->GetCurrentPatternAs(UIA_RangeValuePatternId,
                                                     IID_PPV_ARGS(&range))) && range);
        BOOL read_only = FALSE;
        CHECK(SUCCEEDED(range->get_CurrentIsReadOnly(&read_only)) && (read_only != FALSE) == locked);
        CHECK(SUCCEEDED(range->SetValue(0.75)) == !locked);
        double value = 0;
        CHECK(SUCCEEDED(range->get_CurrentValue(&value)));
        CHECK_NEAR(value, locked ? 0.25 : 0.75, 0.001);
        CHECK(FAILED(range->SetValue(1.25)));
        range->Release();
        element->Release();
    }
    CHECK_NEAR(bar.value(), 0.25f, 0.001f);
    CHECK_NEAR(slider.value(), 0.75f, 0.001f);
    root->Release();
    client->Release();
}

TEST_CASE("uia.p19.custom_control_without_provider_changes") {
    class Gauge final : public ui::Widget {
    public:
        Gauge() : Widget("ExternalGauge") {}
        ui::AccessibleInfo accessibility() override {
            ui::AccessibleInfo info;
            info.role = ui::AccessibleRole::Slider;
            info.range = ui::AccessibleRange{value, 0, 100, 1, [this](double v) { value = v; }};
            if (locked) info.range->set = {};
            return info;
        }
        double value = 40;
        bool locked = false;
    };
    ui::Window window(makeOptions());
    auto& gauge = window.content().emplaceChild<Gauge>();
    gauge.setName("External");
    gauge.setGeometry({5, 5, 120, 40});
    IUIAutomation* client = nullptr;
    REQUIRE(SUCCEEDED(::CoCreateInstance(CLSID_CUIAutomation, nullptr, CLSCTX_INPROC_SERVER,
                                        IID_PPV_ARGS(&client))) && client);
    IUIAutomationElement* root = nullptr;
    REQUIRE(SUCCEEDED(client->ElementFromHandle(static_cast<HWND>(window.nativeHandle()), &root)) && root);
    auto* element = findByName(client, root, L"External");
    REQUIRE(element != nullptr);
    CONTROLTYPEID type = 0;
    CHECK(SUCCEEDED(element->get_CurrentControlType(&type)) && type == UIA_SliderControlTypeId);
    IUIAutomationRangeValuePattern* range = nullptr;
    REQUIRE(SUCCEEDED(element->GetCurrentPatternAs(UIA_RangeValuePatternId, IID_PPV_ARGS(&range))) && range);
    CHECK(SUCCEEDED(range->SetValue(68)) && gauge.value == 68);
    gauge.locked = true;
    CHECK(FAILED(range->SetValue(80)) && gauge.value == 68);
    window.setContent(std::make_unique<ui::Panel>());
    CHECK(FAILED(range->SetValue(42)));
    range->Release();
    element->Release();
    root->Release();
    client->Release();
}

TEST_CASE("uia.p19.password_field_revokes_text_access") {
    ui::Window window(makeOptions());
    auto& box = window.content().emplaceChild<ui::TextBox>("test value");
    box.setGeometry({10, 10, 200, 30});
    box.setName("Private");
    IUIAutomation* client = nullptr;
    REQUIRE(SUCCEEDED(::CoCreateInstance(CLSID_CUIAutomation, nullptr, CLSCTX_INPROC_SERVER,
                                        IID_PPV_ARGS(&client))) && client);
    IUIAutomationElement* root = nullptr;
    REQUIRE(SUCCEEDED(client->ElementFromHandle(static_cast<HWND>(window.nativeHandle()), &root)) && root);
    auto* element = findByName(client, root, L"Private");
    REQUIRE(element != nullptr);
    IUIAutomationValuePattern* value = nullptr;
    REQUIRE(SUCCEEDED(element->GetCurrentPatternAs(UIA_ValuePatternId, IID_PPV_ARGS(&value))) && value);
    box.setPassword(true);
    BOOL password = FALSE;
    CHECK(SUCCEEDED(element->get_CurrentIsPassword(&password)) && password);
    CHECK(!box.accessibility().text);
    BSTR text = nullptr;
    const auto result = value->get_CurrentValue(&text);
    CHECK(FAILED(result) || ::SysStringLen(text) == 0);
    ::SysFreeString(text);
    value->Release();
    IUIAutomationTextPattern* pattern = nullptr;
    (void)element->GetCurrentPatternAs(UIA_TextPatternId, IID_PPV_ARGS(&pattern));
    CHECK(pattern == nullptr);
    if (pattern) pattern->Release();
    element->Release();
    root->Release();
    client->Release();
}

TEST_CASE("uia.p26.held_row_reports_clipped_scrolled_and_removed_states") {
    class Rows final : public ui::TableModel {
    public:
        int count = 12;
        int rowCount() const override { return count; }
        int columnCount() const override { return 4; }
        std::string cellText(int row, int) const override { return "record-" + std::to_string(row); }
        std::optional<std::string> rowKey(int row) const override { return cellText(row, 0); }
    };
    ui::Window window(makeOptions());
    auto& table = window.content().emplaceChild<ui::TableView>();
    auto model = std::make_shared<Rows>();
    table.setName("Scrolling records");
    table.setGeometry({10, 10, 300, 112});
    table.setModel(model);
    table.setCurrentRow(1);
    for (int c = 0; c < 4; ++c) table.setColumnWidth(c, 160);
    table.setFrozenColumnCount(1);

    IUIAutomation* client = nullptr;
    if (FAILED(::CoCreateInstance(CLSID_CUIAutomation, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&client))))
        SKIP_TEST("UI Automation unavailable");
    IUIAutomationElement* root = nullptr;
    REQUIRE(SUCCEEDED(client->ElementFromHandle(static_cast<HWND>(window.nativeHandle()), &root)) && root);
    auto* view = findByName(client, root, L"Scrolling records");
    REQUIRE(view);
    IUIAutomationSelectionPattern* selection = nullptr;
    REQUIRE(SUCCEEDED(view->GetCurrentPatternAs(UIA_SelectionPatternId, IID_PPV_ARGS(&selection))) && selection);
    IUIAutomationElementArray* selected = nullptr;
    REQUIRE(SUCCEEDED(selection->GetCurrentSelection(&selected)) && selected);
    IUIAutomationElement* row = nullptr;
    REQUIRE(SUCCEEDED(selected->GetElement(0, &row)) && row);
    IUIAutomationSelectionItemPattern* action = nullptr;
    REQUIRE(SUCCEEDED(row->GetCurrentPatternAs(UIA_SelectionItemPatternId, IID_PPV_ARGS(&action))) && action);
    IUIAutomationGridPattern* grid = nullptr;
    REQUIRE(SUCCEEDED(view->GetCurrentPatternAs(UIA_GridPatternId, IID_PPV_ARGS(&grid))) && grid);
    IUIAutomationElement* cell = nullptr;
    REQUIRE(SUCCEEDED(grid->GetItem(1, 1, &cell)) && cell);
    const auto expectOffscreen = [&](BOOL expected) {
        BOOL actual = !expected;
        CHECK(SUCCEEDED(row->get_CurrentIsOffscreen(&actual)));
        CHECK_EQ(actual != FALSE, expected != FALSE);
        CHECK(SUCCEEDED(cell->get_CurrentIsOffscreen(&actual)));
        CHECK_EQ(actual != FALSE, expected != FALSE);
    };
    expectOffscreen(FALSE);
    table.setHorizontalOffset(160);
    BOOL covered = FALSE;
    CHECK(SUCCEEDED(cell->get_CurrentIsOffscreen(&covered)) && covered);
    table.setHorizontalOffset(100);
    table.setSize({300, 80});
    expectOffscreen(FALSE);  // 18 DIP of the selected row are visible.
    window.dispatchWheel({40, 55}, -2);
    CHECK_EQ(table.visibleRowRange().first, 2);
    expectOffscreen(TRUE);   // Behind the header, but its logical bounds still exist.
    window.dispatchWheel({40, 55}, 2);
    expectOffscreen(FALSE);
    model->count = 1;
    model->notifyChanged();
    CHECK(FAILED(action->Select()));
    CHECK(table.currentRow() != 1);
    cell->Release();
    grid->Release();
    action->Release();
    row->Release();
    selected->Release();
    selection->Release();
    view->Release();
    root->Release();
    client->Release();
}

TEST_CASE("uia.p27.held_rows_and_cells_cannot_focus_replacements") {
    struct Records final : ui::ItemModel {
        std::vector<std::string> ids{"A", "B", "C", "D"};
        bool keyed = true;
        int rowCount() const override { return static_cast<int>(ids.size()); }
        int columnCount() const override { return 2; }
        std::optional<std::string> rowKey(int row) const override {
            if (!keyed || row < 0 || row >= rowCount()) return {};
            return ids[row];
        }
        std::optional<std::string> data(const ui::ItemIndex& i, ui::ItemRole role) const override {
            if (role != ui::ItemRole::Display || !i.isValid() || i.row >= rowCount()) return {};
            return ids[i.row] + std::to_string(i.column);
        }
    };
    struct FocusTable final : ui::TableView {
        std::function<void()> onFocus;
        void focusInEvent(ui::FocusEvent& e) override {
            ui::TableView::focusInEvent(e);
            if (onFocus) onFocus();
        }
    };
    ui::Window window(makeOptions());
    auto& button = window.content().emplaceChild<ui::Button>("Before");
    button.setGeometry({0, 0, 100, 24});
    auto& table = window.content().emplaceChild<FocusTable>();
    table.setName("Identities");
    table.setGeometry({0, 28, 300, 190});
    auto initial = std::make_shared<Records>();
    auto proxy = std::make_shared<ui::SortFilterProxyModel>(initial);
    table.setModel(proxy);

    IUIAutomation* client = nullptr;
    if (FAILED(::CoCreateInstance(CLSID_CUIAutomation, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&client))))
        SKIP_TEST("UI Automation unavailable");
    IUIAutomationElement* root = nullptr;
    REQUIRE(SUCCEEDED(client->ElementFromHandle(static_cast<HWND>(window.nativeHandle()), &root)) && root);
    auto* view = findByName(client, root, L"Identities");
    REQUIRE(view);
    IUIAutomationSelectionPattern* selection = nullptr;
    REQUIRE(SUCCEEDED(view->GetCurrentPatternAs(UIA_SelectionPatternId, IID_PPV_ARGS(&selection))) && selection);
    IUIAutomationGridPattern* grid = nullptr;
    REQUIRE(SUCCEEDED(view->GetCurrentPatternAs(UIA_GridPatternId, IID_PPV_ARGS(&grid))) && grid);
    const auto name = [](IUIAutomationElement* element) {
        BSTR text = nullptr;
        const auto hr = element->get_CurrentName(&text);
        std::wstring result = SUCCEEDED(hr) && text ? text : L"";
        ::SysFreeString(text);
        return result;
    };
    for (int mode = 0; mode < 7; ++mode) {
        auto source = std::make_shared<Records>();
        source->keyed = mode != 4;
        proxy->setSource(source);
        table.setModel(proxy);
        table.setCurrentRow(1);
        IUIAutomationElementArray* selected = nullptr;
        REQUIRE(SUCCEEDED(selection->GetCurrentSelection(&selected)) && selected);
        IUIAutomationElement* row = nullptr;
        REQUIRE(SUCCEEDED(selected->GetElement(0, &row)) && row);
        IUIAutomationSelectionItemPattern* action = nullptr;
        REQUIRE(SUCCEEDED(row->GetCurrentPatternAs(UIA_SelectionItemPatternId, IID_PPV_ARGS(&action))) && action);
        IUIAutomationElement* cell = nullptr;
        REQUIRE(SUCCEEDED(grid->GetItem(1, 1, &cell)) && cell);
        CHECK(name(cell) == L"B1");
        table.moveColumn(1, 0);
        CHECK(name(cell) == L"B1");
        table.moveColumn(0, 1);
        table.setCurrentRow(-1);
        auto replacement = std::make_shared<Records>();
        if (mode == 0 || mode == 4) {
            source->ids.erase(source->ids.begin() + 1);
            source->notifyRowsRemoved(1, 1);
        } else if (mode == 1) {
            proxy->setSort(0, false);
        } else if (mode == 2) {
            table.setModel(replacement);
        } else if (mode == 3) {
            proxy->setSource(replacement);
        } else if (mode == 5) {
            button.setFocus();
            int calls = 0;
            table.onFocus = [&] {
                ++calls;
                proxy->setSource(replacement);
            };
            (void)aurora_test::focusElement(cell);
            table.onFocus = {};
            CHECK_EQ(calls, 1);
            CHECK_EQ(table.currentRow(), -1);
        } else {
            source->notifyReset();
        }
        CHECK(name(cell).empty());
        CHECK(name(row).empty());
        CHECK(FAILED(action->Select()));
        CHECK_EQ(table.currentRow(), -1);
        (void)aurora_test::focusElement(cell);
        CHECK_EQ(table.currentRow(), -1);
        IUIAutomationElement* fresh = nullptr;
        REQUIRE(SUCCEEDED(grid->GetItem(1, 1, &fresh)) && fresh);
        CHECK(name(fresh) == ((mode == 0 || mode == 1 || mode == 4) ? L"C1" : L"B1"));
        CHECK(SUCCEEDED(aurora_test::focusElement(fresh)));
        CHECK_EQ(table.currentRow(), 1);
        fresh->Release();
        cell->Release();
        action->Release();
        row->Release();
        selected->Release();
        proxy->clearSort();
    }
    grid->Release();
    selection->Release();
    view->Release();
    root->Release();
    client->Release();
}

TEST_CASE("uia.p28.retired_button_invalidates_previous_reference") {
    IUIAutomation* client = nullptr;
    if (FAILED(::CoCreateInstance(CLSID_CUIAutomation, nullptr, CLSCTX_INPROC_SERVER,
                                  IID_PPV_ARGS(&client)))) {
        SKIP_TEST("UI Automation unavailable");
    }
    ui::Window window(makeOptions());
    auto& button = window.content().emplaceChild<ui::Button>("Retire");
    button.setName("retiring");
    button.setGeometry({5, 5, 120, 36});
    button.setFocus();
    IUIAutomationElement* root = nullptr;
    REQUIRE(SUCCEEDED(client->ElementFromHandle(static_cast<HWND>(window.nativeHandle()), &root)) && root);
    auto* element = findByName(client, root, L"retiring");
    REQUIRE(element);
    IUIAutomationInvokePattern* action = nullptr;
    REQUIRE(SUCCEEDED(element->GetCurrentPatternAs(UIA_InvokePatternId, IID_PPV_ARGS(&action))) && action);
    int calls = 0;
    button.clicked.connect([&] {
        ++calls;
        button.deleteLater();
    });
    window.dispatchKeyPress(ui::Key::Enter);
    CHECK_EQ(calls, 1);
    CHECK_EQ(window.content().childCount(), 1);
    (void)ui::Application::instance()->processEvents();
    CHECK(!window.focusWidget());
    CHECK_EQ(window.content().childCount(), 0);
    auto& replacement = window.content().emplaceChild<ui::Button>("Retire");
    replacement.setGeometry({5, 5, 120, 36});
    replacement.setName("retiring");
    replacement.clicked.connect([&] { ++calls; });
    BSTR name = nullptr;
    const auto result = element->get_CurrentName(&name);
    ::SysFreeString(name);
    CHECK(result == UIA_E_ELEMENTNOTAVAILABLE);
    CHECK(action->Invoke() == UIA_E_ELEMENTNOTAVAILABLE);
    CHECK_EQ(calls, 1);
    auto* fresh = findByName(client, root, L"retiring");
    REQUIRE(fresh);
    IUIAutomationInvokePattern* renewed = nullptr;
    REQUIRE(SUCCEEDED(fresh->GetCurrentPatternAs(UIA_InvokePatternId, IID_PPV_ARGS(&renewed))) && renewed);
    CHECK(SUCCEEDED(renewed->Invoke()));
    CHECK_EQ(calls, 2);
    renewed->Release();
    fresh->Release();
    action->Release();
    element->Release();
    root->Release();
    client->Release();
}
