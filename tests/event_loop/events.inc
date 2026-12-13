namespace events {
namespace ui = aurora;
using namespace std::chrono_literals;

// No assertion throws through a window procedure. The observer outlives the
// window tree and never reads a possibly destroyed button or editor.
struct Trace {
    const DWORD thread = ::GetCurrentThreadId();
    int seq = 0;
    int failures = 0;
    int destroyed = 0;

    void mark(std::string_view name, const ui::Window* window = nullptr, int value = 0) {
        std::println("seq={} thread={} window={} event={} value={} destroyed={}",
                     ++seq, ::GetCurrentThreadId(), window ? window->nativeHandle() : nullptr,
                     name, value, destroyed);
        std::fflush(stdout);
    }
    void check(bool ok, std::string_view what) {
        if (!ok) {
            ++failures;
            std::println("FAIL {}", what);
            std::fflush(stdout);
        }
    }
};

struct ObserverButton final : ui::Button {
    Trace& trace;
    explicit ObserverButton(Trace& t) : ui::Button("Remove"), trace(t) {}
    ~ObserverButton() override {
        ++trace.destroyed;
        trace.mark("button.destroy");
    }
};

void removal(ui::Application& app, Trace& t, std::string_view mode);
void ownership(ui::Application& app, Trace& t, std::string_view mode);
void dispatching(ui::Application& app, Trace& t, std::string_view mode);
void quitting(ui::Application& app, Trace& t, std::string_view mode);
void posting(ui::Application& app, Trace& t, bool worker);
void owners(Trace& t, std::string_view mode);
void saturated(ui::Application& app, Trace& t);
void repost(ui::Application& app, Trace& t);
void shutdown(Trace& t);
void completion(ui::Application& app, Trace& t, bool remove);
void editing(ui::Application& app, Trace& t, std::string_view mode);
void relatedEditors(ui::Application& app, Trace& t, std::string_view mode);

}  // namespace events
