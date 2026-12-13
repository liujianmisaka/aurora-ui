// Run the nested fixture as an ordinary application, without editor code,
// schema proxies, or preview data. The expected dimensions come from the test.
#include "../../tools/test_windows.inc"
#include <cstdio>
import std;
import aurora;

int main(int argc, char** argv) {
    aurora_test::backgroundWindows();
    if (argc != 4)
        return 1;
    aurora::Application app("Layout reference");
    auto form = aurora::UiResource::load(argv[1]);
    if (!form)
        return 2;
    auto registry = aurora::desktopRegistry();
    auto context = std::make_shared<aurora::UiBindingContext>();
    auto tree = registry.buildLive(form->root(), context, {});
    if (!tree)
        return 3;
    aurora::Window window({.title = "Settings", .size = {std::stof(argv[2]), std::stof(argv[3])}});
    window.setContent(std::move(*tree));
    if (window.renderToImage().isNull())
        return 4;
    auto& root = window.content();
    auto* apply = dynamic_cast<aurora::Button*>(root.findByName("last"));
    if (!apply)
        return 5;
    bool clicked = false;
    apply->clicked.connect([&] { clicked = true; });
    const auto target = apply->boundsInWindow().center();
    window.dispatchMousePress(target);
    window.dispatchMouseRelease(target);
    if (!clicked)
        return 6;
    std::printf("%s", aurora::inspectWidgetTree(root).c_str());
    return 0;
}
