#include <cstdio>

import std;
import aurora;

#include "aurora_test.inc"

// Unit tests for the moc-free Signal/Connection implementation.
//
// Semantics under test:
//  - Connection is a discardable Qt-style handle: dropping it does NOT
//    disconnect the slot; disconnect() is explicit.
//  - ScopedConnection is the RAII wrapper that disconnects on destruction.
//  - Emit uses a snapshot, so slots may connect/disconnect while emitting.



namespace {

using aurora::Connection;
using aurora::ScopedConnection;
using aurora::Signal;

}  // namespace

TEST_CASE("signal.connect_and_emit") {
    Signal<void()> signal;
    int calls = 0;
    Connection connection = signal.connect([&calls] { ++calls; });
    CHECK(connection.connected());
    CHECK_EQ(signal.size(), std::size_t{1});
    CHECK(!signal.empty());

    signal.emit();
    signal.emit();
    CHECK_EQ(calls, 2);

    connection.disconnect();
    CHECK(!connection.connected());
    signal.emit();
    CHECK_EQ(calls, 2);
    CHECK(signal.empty());
}

TEST_CASE("signal.discarded_connection_still_emits") {
    Signal<void()> signal;
    int calls = 0;
    // Qt style: dropping the returned Connection must NOT disconnect the slot.
    signal.connect([&calls] { ++calls; });
    CHECK_EQ(signal.size(), std::size_t{1});

    signal.emit();
    CHECK_EQ(calls, 1);
    signal.emit();
    CHECK_EQ(calls, 2);
}

TEST_CASE("signal.slot_order") {
    Signal<void()> signal;
    std::vector<int> order;
    signal.connect([&order] { order.push_back(1); });
    signal.connect([&order] { order.push_back(2); });
    signal.connect([&order] { order.push_back(3); });
    CHECK_EQ(signal.size(), std::size_t{3});

    signal.emit();
    REQUIRE(order.size() == 3);
    CHECK_EQ(order[0], 1);
    CHECK_EQ(order[1], 2);
    CHECK_EQ(order[2], 3);
}

TEST_CASE("signal.arguments_are_forwarded") {
    Signal<void(int, const std::string&)> signal;
    int received_number = 0;
    std::string received_text;
    signal.connect([&](int number, const std::string& text) {
        received_number = number;
        received_text = text;
    });

    signal(7, std::string("seven"));
    CHECK_EQ(received_number, 7);
    CHECK_EQ(received_text, std::string("seven"));
}

TEST_CASE("signal.disconnect_stops_callbacks") {
    Signal<void()> signal;
    int first_calls = 0;
    int second_calls = 0;
    Connection first = signal.connect([&first_calls] { ++first_calls; });
    signal.connect([&second_calls] { ++second_calls; });

    signal.emit();
    CHECK_EQ(first_calls, 1);
    CHECK_EQ(second_calls, 1);

    first.disconnect();
    signal.emit();
    CHECK_EQ(first_calls, 1);
    CHECK_EQ(second_calls, 2);
}

TEST_CASE("signal.scoped_connection_raii") {
    Signal<void()> signal;
    int calls = 0;
    {
        ScopedConnection scoped(signal.connect([&calls] { ++calls; }));
        CHECK(scoped.connected());
        signal.emit();
        CHECK_EQ(calls, 1);
    }
    // ScopedConnection disconnects on destruction.
    CHECK_EQ(signal.size(), std::size_t{0});
    signal.emit();
    CHECK_EQ(calls, 1);
}

TEST_CASE("signal.scoped_connection_explicit_disconnect") {
    Signal<void()> signal;
    int calls = 0;
    ScopedConnection scoped(signal.connect([&calls] { ++calls; }));
    CHECK(scoped.connected());

    scoped.disconnect();
    CHECK(!scoped.connected());
    signal.emit();
    CHECK_EQ(calls, 0);

    // A moved-from ScopedConnection must not disconnect the new owner.
    ScopedConnection other(signal.connect([&calls] { ++calls; }));
    ScopedConnection moved = std::move(other);
    signal.emit();
    CHECK_EQ(calls, 1);
    CHECK(moved.connected());
}

TEST_CASE("signal.connection_move_semantics") {
    Signal<void()> signal;
    int calls = 0;
    Connection original = signal.connect([&calls] { ++calls; });
    CHECK(original.connected());

    Connection moved = std::move(original);
    CHECK(moved.connected());
    CHECK(!original.connected());

    // Moving the handle does not affect the connection.
    signal.emit();
    CHECK_EQ(calls, 1);

    moved.disconnect();
    signal.emit();
    CHECK_EQ(calls, 1);
}

