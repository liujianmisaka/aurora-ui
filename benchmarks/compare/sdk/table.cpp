// Identical external consumer for archived and candidate SDKs. Each run uses
// one fresh process. The grid comparison remains a separate, unchanged test.
#include "../../../tools/test_windows.inc"
#include <windows.h>
#include <psapi.h>
#include <cstdio>
import std;
import aurora;

namespace {
namespace ui = aurora;
using Clock = std::chrono::steady_clock;
constexpr int samples = 120, warmup = 12, rows = 100000;
constexpr int width = 960, height = 600;

struct Data final : ui::ItemModel {
    explicit Data(int n) : columns(n) {}
    int columns;
    int changed = -1, revision = 0;
    bool measuring = false;
    mutable int reads = 0, headers = 0;
    mutable std::vector<ui::ItemIndex> trace;
    int rowCount() const override { return rows; }
    int columnCount() const override { return columns; }
    std::optional<std::string> headerData(int c) const override {
        if (!measuring) ++headers;
        return std::format("H{}", c);
    }
    std::optional<std::string> data(const ui::ItemIndex& i, ui::ItemRole role) const override {
        if (role != ui::ItemRole::Display) return {};
        if (!measuring) {
            ++reads;
            trace.push_back(i);
        }
        return std::format("{:05}-{:02}", i.row == changed ? i.row + revision : i.row, i.column);
    }
    void update(int row) {
        ++revision;
        changed = row;
        notifyCellsChanged({row, 0}, {row, columns - 1});
    }
};

struct Table final : ui::TableView {
    int paints = 0;
    ui::Rect dirty{};
    void paintEvent(ui::PaintEvent& e) override {
        ++paints;
        dirty = e.dirtyRect();
        ui::TableView::paintEvent(e);
    }
};

struct CountingDelegate final : ui::ItemDelegate {
    mutable int calls = 0;
    void paint(ui::Painter& p, const ui::Rect& cell, const ui::ItemDelegatePaintContext& ctx,
               const ui::Theme& theme) const override {
        ++calls;
        ui::ItemDelegate::paint(p, cell, ctx, theme);
    }
};

struct Fixture {
    ui::Window window{{.title = "Aurora table measurement", .size = {width, height},
                       .minimumSize = {320, 240}, .toolWindow = true}};
    Table& table = window.content().emplaceChild<Table>();
    ui::Image image = ui::Image::create(width, height);
    std::shared_ptr<Data> data;
    std::shared_ptr<CountingDelegate> delegate = std::make_shared<CountingDelegate>();
    HWND hwnd = static_cast<HWND>(window.nativeHandle());
    std::string_view scene;
    bool native;

    Fixture(int columns, std::string_view scenario)
        : data(std::make_shared<Data>(columns)), scene(scenario),
          native(scene == "native" || scene == "outside") {
        table.setGeometry({0, 0, width, height});
        table.setModel(data);
        table.setRowHeight(24);
        if (scene == "selection") table.setMultiSelect(true);
        if (scene == "delegate") table.setItemDelegate(delegate);
    }
    bool init() {
        if (!window.renderInto(image, 1)) return false;
        if (!native) return true;
        table.paints = 0;
        ::SetWindowPos(hwnd, HWND_BOTTOM, 0, 0, 0, 0,
                       SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
        ::RedrawWindow(hwnd, nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW);
        return table.paints > 0;
    }
    bool step(int i) {
        if (native) {
            data->update(scene == "outside" ? 90000 : 6);
            ::UpdateWindow(hwnd);
            return true;
        }
        if (scene == "single" || scene == "delegate") {
            data->update(6);
            return window.renderInto(image, table.rowRect(6), 1).has_value();
        }
        if (scene == "scroll") window.dispatchWheel({20, 100}, -1);
        else if (scene == "jump") table.setCurrentRow(100 + (i * 7919) % 99000);
        else if (scene == "selection") table.selectRow(i % 20, ui::Modifier::Control);
        else if (scene != "static") return false;
        return window.renderInto(image, 1).has_value();
    }
};

unsigned long long memory() {
    PROCESS_MEMORY_COUNTERS_EX m{};
    if (!::K32GetProcessMemoryInfo(::GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&m),
                                  sizeof(m))) return 0;
    return m.PrivateUsage;
}
}  // namespace

int main(int argc, char** argv) {
    aurora_test::backgroundWindows();
    if (argc != 3) return 1;
    const int columns = std::atoi(argv[1]);
    if (columns != 8 && columns != 30) return 1;
    const std::string_view scene = argv[2];
    ui::Application app("Table benchmark");
    Fixture f(columns, scene);
    if (!f.init()) return 2;
    auto& d = *f.data;
    // Record the complete first operation outside the timing loop. In
    // particular, no per-cell trace allocations occur in a timed frame.
    f.table.paints = f.delegate->calls = d.headers = d.reads = 0;
    f.table.dirty = {};
    d.trace.clear();
    if (!f.step(0)) return 3;
    const auto dirty = f.table.dirty;
    const auto paints = f.table.paints;
    const int calls = f.delegate->calls;
    std::string trace;
    for (const auto i : d.trace) {
        if (!trace.empty()) trace += ' ';
        trace += std::format("{}/{}", i.row, i.column);
    }
    if (scene == "outside" ? paints || d.reads : !paints || !d.reads) return 4;
    if (scene == "delegate" && calls != d.reads) return 5;
    d.measuring = true;
    std::array<double, samples> elapsed{};
    unsigned checksum = 0;
    for (int i = 1; i <= samples + warmup; ++i) {
        f.table.paints = 0;
        const auto start = Clock::now();
        if (!f.step(i)) return 6;
        const auto ms = std::chrono::duration<double, std::milli>(Clock::now() - start).count();
        if (i > warmup) elapsed[i - warmup - 1] = ms;
        if ((scene == "outside") != (f.table.paints == 0)) return 7;
        if (scene == "scroll" && f.table.visibleRowRange().first != i + 1) return 8;
        if (scene == "jump" && f.table.currentRow() != 100 + (i * 7919) % 99000) return 9;
        if (scene == "selection" && f.table.currentRow() != i % 20) return 10;
        checksum += static_cast<unsigned>(f.table.visibleRowRange().first + 1) * 31u +
                    static_cast<unsigned>(f.table.currentRow() + 1) + static_cast<unsigned>(d.revision);
    }
    std::ranges::sort(elapsed);
    const auto bytes = memory();
    if (!bytes) return 11;
    std::printf(R"({"columns":%d,"scene":"%s","p50_ms":%.6f,"p95_ms":%.6f,"private_bytes":%llu,)"
                R"("reads":%d,"headers":%d,"calls":%d,"paints":%d,"dirty":"%.3f %.3f %.3f %.3f",)"
                R"("checksum":%u,"cells":"%s"})" "\n",
                columns, argv[2], elapsed[59], elapsed[113], bytes, d.reads, d.headers, calls, paints,
                dirty.x, dirty.y, dirty.width, dirty.height, checksum, trace.c_str());
    if (f.native) f.window.hide();
    return 0;
}
