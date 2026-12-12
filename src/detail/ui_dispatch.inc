// Private bridge shared by the core and network implementation units.
// Capture the dispatch destination at request creation, not at completion.
namespace aurora::detail {
extern "C++" std::function<void(UiTask)> captureUiDispatcher();
}
