#include <cstdio>
#include <cstdlib>
import std;
import aurora.core;
import aurora.ui;
import device.app;

namespace ui = aurora;

int main(int argc, char** argv) {
    if (argc > 1) ::_putenv_s("AURORA_TEST_WINDOW_MODE","background");
    device::Page page;
    const auto mode = argc > 1 ? std::string_view(argv[1]) : "";
    if (mode == "--export-schema") return device::exportSchema(page.registry) ? 0 : 1;
    ui::Application app("Device");
    auto readSensor = [&] {
        int next = (std::stoi(page.fields->value("percent")) + 7) % 101;
        return page.fields->set("percent", std::to_string(next)).has_value();
    };
    page.target->add("device.sample", readSensor);
    ui::Window window({.title = "Device monitor", .size = {440, 220}});
    auto form = page.open();
    if (!form) {
        std::fprintf(stderr, "%s\n", form.error().message.c_str());
        return 2;
    }
    auto state = std::make_unique<device::StatusIndicator>("online");
    state->setGeometry({210, 126, 190, 36});
    (*form)->addChild(std::move(state));
    window.setContent(std::move(*form));
    window.setCommandRouter(page.router);
    auto* gauge = dynamic_cast<device::Gauge*>(window.content().findByName("reading"));
    if (!gauge) return 3;
    if (mode == "--self-test") {
        if (gauge->percent() != 64 || !page.router->execute("device.sample") || gauge->percent() != 71) return 4;
        page.router->setActive(nullptr);
        if (page.router->execute("device.sample") || page.fields->set("percent", "bad")) return 5;
        page.router->setActive(page.target);
        if (!page.router->execute("device.sample") || gauge->percent() != 78) return 6;
        window.setContent(std::make_unique<ui::Panel>());
        if (page.fields->bindingCount() != 0) return 7;
        auto again = page.open();
        if (!again) return 8;
        window.setContent(std::move(*again));
        auto* restored = dynamic_cast<device::Gauge*>(window.content().findByName("reading"));
        return restored && restored->percent() == 78 && !window.renderToImage().isNull() ? 0 : 9;
    }
    ui::Timer timer;
    ui::ScopedConnection sampling = timer.timeout.connect([&] { page.router->execute("device.sample"); });
    timer.start(std::chrono::seconds(1));
    window.show();
    return app.run();
}