TEST_CASE("signal.slot_disconnects_itself") {
    Signal<void()> signal;
    int calls = 0;
    Connection connection;
    connection = signal.connect([&] {
        ++calls;
        connection.disconnect();
    });

    signal.emit();
    CHECK_EQ(calls, 1);
    signal.emit();
    CHECK_EQ(calls, 1);
    CHECK(signal.empty());
}

TEST_CASE("signal.slot_disconnects_other_slot") {
    Signal<void()> signal;
    int first_calls = 0;
    int second_calls = 0;
    Connection second;
    signal.connect([&] {
        ++first_calls;
        second.disconnect();
    });
    second = signal.connect([&second_calls] { ++second_calls; });

    signal.emit();
    CHECK_EQ(first_calls, 1);
    CHECK_EQ(second_calls, 0);
    CHECK(!second.connected());

    signal.emit();
    CHECK_EQ(first_calls, 2);
    CHECK_EQ(second_calls, 0);
}

TEST_CASE("signal.connect_during_emit_affects_next_emit_only") {
    Signal<void()> signal;
    std::vector<int> order;
    int late_calls = 0;
    Connection late_connection;
    signal.connect([&] {
        order.push_back(1);
        // Connect only once: re-assigning would disconnect the late slot before
        // it gets its turn in the current snapshot.
        if (!late_connection.connected()) {
            late_connection = signal.connect([&late_calls] { ++late_calls; });
        }
    });
    signal.connect([&order] { order.push_back(2); });

    signal.emit();
    // Snapshotted slot list: the slot added during emission must not run now.
    CHECK_EQ(late_calls, 0);
    REQUIRE(order.size() == 2);
    CHECK_EQ(order[0], 1);
    CHECK_EQ(order[1], 2);

    signal.emit();
    CHECK_EQ(late_calls, 1);
}

TEST_CASE("signal.move_only_lambda") {
    Signal<void()> signal;
    auto payload = std::make_unique<int>(42);
    int observed = 0;
    signal.connect([captured = std::move(payload), &observed] { observed += *captured; });
    CHECK(payload == nullptr);

    signal.emit();
    CHECK_EQ(observed, 42);
}

TEST_CASE("signal.disconnect_all") {
    Signal<void()> signal;
    int calls = 0;
    Connection first = signal.connect([&calls] { ++calls; });
    Connection second = signal.connect([&calls] { ++calls; });
    CHECK_EQ(signal.size(), std::size_t{2});

    signal.disconnectAll();
    CHECK(signal.empty());
    signal.emit();
    CHECK_EQ(calls, 0);
    CHECK(!first.connected());
    CHECK(!second.connected());
}

TEST_CASE("signal.connection_outlives_signal") {
    // A Connection kept alive after its Signal is destroyed must be harmless.
    Connection connection;
    int calls = 0;
    {
        Signal<void()> signal;
        connection = signal.connect([&calls] { ++calls; });
        CHECK(connection.connected());
    }
    CHECK(!connection.connected());
    CHECK_EQ(calls, 0);
    connection.disconnect();  // must not crash
}

TEST_CASE("signal.p25.quiet_signal_releases_scoped_captures_without_an_emit") {
    Signal<void()> quiet;
    int retained = 0;
    for (int i = 0; i < 1024; ++i) {
        auto page = std::make_shared<int>(i);
        std::weak_ptr<int> weak = page;
        {
            ScopedConnection scoped = quiet.connect([page] { (void)*page; });
            page.reset();
        }
        if (!weak.expired()) ++retained;
    }
    CHECK_EQ(retained, 0);
    CHECK(quiet.empty());
}

TEST_CASE("signal.p25.disconnect_all_while_emitting_preserves_running_capture") {
    Signal<void()> signal;
    auto page = std::make_shared<int>(42);
    std::weak_ptr<int> weak = page;
    int observed = 0;
    Connection first = signal.connect([&, page] {
        signal.disconnectAll();
        CHECK(!weak.expired());
        observed = *page;
        signal.connect([&] { ++observed; });
    });
    signal.connect([&] { observed = -1; });
    page.reset();
    signal.emit();
    CHECK_EQ(observed, 42);
    CHECK(!first.connected());
    CHECK(weak.expired());
    signal.emit();
    CHECK_EQ(observed, 43);
}
