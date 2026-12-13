#include "../../tools/test_windows.inc"
#include <windows.h>
import std;
import aurora;
#define AURORA_COMPARISON
#include "workload.inc"

namespace ui = aurora;

class Grid final : public ui::Widget {
public:
    Grid() : Widget("Grid") {}
    bench::Table table;
    ui::Font font{"Segoe UI", 14};
    void paintEvent(ui::PaintEvent& event) override {
        auto& painter = event.painter();
        table.draw([&](int x, int y, unsigned bg, unsigned fg, const char* text) {
            ui::Rect cell{static_cast<float>(x), static_cast<float>(y), bench::cell_width, bench::row_height};
            painter.fillRect(cell, ui::Color::fromArgb(bg | 0xff000000u));
            cell.x += 4;
            cell.width -= 4;
            painter.drawText(cell, text, font, ui::Color::fromArgb(fg | 0xff000000u),
                             {ui::TextHAlign::Left, ui::TextVAlign::Middle}, false, false);
        });
    }
    void mousePressEvent(ui::MouseEvent& event) override {
        table.select(static_cast<int>(event.position().y));
        event.accept();
    }
};

struct Host {
    ui::Window window{{.size = {bench::width, bench::height}}};
    Grid& grid = window.content().emplaceChild<Grid>();
    bench::Table& table = grid.table;
    ui::Image image = ui::Image::create(bench::width, bench::height);
    Host() { grid.setGeometry({0, 0, bench::width, bench::height}); }
    bool frame() { return window.renderInto(image, 1.0f).has_value(); }
    void press(int y) { window.dispatchMousePress({10, static_cast<float>(y)}); }
    unsigned rgb(int x, int y) const { return image.pixelAt(x, y).argb() & 0xffffffu; }
};

int main(int argc, char** argv) {
    aurora_test::backgroundWindows();
    const auto start = bench::Clock::now();
    ui::Application app("Aurora comparison");
    Host host;
    if (argc == 2) {
        const std::string_view scenario(argv[1]);
        if (scenario == "sequential") host.table.scenario = bench::Scenario::Sequential;
        else if (scenario == "repeated") host.table.scenario = bench::Scenario::Repeated;
        else if (scenario == "updates") host.table.scenario = bench::Scenario::Updates;
        else if (scenario != "jump") return 1;
    }
    return bench::measure("Aurora", start, host);
}
