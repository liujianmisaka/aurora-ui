// UI-thread policy for the active device detail. A job reports no value
// until the underlying operation finishes, even when delivery was cancelled.
export module device_refresh;

import std;
import aurora;
import device_fleet;
export import device_reads;

namespace ui = aurora;

export namespace devices {
inline ui::HttpRequest localRequest(int port, std::string_view id) {
    ui::HttpRequest request;
    request.url = std::format("http://127.0.0.1:{}/load/{}", port, id);
    request.proxy = "direct";
    request.follow_redirects = false;
    request.timeout_ms = 5000;
    return request;
}

inline LoadJob readResult(const std::shared_ptr<ui::HttpRequestHandle>& handle) {
    // A cancelled handle need not emit completed. Only a published result
    // releases capacity. Never block the UI thread on a worker or a socket.
    return {[handle]() -> std::optional<std::string> {
                const auto result = handle->result();
                if (!result) return {};
                if (!*result || !(*result)->ok()) return std::string{};
                return (*result)->body;
            },
            [handle] { handle->cancel(); }};
}

inline LoadJob fetchLoad(ui::HttpRequest request) {
    return readResult(ui::HttpClient::sendAsync(std::move(request)));
}

class DeviceRefresh {
public:
    DeviceRefresh(ReadQueue& queue, ui::TableView& table, ui::SortFilterProxyModel& proxy,
                  ui::StatusBar& status, LoadSource start)
        : table_(table), proxy_(proxy), status_(status), start_(std::move(start)), channel_(queue) {}

    void rebind() {
        ++binding_;
        channel_.invalidate();
        status_.setRightText({});
    }

    void edited() {
        if (loading() && !valid(current_)) {
            channel_.invalidate();
            status_.setRightText({});
        }
    }

    void request() {
        const auto source = std::static_pointer_cast<Fleet>(proxy_.source());
        const auto key = proxy_.rowKey(table_.currentRow());
        if (!source || !key) return;
        const auto index = source->rowForKey(*key);
        if (index < 0) return;
        const auto& device = source->at(index);
        current_ = Ticket{stats().requested + 1, binding_, device.loadRevision, source, device.fields, *key};
        status_.setRightText("Loading...");
        channel_.submit([this]{ return start_(current_.key); },
            [this]{
                if (valid(current_)) return true;
                status_.setRightText({});
                return false;
            },
            [this](std::string_view body){ return apply(current_, body); });
    }

    void cancel() {
        if (!loading()) return;
        channel_.cancel();
        status_.setRightText("Cancelled");
    }
    void collect() { channel_.collect(); }
    [[nodiscard]] const RefreshStats& stats() const { return channel_.stats(); }
    [[nodiscard]] bool loading() const { return channel_.loading(); }
    [[nodiscard]] bool pending() const { return channel_.pending(); }
    [[nodiscard]] std::uint64_t inFlight() const { return channel_.inFlight(); }
    [[nodiscard]] std::uint64_t number() const { return channel_.number(); }

private:
    struct Ticket {
        std::uint64_t id, binding, revision;
        std::weak_ptr<Fleet> source;
        std::weak_ptr<ui::UiBindingContext> fields;
        std::string key;
    };

    bool valid(const Ticket& ticket) const {
        const auto source = ticket.source.lock();
        if (!source || source != proxy_.source() || ticket.binding != binding_ ||
            proxy_.rowKey(table_.currentRow()) != ticket.key) return false;
        const int row = source->rowForKey(ticket.key);
        return row >= 0 && source->at(row).fields == ticket.fields.lock() &&
               source->at(row).loadRevision == ticket.revision;
    }

    bool apply(Ticket ticket, std::string_view body) {
        if (!valid(ticket)) {
            status_.setRightText({});
            return false;
        }
        const auto fields = ticket.fields.lock();
        int value = 0;
        if (body.empty()) {
            status_.setRightText("Refresh failed");
            return false;
        }
        const auto parsed = std::from_chars(body.data(), body.data() + body.size(), value);
        const bool ok = parsed.ec == std::errc{} && parsed.ptr == body.data() + body.size() &&
                        value >= 0 && value <= 100 && fields &&
                        fields->set("load", std::to_string(value)).has_value();
        if (binding_ == ticket.binding && stats().requested == ticket.id)
            status_.setRightText(ok ? "Updated" : "Refresh failed");
        return ok;
    }

    ui::TableView& table_;
    ui::SortFilterProxyModel& proxy_;
    ui::StatusBar& status_;
    LoadSource start_;
    Ticket current_{};
    std::uint64_t binding_{};
    ReadChannel channel_;
};
}  // namespace devices
