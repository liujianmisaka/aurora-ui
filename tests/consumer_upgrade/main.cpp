#ifdef AURORA_SMOKE_TEST
#include <cstdio>
#endif
import aurora;

int main() {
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
