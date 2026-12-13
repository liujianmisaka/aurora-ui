// Read-only alarm history. Query identity and row selection belong to this
// screen, not to the transport or the shared scheduler.
export module device_alerts;

import std;
import aurora;
import device_refresh;

namespace ui = aurora;

export namespace devices {
struct AlertQuery {
    std::string device;
    int page = 1;
    bool high = false;
};
using AlertSource = std::function<LoadJob(const AlertQuery&)>;

inline ui::HttpRequest alertRequest(int port, const AlertQuery& query) {
    auto request = localRequest(port, query.device);
    request.url = std::format("http://127.0.0.1:{}/alerts/{}?severity={}&page={}",
                              port, query.device, query.high ? "high" : "all", query.page);
    return request;
}

inline LoadJob readAlerts(int port, const AlertQuery& query) {
    if (port) return fetchLoad(alertRequest(port, query));
    const auto ready = std::chrono::steady_clock::now() + std::chrono::milliseconds{280};
    return {[query, ready]() -> std::optional<std::string> {
        if (std::chrono::steady_clock::now() < ready) return {};
        const bool empty = query.high && query.device == "ac-3";
        const int pages = empty ? 1 : (query.high ? 2 : 3);
        std::string body = std::format("{}\n", pages);
        if (!empty) {
            for (int i=0; i<20; ++i) {
                const int number = ((query.page-1)*20+i)*(query.high ? 2 : 1)+1;
                if (number > 60) break;
                const bool high = number%2 == 1;
                body += std::format("{}-{:03},{},{}\n", query.device, number, high ? "high" : "low",
                                    high ? "Temperature limit" : "Maintenance due");
            }
        }
        return body;
    }, {}};
}

struct AlertPage {
    struct Row { std::string id, severity, message; };
    int pages = 1;
    std::vector<Row> rows;

    // First line: number of pages. Each subsequent line: id,severity,message.
    // Validate the entire response before the model emits any notifications.
    static std::optional<AlertPage> parse(std::string_view body, const AlertQuery& query) {
        if (body.empty()) return {};
        auto take = [](std::string_view& input, char delimiter) {
            const auto pos = input.find(delimiter);
            auto part = input.substr(0, pos);
            input.remove_prefix(pos == input.npos ? input.size() : pos+1);
            return part;
        };
        auto line = [&] {
            auto part = take(body, '\n');
            if (part.ends_with('\r')) part.remove_suffix(1);
            return part;
        };
        AlertPage result;
        const auto count = line();
        const auto end = count.data()+count.size();
        const auto parsed = std::from_chars(count.data(), end, result.pages);
        if (parsed.ec != std::errc{} || parsed.ptr != end || result.pages < query.page) return {};
        std::unordered_set<std::string> ids;
        while (!body.empty()) {
            auto text = line();
            auto id = take(text, ',');
            auto severity = take(text, ',');
            if (id.empty() || text.empty() || result.rows.size() == 20 || !ids.emplace(id).second ||
                (severity != "high" && (query.high || severity != "low"))) return {};
            result.rows.push_back({std::string(id), std::string(severity), std::string(text)});
        }
        return result;
    }
};

class AlertModel final : public ui::ItemModel {
public:
    int rowCount() const override { return static_cast<int>(rows_.size()); }
    int columnCount() const override { return 3; }
    std::optional<std::string> headerData(int col) const override {
        if (col < 0 || col >= columnCount()) return {};
        return std::array{"Alert", "Severity", "Message"}[col];
    }
    std::optional<std::string> rowKey(int row) const override {
        if (row < 0 || row >= rowCount()) return {};
        return rows_[row].id;
    }
    std::optional<std::string> data(const ui::ItemIndex& index, ui::ItemRole role) const override {
        if (role != ui::ItemRole::Display || !index.isValid() ||
            index.row >= rowCount() || index.column >= columnCount()) return {};
        const auto& row = rows_[index.row];
        return index.column==0 ? row.id : (index.column==1 ? row.severity : row.message);
    }
    void replace(std::vector<AlertPage::Row> rows) {
        rows_ = std::move(rows);
        notifyReset();
    }
private:
    std::vector<AlertPage::Row> rows_;
};

struct AlertWidgets {
    ui::Panel& area;
    ui::Button &open, &filter, &previous, &next, &reload, &cancel, &close;
    ui::TableView& table;
    ui::Label& status;
};

class AlertPane final : public AlertWidgets {
public:
    AlertPane(ReadQueue& queue, AlertSource source, AlertWidgets widgets)
        : AlertWidgets(widgets), start_(std::move(source)), channel_(queue) {
        area.hide();
        table.setModel(model_);
        table.setEditable(false);
        links_.push_back(open.clicked.connect([this] {
            if (visible()) return;
            area.show();
            open.setEnabled(false);
            change();
        }));
        links_.push_back(close.clicked.connect([this] { dismiss(); }));
        links_.push_back(filter.clicked.connect([this] {
            query_.high = !query_.high;
            query_.page = pages_ = 1;
            change();
        }));
        links_.push_back(previous.clicked.connect([this] {
            if (query_.page > 1) { --query_.page; change(); }
        }));
        links_.push_back(next.clicked.connect([this] {
            if (query_.page < pages_) { ++query_.page; change(); }
        }));
        links_.push_back(reload.clicked.connect([this] { request(); }));
        links_.push_back(cancel.clicked.connect([this] {
            if (!loading()) return;
            channel_.cancel();
            update("Cancelled");
        }));
    }

