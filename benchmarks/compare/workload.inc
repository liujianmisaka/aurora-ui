// Shared virtual table and measurement loop. All targets draw the same 200 cells.
#include <psapi.h>
#include <cstdio>
#ifndef AURORA_COMPARISON
#include <algorithm>
#include <chrono>
#include <cmath>
#include <string>
#include <vector>
#endif

namespace bench {
using Clock = std::chrono::steady_clock;
constexpr int width = 960, height = 600, cell_width = 120, row_height = 24;
constexpr int rows = 100000, visible = height / row_height, columns = width / cell_width;
constexpr int repeats = 120;
constexpr unsigned selected_color = 0x2460a8;

enum class Scenario { Jump, Sequential, Repeated, Updates };

struct Table {
    Scenario scenario = Scenario::Jump;
    int generation = 0;
    int first = 0, selected = -1;
    int touched = 0;
    void select(int y) { selected = first + y / row_height; }

    template<class Paint>
    void draw(Paint paint) {
        touched = 0;
        for (int i = 0; i < visible; ++i) {
            const int row = first + i;
            const auto bg = row == selected ? selected_color : (row % 2 ? 0xf3f6fa : 0xffffff);
            const auto fg = row == selected ? 0xffffffu : 0x202934u;
            for (int col = 0; col < columns; ++col) {
                char label[20]{};
                int value = row;
                if (scenario == Scenario::Repeated) value = row % 4;
                if (scenario == Scenario::Updates) value = (row + generation * 101 + col * 17) % rows;
                std::snprintf(label, sizeof(label), "D%05d-%02d", value, col);
                paint(col * cell_width, i * row_height, bg, fg, label);
                ++touched;
            }
        }
    }
};

double duration(Clock::time_point start) {
    return std::chrono::duration<double, std::milli>(Clock::now() - start).count();
}

template<class Host>
int measure(const char* framework, Clock::time_point start, Host& host) {
    auto& table = host.table;
    if (!host.frame() || table.touched != visible * columns) return 2;
    const double first_ms = duration(start);
    std::vector<double> scroll, click;
    scroll.reserve(repeats);
    click.reserve(repeats);
    unsigned checksum = 0;
    for (int i = -12; i < repeats; ++i) {
        const int offset = table.scenario == Scenario::Jump ? ((i + 12) * 7919) % (rows - visible + 1) : i + 12;
        const auto before_scroll = Clock::now();
        table.generation = i + 12;
        table.first = offset;
        if (!host.frame()) return 3;
        const double scroll_ms = duration(before_scroll);
        const int index = (i + 12) % visible;
        const auto before_click = Clock::now();
        host.press(index * row_height + 10);
        if (!host.frame()) return 4;
        const double click_ms = duration(before_click);
        if (table.selected != offset + index || table.touched != visible * columns ||
            host.rgb(1, index * row_height + 1) != selected_color) return 5;
        checksum += static_cast<unsigned>(table.selected);
        if (i >= 0) {
            scroll.push_back(scroll_ms);
            click.push_back(click_ms);
        }
    }
    std::sort(scroll.begin(), scroll.end());
    std::sort(click.begin(), click.end());
    PROCESS_MEMORY_COUNTERS_EX counters{};
    if (!::K32GetProcessMemoryInfo(::GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&counters),
                                   sizeof(counters))) return 6;
    constexpr int p50 = repeats / 2 - 1, p95 = repeats * 95 / 100 - 1;
    std::printf(R"({"framework":"%s","first_ms":%.4f,"scroll_p50_ms":%.4f,"scroll_p95_ms":%.4f,)"
                R"("press_p50_ms":%.4f,"press_p95_ms":%.4f,"private_bytes":%llu,"checksum":%u})" "\n",
                framework, first_ms, scroll[p50], scroll[p95], click[p50], click[p95],
                static_cast<unsigned long long>(counters.PrivateUsage), checksum);
    return 0;
}
}  // namespace bench
