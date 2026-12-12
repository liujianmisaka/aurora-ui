module;
#include <windows.h>
#include <objbase.h>

export module aurora.ui:uia_providers;

import std;
import :widget;
import :app;
import :advanced_controls;
import :containers;
import :model_view;

export namespace aurora::detail {

// UIA pattern provider factories live in accessibility_patterns.cpp.
IUnknown* createInvokePatternProvider(Widget* widget);
IUnknown* createTogglePatternProvider(Widget* widget);
IUnknown* createRangeValuePatternProvider(Widget* widget);
IUnknown* createExpandCollapsePatternProvider(Widget* widget);
IUnknown* createValuePatternProvider(Widget* widget);
IUnknown* createScrollPatternProvider(ScrollView* widget);

// Host boundary for providers split out of accessibility.cpp.
class UiaProviderHost {
public:
    virtual ~UiaProviderHost() = default;
    [[nodiscard]] virtual void* widgetFragment(Widget* widget) = 0;
    [[nodiscard]] virtual void* fragmentRootAddRef() = 0;
};

IUnknown* createTextProvider(Window& window, UiaProviderHost& root, Widget* widget);
IUnknown* createListBoxSelectionProvider(Window& window, UiaProviderHost& root, ListBox* list);
IUnknown* createTableSelectionProvider(Window& window, UiaProviderHost& root, TableView* table);
IUnknown* createTableGridProvider(Window& window, UiaProviderHost& root, TableView* table);
IUnknown* createTableGridProvider(Window& window, UiaProviderHost& root, PropertyGrid* table);
IUnknown* createTreeSelectionProvider(Window& window, UiaProviderHost& root, TreeView* tree);

[[nodiscard]] std::wstring textOfWidget(Widget* widget);

}  // namespace aurora::detail
