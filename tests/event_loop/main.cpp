#include "../../tools/test_windows.inc"
#include <windows.h>
#include <cstdio>
import std;
import aurora;

#include "events.inc"

int stressEvents(unsigned seed);

int main(int argc, char** argv) {
    aurora_test::backgroundWindows();
    using namespace events;
    if (argc == 3 && std::string_view(argv[1]) == "stress") {
        const std::string_view text(argv[2]);
        unsigned seed = 0;
        const auto end = text.data() + text.size();
        const auto result = std::from_chars(text.data(), end, seed);
        if (result.ec != std::errc{} || result.ptr != end) return 2;
        const int code = stressEvents(seed);
        if (code) std::fprintf(stderr, "Replay: aurora_events stress %u (exit %d)\n", seed, code);
        return code;
    }
    if (argc != 2) return 2;
    const std::string_view mode = argv[1];
    Trace t;
    t.mark(mode);
    if (mode == "shutdown") shutdown(t);
    else {
        ui::Application app("Aurora events");
        if (mode == "click" || mode == "manual" || mode == "modal" || mode == "prequeued")
            removal(app, t, mode);
        else if (mode.starts_with("quit")) quitting(app, t, mode);
        else if (mode.starts_with("unowned") || mode == "transfer" || mode == "reattach" || mode == "detached")
            ownership(app, t, mode);
        else if (mode == "pair" || mode == "order") posting(app, t, mode == "order");
        else if (mode.starts_with("owner-")) owners(t, mode);
        else if (mode.starts_with("table-")) editing(app, t, mode);
        else if (mode == "signal" || mode == "timer" || mode == "native" || mode == "injection" ||
                 mode == "key" || mode == "outer-signal")
            dispatching(app, t, mode);
        else if (mode == "saturated") saturated(app, t);
        else if (mode == "repost") repost(app, t);
        else if (mode == "tree" || mode == "property" || mode.starts_with("stale-") || mode.starts_with("direct-"))
            relatedEditors(app, t, mode);
        else if (mode == "worker" || mode == "worker-removed") completion(app, t, mode == "worker-removed");
        else return 2;
    }
    t.mark("exit", nullptr, t.failures ? 1 : 0);
    return t.failures ? 1 : 0;
}
