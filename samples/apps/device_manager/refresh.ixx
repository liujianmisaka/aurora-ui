// UI-thread policy for the active device detail. A job reports no value
// until the underlying operation finishes, even when delivery was cancelled.
export module device_refresh;

import std;
import aurora;
import device_fleet;

namespace ui = aurora;

export namespace devices {
struct LoadJob {
    std::function<std::optional<std::string>()> read;
    std::function<void()> cancel;
};
using LoadSource = std::function<LoadJob(std::string_view)>;

inline ui::HttpRequest localRequest(int port, std::string_view id) {
    ui::HttpRequest request;
    request.url = std::format("http://127.0.0.1:{}/load/{}", port, id);
    request.proxy = "direct";
    request.follow_redirects = false;
    request.timeout_ms = 5000;
    return request;
}

inline LoadJob fetchLoad(ui::HttpRequest request) {
    auto handle = ui::HttpClient::sendAsync(std::move(request));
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

struct RefreshStats {
    std::uint64_t requested{}, applied{}, failed{}, cancelled{}, replaced{}, stale{};
    std::uint64_t started{}, finished{}, peakFlight{}, peakPending{};
};

class DeviceRefresh {
public:
    DeviceRefresh(ui::TableView& table, ui::SortFilterProxyModel& proxy, ui::StatusBar& status, LoadSource start)
        : table_(table), proxy_(proxy), status_(status), start_(std::move(start)) {
        timer_.timeout.connect([this] { collect(); });
    }

    void rebind() {
        ++binding_;
        invalidate(false);
        status_.setRightText({});
    }

    void edited() {
        if (current_ && !valid(*current_)) {
            invalidate(false);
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
        if (current_) {
            if (pending_) ++stats_.replaced;
            else ++stats_.stale;
        }
        current_ = Ticket{++stats_.requested, binding_, device.loadRevision, source, device.fields, *key};
        status_.setRightText("Loading...");
        pending_ = true;
        launchPending();
        if (pending_) stats_.peakPending = 1;
    }

    void cancel() {
        if (!current_) return;
        invalidate(true);
        status_.setRightText("Cancelled");
    }

    void collect() {
        for (auto& slot : slots_) {
            if (!slot) continue;
            auto body = slot->job.read();
            if (!body) continue;
            const auto id = slot->id;
            slot.reset();
            ++stats_.finished;
            // Release before applying: changed handlers may pump messages,
            // switch pages, edit a value, or issue a new request.
            if (current_ && id == current_->id) apply(*current_, *body);
            launchPending();
        }
        if (!inFlight()) timer_.stop();
    }

    [[nodiscard]] const RefreshStats& stats() const { return stats_; }
    [[nodiscard]] bool loading() const { return current_.has_value(); }
    [[nodiscard]] bool pending() const { return pending_; }
    [[nodiscard]] std::uint64_t inFlight() const { return stats_.started - stats_.finished; }

private:
    struct Ticket {
        std::uint64_t id, binding, revision;
        std::weak_ptr<Fleet> source;
        std::weak_ptr<ui::UiBindingContext> fields;
        std::string key;
    };

    struct Work {
        std::uint64_t id;
        LoadJob job;
    };

    bool valid(const Ticket& ticket) const {
        const auto source = ticket.source.lock();
        if (!source || source != proxy_.source() || ticket.binding != binding_ ||
            proxy_.rowKey(table_.currentRow()) != ticket.key) return false;
        const int row = source->rowForKey(ticket.key);
        return row >= 0 && source->at(row).fields == ticket.fields.lock() &&
               source->at(row).loadRevision == ticket.revision;
    }

    void invalidate(bool user) {
        if (!current_) return;
        if (user) ++stats_.cancelled;
        else ++stats_.stale;
        const auto id = current_->id;
        current_.reset();
        pending_ = false;
        for (auto& slot : slots_) {
            if (slot && slot->id == id && slot->job.cancel) slot->job.cancel();
        }
    }

    void launchPending() {
        if (!pending_) return;
        if (!valid(*current_)) {
            invalidate(false);
            status_.setRightText({});
            return;
        }
        for (auto& slot : slots_) {
            if (slot) continue;
            pending_ = false;
            try {
                slot.emplace(Work{current_->id, start_(current_->key)});
            } catch (const std::system_error&) {
                // Thread creation can fail before any work exists to collect.
                current_.reset();
                ++stats_.failed;
                status_.setRightText("Refresh failed");
                return;
            }
            ++stats_.started;
            stats_.peakFlight = std::max(stats_.peakFlight, inFlight());
            if (!timer_.isActive()) timer_.start(std::chrono::milliseconds{16});
            return;
        }
    }

    void apply(Ticket ticket, std::string_view body) {
        if (!valid(ticket)) {
            edited();
            return;
        }
        current_.reset();
        const auto fields = ticket.fields.lock();
        int value = 0;
        const auto end = body.data() + body.size();
        const auto parsed = std::from_chars(body.data(), end, value);
        const bool ok = parsed.ec == std::errc{} && parsed.ptr == end && value >= 0 && value <= 100 &&
                        fields && fields->set("load", std::to_string(value)).has_value();
        if (ok) ++stats_.applied;
        else ++stats_.failed;
        if (binding_ == ticket.binding && stats_.requested == ticket.id)
            status_.setRightText(ok ? "Updated" : "Refresh failed");
    }

    ui::TableView& table_;
    ui::SortFilterProxyModel& proxy_;
    ui::StatusBar& status_;
    LoadSource start_;
    RefreshStats stats_;
    std::uint64_t binding_{};
    std::optional<Ticket> current_;
    bool pending_ = false;
    std::array<std::optional<Work>, 2> slots_;
    ui::Timer timer_;
};
}  // namespace devices
