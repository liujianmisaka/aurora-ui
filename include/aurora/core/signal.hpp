// Lightweight, moc-free signal/slot implementation.
//
// Design notes:
//  - UI code is single threaded; Signal is not thread safe by design.
//  - Slots are std::move_only_function so move-only captures work (C++23).
//  - Connection is an RAII handle. Disconnecting from inside a slot is safe.
//  - Emit uses a snapshot so slots may connect/disconnect during emission.
#pragma once

#include <cstddef>
#include <functional>
#include <memory>
#include <utility>
#include <vector>

namespace aurora {

namespace detail {
struct SlotState {
    bool alive = true;
    virtual ~SlotState() = default;
    virtual void deactivate() { alive = false; }
};
}  // namespace detail

template <typename Signature>
class Signal;

class Connection {
public:
    Connection() = default;
    Connection(const Connection&) = delete;
    Connection& operator=(const Connection&) = delete;

    Connection(Connection&& other) noexcept : state_(std::move(other.state_)) {}
    Connection& operator=(Connection&& other) noexcept {
        if (this != &other) {
            disconnect();
            state_ = std::move(other.state_);
        }
        return *this;
    }
    ~Connection() { disconnect(); }

    void disconnect() {
        if (auto state = state_.lock()) {
            state->deactivate();
        }
        state_.reset();
    }

    [[nodiscard]] bool connected() const {
        const auto state = state_.lock();
        return state != nullptr && state->alive;
    }

private:
    template <typename Signature>
    friend class Signal;

    explicit Connection(std::weak_ptr<detail::SlotState> state) : state_(std::move(state)) {}

    std::weak_ptr<detail::SlotState> state_;
};

template <typename... Args>
class Signal<void(Args...)> {
public:
    Signal() = default;
    Signal(const Signal&) = delete;
    Signal& operator=(const Signal&) = delete;
    Signal(Signal&&) noexcept = default;
    Signal& operator=(Signal&&) noexcept = default;
    ~Signal() = default;

    Connection connect(std::move_only_function<void(Args...)> slot) {
        auto state = std::make_shared<Slot>();
        state->callback = std::move(slot);
        slots_.push_back(state);
        return Connection(std::weak_ptr<detail::SlotState>(state));
    }

    // Convenience overload for plain function pointers.
    Connection connect(void (*function)(Args...)) {
        return connect(std::move_only_function<void(Args...)>(function));
    }

    void emit(Args... args) const {
        if (slots_.empty()) {
            return;
        }
        // Snapshot: a slot may connect or disconnect slots while we iterate.
        const std::vector<std::shared_ptr<Slot>> snapshot = slots_;
        for (const auto& slot : snapshot) {
            if (slot && slot->alive && slot->callback) {
                slot->callback(args...);
            }
        }
        std::erase_if(slots_, [](const std::shared_ptr<Slot>& slot) {
            return !slot || !slot->alive || !slot->callback;
        });
    }

    void operator()(Args... args) const { emit(std::forward<Args>(args)...); }

    void disconnectAll() {
        for (auto& slot : slots_) {
            if (slot) {
                slot->deactivate();
            }
        }
        slots_.clear();
    }

    [[nodiscard]] std::size_t size() const {
        std::size_t count = 0;
        for (const auto& slot : slots_) {
            if (slot && slot->alive && slot->callback) {
                ++count;
            }
        }
        return count;
    }

    [[nodiscard]] bool empty() const { return size() == 0; }

private:
    struct Slot final : detail::SlotState {
        std::move_only_function<void(Args...)> callback;

        void deactivate() override {
            alive = false;
            callback = nullptr;
        }
    };

    mutable std::vector<std::shared_ptr<Slot>> slots_;
};

}  // namespace aurora

