// Aurora UI UIA audit tool.
//
//   uia_audit.exe             # builds a control set and prints the UIA audit
//   uia_audit.exe --interactive  # keeps the window open for Narrator/NVDA
//
#include "../../tools/test_windows.inc"
#include <cstdio>

#include <windows.h>
#include <objbase.h>
#include <oleauto.h>
#include <uiautomation.h>
#include <wrl/client.h>

import std;
import aurora;

#include "../../tools/uia_test_focus.inc"

namespace {

class AuditModel final : public aurora::TableModel {
public:
    [[nodiscard]] int rowCount() const override { return 2; }
    [[nodiscard]] int columnCount() const override { return 2; }
    [[nodiscard]] std::string cellText(int row, int column) const override {
        return std::to_string(row) + ":" + std::to_string(column);
    }
    [[nodiscard]] std::string headerText(int column) const override {
        return column == 0 ? "Name" : "Value";
    }
};

struct AuditResult {
    int checks = 0;
    int failures = 0;
};

bool hasPattern(IUIAutomation* automation, IUIAutomationElement* root, const wchar_t* name,
                PATTERNID pattern, REFIID iid) {    IUIAutomationCondition* condition = nullptr;
    VARIANT value;
    ::VariantInit(&value);
    value.vt = VT_BSTR;
    value.bstrVal = ::SysAllocString(name);
    const HRESULT condition_result =
        automation->CreatePropertyCondition(UIA_NamePropertyId, value, &condition);
    ::VariantClear(&value);
    if (FAILED(condition_result) || condition == nullptr) {
        return false;
    }
    IUIAutomationElement* element = nullptr;
    const HRESULT find_result =
        root->FindFirst(TreeScope_Descendants, condition, &element);
    condition->Release();
    if (FAILED(find_result) || element == nullptr) {
        return false;
    }
    IUnknown* provider = nullptr;
    const HRESULT pattern_result =
        element->GetCurrentPatternAs(pattern, iid, reinterpret_cast<void**>(&provider));
    if (provider != nullptr) {
        provider->Release();
    }
    element->Release();
    return SUCCEEDED(pattern_result) && provider != nullptr;
}

IUIAutomationElement* findElementByName(IUIAutomation* automation,
                                         IUIAutomationElement* root,
                                         const wchar_t* name) {
    IUIAutomationCondition* condition = nullptr;
    VARIANT value;
    ::VariantInit(&value);
    value.vt = VT_BSTR;
    value.bstrVal = ::SysAllocString(name);
    const HRESULT condition_result =
        automation->CreatePropertyCondition(UIA_NamePropertyId, value, &condition);
    ::VariantClear(&value);
    if (FAILED(condition_result) || condition == nullptr) {
        return nullptr;
    }
    IUIAutomationElement* element = nullptr;
    const HRESULT find_result =
        root->FindFirst(TreeScope_Descendants, condition, &element);
    condition->Release();
    return FAILED(find_result) ? nullptr : element;
}

bool nameIsNotEmpty(IUIAutomation* automation, IUIAutomationElement* root,
                    const wchar_t* name) {
    IUIAutomationElement* element = findElementByName(automation, root, name);
    if (element == nullptr) {
        return false;
    }
    BSTR current_name = nullptr;
    const bool nonempty = SUCCEEDED(element->get_CurrentName(&current_name)) &&
                          current_name != nullptr && std::wcscmp(current_name, L"") != 0;
    if (current_name != nullptr) {
        ::SysFreeString(current_name);
    }
    element->Release();
    return nonempty;
}

bool controlTypeIs(IUIAutomation* automation, IUIAutomationElement* root, const wchar_t* name,
                   CONTROLTYPEID type) {
    IUIAutomationElement* element = findElementByName(automation, root, name);
    if (element == nullptr) {
        return false;
    }
    CONTROLTYPEID actual = 0;
    const HRESULT result = element->get_CurrentControlType(&actual);
    element->Release();
    return SUCCEEDED(result) && actual == type;
}

bool isEnabled(IUIAutomation* automation, IUIAutomationElement* root, const wchar_t* name) {
    IUIAutomationElement* element = findElementByName(automation, root, name);
    if (element == nullptr) {
        return false;
    }
    BOOL enabled = FALSE;
    const HRESULT result = element->get_CurrentIsEnabled(&enabled);
    element->Release();
    return SUCCEEDED(result) && enabled == TRUE;
}

bool focusWalk(IUIAutomation* automation, IUIAutomationElement* root, aurora::Window& window) {
    const bool background = aurora_test::backgroundWindows();
    const wchar_t* names[] = {L"Audit button",  L"Audit textbox", L"Audit textarea",
                              L"Audit list",    L"Audit table",   L"Audit tree",
                              L"Audit scroll",  L"Audit combo",   L"Audit rich text", L"Audit check", L"Audit radio", L"Audit slider", L"Audit progress"};
    for (const wchar_t* name : names) {
        IUIAutomationElement* element = findElementByName(automation, root, name);
        if (element == nullptr) {
            return false;
        }
        const HRESULT focus_result = aurora_test::focusElement(element);
        element->Release();
        if (FAILED(focus_result)) {
            std::fprintf(stderr, "UIA focus %ls failed HRESULT=%#lx\n", name, static_cast<unsigned long>(focus_result));
            return false;
        }
        if (background) {
            // GetFocusedElement follows the user's desktop, not this UIA tree.
            auto* widget = window.focusWidget();
            if (!widget || !widget->hasFocus() || aurora::utf8ToWide(widget->name()) != name ||
                ::GetActiveWindow() == window.nativeHandle()) {
                std::fprintf(stderr, "UIA focus %ls got %s, focused=%d active=%d\n", name,
                             widget ? std::string(widget->name()).c_str() : "(none)", widget && widget->hasFocus(),
                             ::GetActiveWindow() == window.nativeHandle());
                return false;
            }
            continue;
        }
        IUIAutomationElement* focused = nullptr;
        if (FAILED(automation->GetFocusedElement(&focused)) || focused == nullptr) {
            return false;
        }
        BSTR focused_name = nullptr;
        (void)focused->get_CurrentName(&focused_name);
        const bool matches = focused_name != nullptr && std::wcscmp(focused_name, name) == 0;
        if (focused_name != nullptr) {
            ::SysFreeString(focused_name);
        }
        focused->Release();
        if (!matches) {
            return false;
        }
    }
    return true;
}

bool hasSelectedText(IUIAutomation* automation, IUIAutomationElement* root,
                     const wchar_t* name) {    IUIAutomationCondition* condition = nullptr;
    VARIANT value;
    ::VariantInit(&value);
    value.vt = VT_BSTR;
    value.bstrVal = ::SysAllocString(name);
    const HRESULT condition_result =
        automation->CreatePropertyCondition(UIA_NamePropertyId, value, &condition);
    ::VariantClear(&value);
    if (FAILED(condition_result) || condition == nullptr) {
        return false;
    }
    IUIAutomationElement* element = nullptr;
    const HRESULT find_result =
        root->FindFirst(TreeScope_Descendants, condition, &element);
    condition->Release();
    if (FAILED(find_result) || element == nullptr) {
        return false;
    }
    IUIAutomationTextPattern* pattern = nullptr;
    const HRESULT pattern_result = element->GetCurrentPatternAs(
        UIA_TextPatternId, __uuidof(IUIAutomationTextPattern),
        reinterpret_cast<void**>(&pattern));
    bool selected = false;
    if (SUCCEEDED(pattern_result) && pattern != nullptr) {
        IUIAutomationTextRangeArray* ranges = nullptr;
        if (SUCCEEDED(pattern->GetSelection(&ranges)) && ranges != nullptr) {
            int length = 0;
            (void)ranges->get_Length(&length);
            if (length > 0) {
                IUIAutomationTextRange* range = nullptr;
                if (SUCCEEDED(ranges->GetElement(0, &range)) && range != nullptr) {
                    BSTR text = nullptr;
                    if (SUCCEEDED(range->GetText(-1, &text)) && text != nullptr) {
                        selected = text[0] != L'\0';
                        ::SysFreeString(text);
                    }
                    range->Release();
                }
            }
            ranges->Release();
        }
        pattern->Release();
    }
    element->Release();
    return selected;
}

void report(AuditResult& result, const char* label, bool ok) {
    ++result.checks;
    if (!ok) {
        ++result.failures;
    }
    std::printf("[%s] %s\n", ok ? " OK " : "FAIL", label);
}

bool propertyInteraction(IUIAutomation* client, IUIAutomationElement* root,
                         aurora::PropertyGrid& grid) {
    using Microsoft::WRL::ComPtr;
    ComPtr<IUIAutomationElement> element, cell;
    element.Attach(findElementByName(client, root, L"Audit properties"));
    ComPtr<IUIAutomationGridPattern> pattern;
    ComPtr<IUIAutomationValuePattern> value;
    if (!element || FAILED(element->GetCurrentPatternAs(UIA_GridPatternId, IID_PPV_ARGS(&pattern))) ||
        !pattern || FAILED(pattern->GetItem(0, 1, &cell)) || !cell ||
        FAILED(cell->GetCurrentPatternAs(UIA_ValuePatternId, IID_PPV_ARGS(&value))) || !value) {
        return false;
    }
    BSTR current = nullptr;
    const bool read = SUCCEEDED(value->get_CurrentValue(&current)) && current &&
                      std::wstring_view(current) == L"Original";
    ::SysFreeString(current);
    BSTR next = ::SysAllocString(L"Edited");
    const bool edited = next && SUCCEEDED(value->SetValue(next)) && grid.value("name") == "Edited";
    ::SysFreeString(next);
    return read && edited;
}

bool toastInteraction(IUIAutomation* client, IUIAutomationElement* root) {
    Microsoft::WRL::ComPtr<IUIAutomationElement> element;
    element.Attach(findElementByName(client, root, L"Undo"));
    Microsoft::WRL::ComPtr<IUIAutomationInvokePattern> invoke;
    return element && SUCCEEDED(element->GetCurrentPatternAs(UIA_InvokePatternId,
        IID_PPV_ARGS(&invoke))) && invoke && SUCCEEDED(invoke->Invoke());
}

int runAudit(aurora::Window& window, aurora::PropertyGrid& grid, aurora::Toast& toast) {
    IUIAutomation* automation = nullptr;
    if (FAILED(::CoCreateInstance(CLSID_CUIAutomation, nullptr, CLSCTX_INPROC_SERVER,
                                  IID_PPV_ARGS(&automation))) ||
        automation == nullptr) {
        std::fprintf(stderr, "UIAutomation client unavailable\n");
        return 77;
    }
    IUIAutomationElement* root = nullptr;
    if (FAILED(automation->ElementFromHandle(static_cast<HWND>(window.nativeHandle()), &root)) ||
        root == nullptr) {
        automation->Release();
        std::fprintf(stderr, "cannot create UIA root element\n");
        return 2;
    }
    AuditResult result;
    report(result, "window root", root != nullptr);
    report(result, "button Invoke",
           hasPattern(automation, root, L"Audit button", UIA_InvokePatternId,
                      __uuidof(IUIAutomationInvokePattern)));
    report(result, "textbox Value",
           hasPattern(automation, root, L"Audit textbox", UIA_ValuePatternId,
                      __uuidof(IUIAutomationValuePattern)));
    report(result, "textbox Text",
           hasPattern(automation, root, L"Audit textbox", UIA_TextPatternId,
                      __uuidof(IUIAutomationTextPattern)));
    report(result, "textarea Text",
           hasPattern(automation, root, L"Audit textarea", UIA_TextPatternId,
                      __uuidof(IUIAutomationTextPattern)));
    report(result, "list Selection",
           hasPattern(automation, root, L"Audit list", UIA_SelectionPatternId,
                      __uuidof(IUIAutomationSelectionPattern)));
    report(result, "table Table",
           hasPattern(automation, root, L"Audit table", UIA_TablePatternId,
                      __uuidof(IUIAutomationTablePattern)));
    report(result, "table Grid",
           hasPattern(automation, root, L"Audit table", UIA_GridPatternId,
                      __uuidof(IUIAutomationGridPattern)));
    report(result, "tree Selection",
           hasPattern(automation, root, L"Audit tree", UIA_SelectionPatternId,
                      __uuidof(IUIAutomationSelectionPattern)));
    report(result, "scroll Scroll",
           hasPattern(automation, root, L"Audit scroll", UIA_ScrollPatternId,
                      __uuidof(IUIAutomationScrollPattern)));
    report(result, "combo ExpandCollapse",
           hasPattern(automation, root, L"Audit combo", UIA_ExpandCollapsePatternId,
                      __uuidof(IUIAutomationExpandCollapsePattern)));
    report(result, "rich text Text",
           hasPattern(automation, root, L"Audit rich text", UIA_TextPatternId,
                      __uuidof(IUIAutomationTextPattern)));
    report(result, "rich text selection",
           hasSelectedText(automation, root, L"Audit rich text"));
    report(result, "checkbox Toggle",
           hasPattern(automation, root, L"Audit check", UIA_TogglePatternId,
                      __uuidof(IUIAutomationTogglePattern)));
    report(result, "radio Toggle",
           hasPattern(automation, root, L"Audit radio", UIA_TogglePatternId,
                      __uuidof(IUIAutomationTogglePattern)));
    report(result, "slider RangeValue",
           hasPattern(automation, root, L"Audit slider", UIA_RangeValuePatternId,
                      __uuidof(IUIAutomationRangeValuePattern)));
    report(result, "progress RangeValue",
           hasPattern(automation, root, L"Audit progress", UIA_RangeValuePatternId,
                      __uuidof(IUIAutomationRangeValuePattern)));
    report(result, "button control type",
           controlTypeIs(automation, root, L"Audit button", UIA_ButtonControlTypeId));
    report(result, "slider control type",
           controlTypeIs(automation, root, L"Audit slider", UIA_SliderControlTypeId));
    report(result, "progress control type",
           controlTypeIs(automation, root, L"Audit progress", UIA_ProgressBarControlTypeId));
    report(result, "checkbox control type",
           controlTypeIs(automation, root, L"Audit check", UIA_CheckBoxControlTypeId));
    report(result, "button name", nameIsNotEmpty(automation, root, L"Audit button"));
    report(result, "textbox name", nameIsNotEmpty(automation, root, L"Audit textbox"));
    report(result, "combo name", nameIsNotEmpty(automation, root, L"Audit combo"));
    report(result, "rich text name", nameIsNotEmpty(automation, root, L"Audit rich text"));
    report(result, "button enabled", isEnabled(automation, root, L"Audit button"));
    report(result, "textbox enabled", isEnabled(automation, root, L"Audit textbox"));
    report(result, "list enabled", isEnabled(automation, root, L"Audit list"));
    report(result, "table enabled", isEnabled(automation, root, L"Audit table"));
    report(result, "tree enabled", isEnabled(automation, root, L"Audit tree"));
    report(result, "focus traversal", focusWalk(automation, root, window));
    report(result, "PropertyGrid read and edit", propertyInteraction(automation, root, grid));
    int actions = 0;
    auto connection = toast.actionTriggered.connect([&] { ++actions; });
    window.dispatchMousePress({665, 435});
    window.dispatchMouseRelease({440, 435});
    report(result, "Toast cancel on drag out", actions == 0 && toast.isPresented());
    toast.setFocus();
    window.dispatchKeyPress(aurora::Key::Enter);
    report(result, "Toast keyboard", actions == 1 && !toast.isPresented());
    toast.present();
    const bool invoked = toastInteraction(automation, root);
    toast.activateAction();
    report(result, "Toast Invoke exactly once", invoked && actions == 2 && !toast.isPresented());
    connection.disconnect();
    root->Release();
    automation->Release();
    std::printf("\n%d checks, %d failures\n", result.checks, result.failures);
    return result.failures == 0 ? 0 : 1;
}

}  // namespace

