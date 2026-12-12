module;

#include <windows.h>
#include <objbase.h>
#include <oleauto.h>
#include <uiautomationcore.h>

export module aurora.ui:uia_items;

import std;
import aurora.core;
import :widget;
import :uia_providers;

export namespace aurora::detail {

[[nodiscard]] inline BSTR itemBstr(std::string_view utf8) {
    const std::wstring wide = utf8ToWide(utf8);
    return ::SysAllocStringLen(wide.data(), static_cast<UINT>(wide.size()));
}
[[nodiscard]] inline IRawElementProviderFragment* itemFragment(UiaProviderHost& host, Widget* widget) {
    return static_cast<IRawElementProviderFragment*>(host.widgetFragment(widget));
}

}  // namespace aurora::detail
