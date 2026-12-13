#ifdef AURORA_SMOKE_TEST
#include <cstdio>
#include <cstdlib>
#endif
import aurora;

int main() {
#ifdef AURORA_SMOKE_TEST
    // This probe is also copied out and built without the repository test runner.
    constexpr auto mode = "AURORA_TEST_WINDOW_MODE";
    size_t length = 0;
    if (::getenv_s(&length, nullptr, 0, mode) || (!length && ::_putenv_s(mode, "background"))) return 1;
#endif
    aurora::Application app("MyApp");
    aurora::Window window({.title = "MyApp", .size = {900.0f, 640.0f}});
    auto& label = window.content().emplaceChild<aurora::Label>("Hello");
    label.setGeometry({20, 20, 200, 32});
    window.show();
#ifdef AURORA_SMOKE_TEST
#include "screenshot.inc"
    app.post([&] {
        if (!window.isVisible()) app.quit(1);
        window.close();
    });
#endif
    return app.run();
}