    void bind(std::string key) {
        query_.device = std::move(key);
        query_.page = pages_ = 1;
        change();
    }
    void dismiss() {
        ++version_;
        channel_.invalidate();
        area.hide();
        open.setEnabled(true);
        query_.page = pages_ = 1;
        model_->replace({});
    }

    [[nodiscard]] bool visible() const { return area.isVisible(); }
    [[nodiscard]] bool loading() const { return channel_.loading(); }
    [[nodiscard]] const RefreshStats& stats() const { return channel_.stats(); }
    [[nodiscard]] std::uint64_t number() const { return channel_.number(); }

private:
    void update(std::string_view state) {
        filter.setText(query_.high ? "High only" : "All levels");
        previous.setEnabled(query_.page > 1);
        next.setEnabled(query_.page < pages_);
        reload.setEnabled(!query_.device.empty());
        cancel.setEnabled(loading());
        status.setText(std::format("{}   Page {}/{}   {}", query_.device, query_.page, pages_, state));
    }

    void change() {
        const auto version = ++version_;
        // Keep our place across filter/page replacements. Reserve the new query
        // before reset listeners can pump the queue and start the old one.
        if (!visible() || query_.device.empty() || !channel_.pending()) channel_.invalidate();
        if (!visible()) return;
        if (channel_.pending()) {
            request();
            model_->replace({});
            return;
        }
        model_->replace({});
        if (version != version_) return;
        if (query_.device.empty()) update("Select a device");
        else request();
    }

    void request() {
        if (!visible() || query_.device.empty()) return;
        const auto version = ++version_;
        channel_.submit([this] { return start_(query_); },
            [this,version] { return version == version_ && visible(); },
            [this,version](std::string_view text) {
                auto page = AlertPage::parse(text, query_);
                if (!page) {
                    update("Refresh failed");
                    return false;
                }
                const auto selected = model_->rowKey(table.currentRow());
                pages_ = page->pages;
                model_->replace(std::move(page->rows));
                if (version != version_) return true;
                table.setCurrentRow(selected ? model_->rowForKey(*selected) : -1);
                if (version == version_) update(model_->rowCount() ? "Updated" : "No alerts");
                return true;
            });
        if (loading() && version == version_) update("Loading...");
    }

    AlertSource start_;
    AlertQuery query_;
    int pages_ = 1;
    std::uint64_t version_{};
    std::shared_ptr<AlertModel> model_ = std::make_shared<AlertModel>();
    ReadChannel channel_;
    std::vector<ui::ScopedConnection> links_;
};
}  // namespace devices
