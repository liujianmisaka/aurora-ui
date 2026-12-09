// Aurora UI P7 model/proxy benchmark (default 1,000,000 rows).
#include <cstdio>

import std;
import aurora;

namespace {

class BenchmarkModel final : public aurora::ItemModel {
public:
    explicit BenchmarkModel(int rows) : rows_(rows) {}
    [[nodiscard]] int rowCount() const override { return rows_; }
    [[nodiscard]] int columnCount() const override { return 3; }
    [[nodiscard]] std::optional<std::string> data(const aurora::ItemIndex& index,
                                                   aurora::ItemRole role) const override {
        if (role != aurora::ItemRole::Display || index.row < 0 || index.row >= rows_) {
            return std::nullopt;
        }
        const int value = (index.row * 13 + index.column) % 1000000;
        return std::to_string(value);
    }
    [[nodiscard]] std::optional<std::string> headerData(int column) const override {
        return "C" + std::to_string(column);
    }

private:
    int rows_ = 0;
};

}  // namespace

int main(int argc, char** argv) {
    try {
        aurora::Application application("Aurora model benchmark");
        int rows = 1000000;
        for (int index = 1; index + 1 < argc; ++index) {
            if (std::string_view(argv[index]) == "--rows") {
                rows = std::stoi(argv[index + 1]);
            }
        }
        auto source = std::make_shared<BenchmarkModel>(rows);
        aurora::SortFilterProxyModel proxy(source);
        const auto start = std::chrono::steady_clock::now();
        proxy.setFilter([](const aurora::ItemIndex& index) { return index.row % 7 != 0; });
        const auto filtered = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now() - start);
        const auto sort_start = std::chrono::steady_clock::now();
        proxy.setSort(1, true);
        const auto sorted = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now() - sort_start);
        std::printf("rows=%d visible=%d filter_ms=%lld sort_ms=%lld\n", rows, proxy.rowCount(),
                    static_cast<long long>(filtered.count()),
                    static_cast<long long>(sorted.count()));
        return proxy.rowCount() > 0 ? 0 : 1;
    } catch (const std::exception& error) {
        std::fprintf(stderr, "model_benchmark: %s\n", error.what());
        return 2;
    }
}
