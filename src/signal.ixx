export module aurora.core:signal;

import std;

export {
// Lightweight, moc-free signal/slot implementation.
//
// Design notes:
//  - UI code is single threaded; Signal is not thread safe by design.
//  - Slots are std::move_only_function so move-only captures work (C++23).
//  - ScopedConnection disconnects on destruction. Connection is a borrowed token. Disconnecting from inside a slot is safe.
//  - Emit uses a snapshot so slots may connect/disconnect during emission.

namespace aurora {

namespace detail {
// A nested message pump can run ordinary callbacks, but it must not destroy
// the widget that is still dispatching an event or emitting a signal.
// A depth counter also covers synchronous input and directly emitted signals.
class DispatchScope {
public:
    DispatchScope() noexcept { ++depth_; }
    DispatchScope(const DispatchScope&) = delete;
    DispatchScope& operator=(const DispatchScope&) = delete;
    ~DispatchScope() { --depth_; }
    static bool active() noexcept { return depth_ != 0; }

private:
    static inline thread_local unsigned depth_ = 0;
};

struct SlotState {
    bool alive = true;
    virtual ~SlotState() = default;
    virtual void deactivate() { alive = false; }
};
}  // namespace detail

template <typename Signature>
class Signal;

// Discardable handle to a signal/slot connection, Qt style: dropping the
// handle does NOT disconnect. Call disconnect() explicitly, let the Signal be
// destroyed, or wrap it in ScopedConnection for RAII semantics.
class Connection {
public:
    Connection() = default;
    Connection(const Connection&) = delete;
    Connection& operator=(const Connection&) = delete;

    Connection(Connection&& other) noexcept : state_(std::move(other.state_)) {}
    Connection& operator=(Connection&& other) noexcept {
        if (this != &other) {
            state_ = std::move(other.state_);
        }
        return *this;
    }
    ~Connection() = default;

    void disconnect() {
        // Releasing a capture may destroy the object containing this handle.
        auto token = std::move(state_);
        if (auto state = token.lock()) state->deactivate();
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

// RAII connection: disconnects on destruction. Move-only.
class ScopedConnection {
public:
    ScopedConnection() = default;
    // Intentionally implicit so `scoped = signal.connect(...)` works.
    ScopedConnection(Connection connection) : connection_(std::move(connection)) {}
    ScopedConnection(const ScopedConnection&) = delete;
    ScopedConnection& operator=(const ScopedConnection&) = delete;
    ScopedConnection(ScopedConnection&& other) noexcept : connection_(std::move(other.connection_)) {}
    ScopedConnection& operator=(ScopedConnection&& other) noexcept {
        if (this != &other) {
            connection_.disconnect();
            connection_ = std::move(other.connection_);
        }
        return *this;
    }
    ~ScopedConnection() { connection_.disconnect(); }

    void disconnect() { connection_.disconnect(); }
    [[nodiscard]] bool connected() const { return connection_.connected(); }

private:
    Connection connection_;
};

template <typename... Args>
class Signal<void(Args...)> {
public:
    Signal() : impl_(std::make_shared<Impl>()) {}
    Signal(const Signal&) = delete;
    Signal& operator=(const Signal&) = delete;
    Signal(Signal&&) noexcept = default;
    Signal& operator=(Signal&&) noexcept = default;
    ~Signal() = default;

    Connection connect(std::move_only_function<void(Args...)> slot) {
        auto state = std::make_shared<Slot>();
        state->callback = std::move(slot);
        auto owner = impl();
        state->owner = owner;
        owner->slots.push_back(state);
        return Connection(std::weak_ptr<detail::SlotState>(state));
    }

    void emit(Args... args) const {
        // Keep the implementation alive even if emitting this signal destroys
        // the object that owns it (a slot may destroy its own widget).
        const std::shared_ptr<Impl> state = impl_;
        if (!state || state->slots.empty()) {
            return;
        }
        detail::DispatchScope dispatch;
        // Snapshot: a slot may connect or disconnect slots while we iterate.
        const std::vector<std::shared_ptr<Slot>> snapshot = state->slots;
        for (const auto& slot : snapshot) {
            if (slot && slot->alive && slot->callback) {
                slot->callback(args...);
            }
        }
        std::erase_if(state->slots, [](const std::shared_ptr<Slot>& slot) {
            return !slot || !slot->alive || !slot->callback;
        });
    }

    void operator()(Args... args) const { emit(std::forward<Args>(args)...); }

    void disconnectAll() {
        if (!impl_) {
            return;
        }
        // Detach the whole list before any capture can run its destructor.
        std::vector<std::shared_ptr<Slot>> detached;
        detached.swap(impl_->slots);
        for (auto& slot : detached) slot->alive = false;
    }

    [[nodiscard]] std::size_t size() const {
        if (!impl_) {
            return 0;
        }
        std::size_t count = 0;
        for (const auto& slot : impl_->slots) {
            if (slot && slot->alive && slot->callback) {
                ++count;
            }
        }
        return count;
    }

    [[nodiscard]] bool empty() const { return size() == 0; }

private:
    struct Slot;
    struct Impl {
        std::vector<std::shared_ptr<Slot>> slots;
    };

    struct Slot final : detail::SlotState {
        std::move_only_function<void(Args...)> callback;
        std::weak_ptr<Impl> owner;

        void deactivate() override {
            if (!alive) return;
            alive = false;
            // A quiet signal may never emit again. Unlink now. The current
            // Connection::disconnect and any active snapshots keep us alive.
            if (auto state = owner.lock()) {
                std::erase_if(state->slots, [this](const auto& slot) { return slot.get() == this; });
            }
        }
    };

    [[nodiscard]] std::shared_ptr<Impl> impl() {
        if (!impl_) {
            impl_ = std::make_shared<Impl>();
        }
        return impl_;
    }

    std::shared_ptr<Impl> impl_;
};

}  // namespace aurora
}  // export
