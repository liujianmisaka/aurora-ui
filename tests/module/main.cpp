// Standalone module smoke test: this executable only uses `import aurora;`
// (plus standard headers, because the module facade deliberately does not
// import/export std: GCC 16.2 MinGW cannot mix std module with win32 headers).
#include <iostream>
#include <memory>
#include <string>

import aurora;

namespace {

int failures = 0;

void check(bool condition, const char* message) {
    if (!condition) {
        std::cerr << "FAIL: " << message << "\n";
        ++failures;
    }
}

}  // namespace

int main() {
    aurora::Point point{3.0f, 4.0f};
    check(point.x == 3.0f && point.y == 4.0f, "Point through module API");

    const aurora::Color color{10, 20, 30, 255};
    check(color.r == 10 && color.g == 20 && color.b == 30 && color.a == 255,
          "Color through module API");

    const aurora::Theme theme = aurora::Theme::light();
    check(!theme.name.empty(), "Theme::light through module API");

    const std::string utf8 = aurora::wideToUtf8(L"aurora");
    check(utf8 == "aurora", "wideToUtf8 through module API");

    aurora::Panel panel;
    auto layout = std::make_unique<aurora::BoxLayout>(aurora::Orientation::Vertical);
    layout->setSpacing(4.0f);
    panel.setLayout(std::move(layout));
    check(panel.layout() != nullptr, "Panel/BoxLayout through module API");

    if (failures == 0) {
        std::cout << "aurora_module_smoke: OK\n";
    }
    return failures == 0 ? 0 : 1;
}

