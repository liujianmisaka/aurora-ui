#include <cstdio>
#include <cstdlib>

import std;
import aurora.core;
import aurora.ui;
import aurora.webview;

int main(int argc, char** argv) {
    // This probe is also copied out and built without the repository test runner.
    constexpr auto mode = "AURORA_TEST_WINDOW_MODE";
    size_t length = 0;
    if (::getenv_s(&length, nullptr, 0, mode) || (!length && ::_putenv_s(mode, "background"))) return 1;
    const bool expected = argc == 2 && std::string_view(argv[1]) == "ready";
    aurora::Application app("WebView consumer");
    aurora::Window window({.title = "WebView smoke", .size = {360, 220}, .toolWindow = true});
    auto& browser = window.content().emplaceChild<aurora::WebView>();
    if (!browser.isAvailable()) {
        std::printf("WebView unavailable: check SDK-enabled build, app-local WebView2Loader.dll and Runtime\n");
        return expected ? 1 : 0;
    }
    if (!expected) {
        std::fprintf(stderr, "unexpected WebView2 Runtime\n");
        return 2;
    }
    int ready_count = 0;
    auto connection = browser.readyChanged.connect([&](bool ready) { ready_count += ready ? 1 : 0; });
    window.show();
    browser.setHtml("<p>Offline consumer</p>");
    browser.setGeometry({0, 0, 320, 180});
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(30);
    while (!browser.isReady() && std::chrono::steady_clock::now() < deadline) {
        (void)app.processEvents();
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    if (!browser.isReady() || ready_count != 1) {
        std::fprintf(stderr, "WebView2 controller not ready (Runtime or profile initialization failed)\n");
        return 3;
    }
    connection.disconnect();
    window.content().takeChild(browser).reset();
    window.close();
    std::printf("WebView2 controller ready and closed\n");
    return 0;
}
