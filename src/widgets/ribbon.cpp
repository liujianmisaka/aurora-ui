// Aurora UI: tabbed command ribbon.
module aurora.ui;

import std;
import :internal;

namespace aurora {

Ribbon::Ribbon() : TabView() {}

ToolBar& Ribbon::addTab(std::string title) {
    auto toolbar = std::make_unique<ToolBar>();
    ToolBar* pointer = toolbar.get();
    (void)TabView::addTab(std::move(title), std::move(toolbar));
    return *pointer;
}

}  // namespace aurora
