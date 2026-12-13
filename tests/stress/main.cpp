#include "../../tools/test_windows.inc"
#include <cstdio>
#include <cstring>

import std;
import aurora;

namespace {

namespace ui = aurora;

ui::WindowOptions makeOptions() {
    return ui::WindowOptions{
        .title = "Aurora UI stress window",
        .size = {640.0f, 480.0f},
        .minimumSize = {160.0f, 120.0f},
        .resizable = true,
        .centered = false,
        .startMaximized = false,
        .darkTitleBar = false,
        .frame = ui::WindowFrame::Standard,
        .topMost = false,
        .toolWindow = true,
    };
}

ui::Size makeSize(float width, float height) {
    return {width, height};
}

int run(bool quick) {
    const bool background = aurora_test::backgroundWindows();
    ui::Application app("Aurora UI stress");
    const int iterations = quick ? 12 : 60;
    for (int iteration = 0; iteration < iterations; ++iteration) {
        ui::Window window(makeOptions());
        auto& root = window.content();
        std::vector<ui::Widget*> widgets;
        widgets.reserve(240);
        for (int index = 0; index < 180; ++index) {
            ui::Widget* widget = nullptr;
            switch (index % 5) {
                case 0: {
                    auto& label = root.emplaceChild<ui::Label>("stress label " + std::to_string(index));
                    widget = &label;
                    break;
                }
                case 1: {
                    auto& button = root.emplaceChild<ui::Button>("Button " + std::to_string(index));
                    widget = &button;
                    break;
                }
                case 2: {
                    auto& check = root.emplaceChild<ui::CheckBox>("Check " + std::to_string(index));
                    widget = &check;
                    break;
                }
                case 3: {
                    auto& box = root.emplaceChild<ui::TextBox>("text " + std::to_string(index));
                    widget = &box;
                    break;
                }
                default: {
                    auto& panel = root.emplaceChild<ui::Panel>();
                    widget = &panel;
                    break;
                }
            }
            const float x = static_cast<float>((index % 12) * 48);
            const float y = static_cast<float>((index / 12) * 32);
            widget->setGeometry(ui::Rect{x, y, 46.0f, 30.0f});
            widgets.push_back(widget);
        }
        if (!background) window.show();
        for (int frame = 0; frame < 4; ++frame) {
            for (ui::Widget* widget : widgets) {
                widget->setSize({48.0f, 30.0f});
            }
            if (window.renderToImage(1.0f).isNull()) return 1;
            window.dispatchMouseMove({32.0f, 32.0f}, ui::Modifier::None);
        }
        window.setSize({720.0f, 540.0f});
        if (window.renderToImage(1.5f).isNull()) return 1;
        window.close();
    }
    return 0;
}

}  // namespace

int main(int argc, char** argv) {
    const bool quick = argc > 1 && std::strcmp(argv[1], "--quick") == 0;
    return run(quick);
}



