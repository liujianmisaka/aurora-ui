// UI-thread scheduler for replaceable sample reads. The queue outlives all
// channels. Running jobs own values/handles only, never a panel or widget.
export module device_reads;

import std;
import aurora;

export namespace devices {
struct LoadJob {
    std::function<std::optional<std::string>()> read;
    std::function<void()> cancel;
};
using LoadSource = std::function<LoadJob(std::string_view)>;

struct RefreshStats {
    std::uint64_t requested{}, applied{}, failed{}, cancelled{}, replaced{}, stale{};
    std::uint64_t started{}, finished{}, peakFlight{}, peakPending{};
};

struct ReadEvent {
    std::uint64_t channel, intent, work;
    std::string_view action;
};

class ReadChannel;

class ReadQueue {
    friend class ReadChannel;
    using Start = std::function<LoadJob()>;
    using Check = std::function<bool()>;
    using Apply = std::function<bool(std::string_view)>;

    struct State {
        std::uint64_t number{}, work{};
        RefreshStats stats;
        Apply apply;
        bool pending = false;
    };
    struct Waiting {
        std::shared_ptr<State> state;
        Start start;
        Check valid;
    };
    struct Running {
        std::shared_ptr<State> state;
        std::uint64_t intent, work;
        LoadJob job;
        Check valid;
    };

public:
    ReadQueue() {
        timer_.timeout.connect([this] { collect(); });
    }
    ~ReadQueue() { stop(); }
    ReadQueue(const ReadQueue&) = delete;
    ReadQueue& operator=(const ReadQueue&) = delete;

    [[nodiscard]] std::size_t pending() const { return waiting_.size(); }
    [[nodiscard]] std::size_t inFlight() const {
        return static_cast<std::size_t>(std::count_if(slots_.begin(), slots_.end(),
            [](const auto& slot){ return slot.has_value(); }));
    }

    // Optional synchronous measurement hook. Observers must not re-enter the queue.
    std::function<void(ReadEvent)> trace;

    void collect() {
        for (auto& slot : slots_) {
            if (!slot) continue;
            auto body = slot->job.read();
            if (!body) continue;
            const auto state = slot->state;
            const auto intent = slot->intent;
            const auto work = slot->work;
            auto valid = std::move(slot->valid);
            slot.reset();
            ++state->stats.finished;
            if (trace) trace({state->number, intent, work, "finished"});
            // A setter may change pages or recursively pump messages.
            // Recheck after transport completion. Stale results have no success/failure callback.
            if (intent == state->stats.requested && state->apply) {
                const bool current = valid();
                if (intent == state->stats.requested && state->apply) {
                    if (current) complete(*state, *body);
                    else cancel(*state, false);
                }
            }
            launch();
        }
        if (!inFlight()) timer_.stop();
    }

    void stop() {
        if (std::exchange(stopped_, true)) return;
        while (!waiting_.empty()) {
            auto state = waiting_.front().state;
            cancel(*state, false);
        }
        for (auto& slot : slots_) {
            if (!slot) continue;
            auto& state = *slot->state;
            if (slot->intent == state.stats.requested && state.apply) cancel(state, false);
            else if (slot->job.cancel) std::exchange(slot->job.cancel, {})();
        }
    }

private:
    void event(const State& state, std::string_view name) const {
        if (trace) trace({state.number, state.stats.requested, state.work, name});
    }

    void cancel(State& state, bool user) {
        if (!state.apply) return;
        state.apply = {};
        if (user) ++state.stats.cancelled;
        else ++state.stats.stale;
        event(state, user ? "cancelled" : "stale");
        if (state.pending) {
            std::erase_if(waiting_, [&](const auto& item){return item.state.get() == &state;});
            state.pending = false;
        }
        for (auto& slot : slots_) {
            if (slot && slot->state.get() == &state && slot->intent == state.stats.requested &&
                slot->job.cancel) std::exchange(slot->job.cancel, {})();
        }
    }

    void submit(std::shared_ptr<State> state, Start start, Check valid, Apply apply) {
        auto& s = state->stats;
        if (state->apply) {
            if (state->pending) ++s.replaced;
            else ++s.stale;
            event(*state, state->pending ? "replaced" : "stale");
        }
        ++s.requested;
        state->work = 0;
        state->apply = std::move(apply);
        event(*state, "requested");
        if (stopped_) {
            complete(*state, {});
            return;
        }
        Waiting next{state, std::move(start), std::move(valid)};
        if (state->pending) {
            // Retain the original place even when the key changes.
            for (auto& entry : waiting_) {
                if (entry.state == state) {
                    entry = std::move(next);
                    return;
                }
            }
        }
        state->pending = true;
        waiting_.push_back(std::move(next));
        launch();
        if (state->pending) s.peakPending = 1;
    }

    void complete(State& state, std::string_view body) {
        const auto intent = state.stats.requested;
        const auto work = state.work;
        auto apply = std::exchange(state.apply, {});
        const bool ok = apply(body);
        if (ok) ++state.stats.applied;
        else ++state.stats.failed;
        if (trace) trace({state.number, intent, work, ok ? "applied" : "failed"});
    }

    void launch() {
        while (!waiting_.empty()) {
            auto slot = std::find_if(slots_.begin(), slots_.end(), [](const auto& item){ return !item; });
            if (slot == slots_.end()) return;
            auto next = std::move(waiting_.front());
            waiting_.pop_front();
            auto& state = *next.state;
            state.pending = false;
            if (!next.valid()) {
                cancel(state, false);
                continue;
            }
            LoadJob job;
            try {
                job = next.start();
            } catch (const std::system_error&) {
                // No worker exists. Let the next channel use the free slot.
                complete(state, {});
                continue;
            }
            auto& s = state.stats;
            state.work = ++serial_;
            slot->emplace(Running{next.state, s.requested, state.work, std::move(job), std::move(next.valid)});
            ++s.started;
            s.peakFlight = std::max(s.peakFlight, s.started - s.finished);
            event(state, "started");
            if (!timer_.isActive()) timer_.start(std::chrono::milliseconds{16});
        }
    }

    std::uint64_t channel_{}, serial_{};
    bool stopped_ = false;
    std::deque<Waiting> waiting_;
    std::array<std::optional<Running>, 2> slots_;
    aurora::Timer timer_;
};

class ReadChannel {
public:
    explicit ReadChannel(ReadQueue& queue) : queue_(queue) {
        state_->number = ++queue_.channel_;
    }
    ~ReadChannel() { invalidate(); }
    ReadChannel(const ReadChannel&) = delete;
    ReadChannel& operator=(const ReadChannel&) = delete;

    void submit(ReadQueue::Start start, ReadQueue::Check valid, ReadQueue::Apply apply) {
        queue_.submit(state_, std::move(start), std::move(valid), std::move(apply));
    }
    void invalidate() { queue_.cancel(*state_, false); }
    void cancel() { queue_.cancel(*state_, true); }
    void collect() { queue_.collect(); }
    [[nodiscard]] std::uint64_t number() const { return state_->number; }
    [[nodiscard]] bool pending() const { return state_->pending; }
    [[nodiscard]] bool loading() const { return static_cast<bool>(state_->apply); }
    [[nodiscard]] const RefreshStats& stats() const { return state_->stats; }
    [[nodiscard]] std::uint64_t inFlight() const { return stats().started - stats().finished; }
private:
    ReadQueue& queue_;
    std::shared_ptr<ReadQueue::State> state_ = std::make_shared<ReadQueue::State>();
};
}  // namespace devices