int main(int argc, char** argv) {
    bool interactive = false;
    bool high_contrast = false;
    std::string theme_name;
    std::filesystem::path screenshot;
    for (int index = 1; index < argc; ++index) {
        if (std::string_view(argv[index]) == "--interactive") {
            interactive = true;
        } else if (std::string_view(argv[index]) == "--high-contrast") {
            high_contrast = true;
        } else if (std::string_view(argv[index]) == "--theme" && index + 1 < argc) {
            theme_name = argv[++index];
        } else if (std::string_view(argv[index]) == "--screenshot" && index + 1 < argc) {
            screenshot = std::filesystem::path(argv[++index]);
        }
    }

    try {
        if (!interactive) aurora_test::backgroundWindows();
        aurora::Application application("Aurora UI UIA Audit");
        if (high_contrast) {
            application.setTheme(aurora::Theme::highContrast());
        } else if (theme_name == "dark") {
            application.setTheme(aurora::Theme::dark());
        } else if (theme_name == "light") {
            application.setTheme(aurora::Theme::light());
        }
        const aurora::Theme& theme = application.theme();
        std::printf("theme=%s contrast(text/window)=%.2f contrast(onAccent/accent)=%.2f\n",
                    theme.name.c_str(),
                    aurora::contrastRatio(theme.palette.text, theme.palette.window),
                    aurora::contrastRatio(theme.palette.onAccent, theme.palette.accent));
        aurora::Window window(aurora::WindowOptions{
            .title = "Aurora UI UIA Audit",
            .size = {760.0f, 520.0f},
            .minimumSize = {400.0f, 300.0f},
            .resizable = true,
            .centered = true,
            .toolWindow = true,
        });
        auto& root = window.content();
        auto& button = root.emplaceChild<aurora::Button>("Run");
        button.setName("Audit button");
        button.setGeometry({20.0f, 20.0f, 100.0f, 30.0f});
        auto& textbox = root.emplaceChild<aurora::TextBox>("value");
        textbox.setName("Audit textbox");
        textbox.setGeometry({140.0f, 20.0f, 180.0f, 30.0f});
        auto& textarea = root.emplaceChild<aurora::TextArea>("note");
        textarea.setName("Audit textarea");
        textarea.setGeometry({20.0f, 70.0f, 300.0f, 100.0f});
        auto& list = root.emplaceChild<aurora::ListBox>();
        list.setName("Audit list");
        list.addItem("item");
        list.setGeometry({340.0f, 70.0f, 180.0f, 100.0f});
        auto& table = root.emplaceChild<aurora::TableView>();
        table.setName("Audit table");
        table.setModel(std::make_shared<AuditModel>());
        table.setGeometry({20.0f, 190.0f, 300.0f, 160.0f});
        auto& tree = root.emplaceChild<aurora::TreeView>();
        tree.setName("Audit tree");
        tree.root().setExpanded(true);
        (void)tree.root().addChild("child");
        tree.setGeometry({340.0f, 190.0f, 180.0f, 160.0f});
        auto& scroll = root.emplaceChild<aurora::ScrollView>();
        scroll.setName("Audit scroll");
        scroll.setGeometry({540.0f, 70.0f, 180.0f, 100.0f});
        auto& combo = root.emplaceChild<aurora::ComboBox>();
        combo.setName("Audit combo");
        combo.addItem("choice");
        combo.setGeometry({540.0f, 190.0f, 180.0f, 30.0f});
        auto& rich = root.emplaceChild<aurora::RichTextEditor>();
        rich.setName("Audit rich text");
        rich.setRuns({aurora::TextRun{.text = "rich text"}});
        rich.selectAll();
        rich.setGeometry({540.0f, 250.0f, 180.0f, 60.0f});
        auto& check = root.emplaceChild<aurora::CheckBox>("Enabled");
        check.setName("Audit check");
        check.setChecked(true);
        check.setGeometry({20.0f, 370.0f, 140.0f, 28.0f});
        auto& radio = root.emplaceChild<aurora::RadioButton>("Option");
        radio.setName("Audit radio");
        radio.setGeometry({180.0f, 370.0f, 140.0f, 28.0f});
        auto& slider = root.emplaceChild<aurora::Slider>();
        slider.setName("Audit slider");
        slider.setGeometry({20.0f, 420.0f, 180.0f, 28.0f});
        slider.setRange(0.0f, 100.0f);
        slider.setValue(40.0f);
        auto& progress = root.emplaceChild<aurora::ProgressBar>();
        progress.setName("Audit progress");
        progress.setGeometry({220.0f, 420.0f, 180.0f, 16.0f});
        progress.setValue(0.5f);

        auto& grid = root.emplaceChild<aurora::PropertyGrid>();
        grid.setGeometry({420, 330, 300, 65});
        grid.setName("Audit properties");
        grid.setProperties({{"General", "Name", "Original", "name"}});
        auto& toast = root.emplaceChild<aurora::Toast>("Saved", std::chrono::milliseconds{0});
        toast.setGeometry({420, 400, 300, 70});
        toast.setActionText("Undo");
        toast.present();
        window.show();
        (void)application.processEvents();
        if (!screenshot.empty()) {
            const aurora::Image image = window.renderToImage(1.0f);
            if (const aurora::Status saved = image.savePng(screenshot); !saved) {
                std::fprintf(stderr, "screenshot failed: %s\n", saved.error().message.c_str());
                return 1;
            }
            std::printf("screenshot=%s\n", screenshot.string().c_str());
        }
        if (interactive) {
            std::printf("Window shown. Start Narrator (Win+Ctrl+Enter) or NVDA, then press Enter here to finish.\n");
            (void)std::getchar();
            return 0;
        }
        return runAudit(window, grid, toast);
    } catch (const std::exception& error) {
        std::fprintf(stderr, "uia_audit failed: %s\n", error.what());
        return 1;
    }
}






