export module aurora.ui:accessibility_events;

import std;
import :widget;
import :app;

export namespace aurora::detail {

[[nodiscard]] void* createWindowUiaProvider(Window& window);
[[nodiscard]] std::intptr_t returnWindowUiaProvider(void* hwnd, unsigned int wparam,
                                                    std::intptr_t lparam, void* provider);
void disconnectWindowUiaProvider(void* provider);
void invalidateWidgetUiaProvider(Window* window, Widget* widget);
void notifyUiaNameChanged(Window* window, Widget* widget);
void notifyUiaFocusChanged(void* provider, Widget* widget);

}  // namespace aurora::detail
