#include <windows.h>
#include <cstdio>
import std;
import aurora;

#include "events.inc"

namespace events {

// Only the rescue timer issues a second request. Treat it as a failure, even
// when the outer loop eventually returns. CTest supplies the hard timeout.
void quitting(ui::Application& app, Trace& t, std::string_view mode) {
    ui::Window main(ui::WindowOptions{});
    int exits = 0;
    app.aboutToQuit.connect([&] { t.mark("aboutToQuit", &main, ++exits); });
    if (mode == "quit-standalone") {
        app.quit(37);
        (void)app.processEvents();
        t.check(app.exitCode() == 37 && exits == 0, "standalone exit code");
        MSG msg{};
        t.check(!::PeekMessageW(&msg, nullptr, WM_QUIT, WM_QUIT, PM_NOREMOVE), "no sticky quit");
        int sent = 0;
        app.post([&] { ++sent; });
        (void)app.processEvents();
        t.check(sent == 1, "manual pump usable after quit");
        return;
    }
    ui::Timer rescue;
    rescue.setSingleShot(true);
    rescue.timeout.connect([&] {
        t.mark("RESCUE.quit", &main);
        t.check(false, "lost quit request");
        app.quit(95);
    });
    rescue.start(1400ms);
    int levels = 0;
    auto request = [&] {
        t.mark("quit.request", &main, 37);
        app.quit(37);
        if (mode == "quit-manual" || mode == "quit-cascade") {
            (void)app.processEvents();
            t.mark("manual.return", &main, app.exitCode());
        }
    };
    auto nested = [&](auto& self, ui::Window& owner, int depth) -> void {
        ui::Dialog dialog("P28 quit", {260, 140});
        ui::Timer step;
        step.setSingleShot(true);
        step.timeout.connect([&] {
            t.check(dialog.isModal(), "entered modal");
            t.mark("modal.enter", &dialog, ++levels);
            if (depth > 1) self(self, dialog, depth - 1);
            else request();
        });
        step.start(10ms);
        (void)dialog.exec(&owner);
        t.mark("modal.return", &dialog);
    };
    const int expected = mode == "quit-modal" ? 1 :
                         (mode == "quit-double" || mode == "quit-cascade") ? 2 : 0;
    app.post([&] {
        t.mark("post.enter", &main);
        if (expected) nested(nested, main, expected);
        else request();
        t.mark("post.return", &main);
    });
    const int code = app.run();
    t.mark("run.return", &main, code);
    t.check(code == 37 && levels == expected && exits == 1 && !app.isRunning(), "single exit with original code");
}

void posting(ui::Application& app, Trace& t, bool worker) {
    ui::Window main(ui::WindowOptions{});
    ui::Dialog dialog("Posted", {260, 140});
    std::string order;
    ui::Timer rescue, start;
    rescue.setSingleShot(true);
    rescue.timeout.connect([&] {
        t.mark("RESCUE.modal", &dialog);
        t.check(false, "closing task unavailable in modal");
        dialog.reject();
    });
    start.setSingleShot(true);
    start.timeout.connect([&] {
        t.mark("worker.launch", &dialog);
        std::jthread post([&] {
            app.post([&] {
                order += 'C';
                t.mark("C", &dialog);
                t.check(t.thread == ::GetCurrentThreadId() && dialog.isModal(), "background delivery");
                dialog.accept();
            });
        });
    });
    app.post([&] {
        order += 'A';
        t.mark("A.enter", &main);
        if (worker) start.start(15ms);
        rescue.start(1200ms);
        auto result = dialog.exec(&main);
        rescue.stop();
        t.mark("A.return", &main);
        t.check(result == ui::DialogResult::Accepted, "accepted before returning");
        order += 'R';
        app.quit();
    });
    app.post([&] {
        order += 'B';
        t.mark("B", &dialog);
        t.check(dialog.isModal(), "second task inside modal");
        if (!worker) dialog.accept();
    });
    t.check(app.run() == 0, "normal exit");
    t.mark(order);
    t.check(order == (worker ? "ABCR" : "ABR"), "start order");
}

void owners(Trace& t, std::string_view mode) {
    ui::Window owner(ui::WindowOptions{});
    auto wnd = static_cast<HWND>(owner.nativeHandle());
    ui::Dialog first("Outer", {260, 140});
    if (mode == "owner-disabled") ::EnableWindow(wnd, FALSE);
    ui::Timer enter;
    enter.setSingleShot(true);
    enter.timeout.connect([&] {
        t.mark("outer.enter", &owner, ::IsWindowEnabled(wnd));
        t.check(!::IsWindowEnabled(wnd), "disabled during outer dialog");
        if (mode != "owner-disabled") {
            ui::Dialog second("Inner", {260, 140});
            ui::Timer close;
            close.setSingleShot(true);
            close.timeout.connect([&] {
                t.mark("inner.enter", &second);
                t.check(!::IsWindowEnabled(wnd), "disabled during inner dialog");
                if (mode == "owner-close") owner.close();
                second.accept();
            });
            close.start(10ms);
            t.check(second.exec(&owner) == ui::DialogResult::Accepted, "inner accepted");
            t.mark("inner.return", &owner, ::IsWindowEnabled(wnd));
            if (mode == "owner-close") t.check(!owner.nativeHandle(), "owner closed inside modal");
            else t.check(!::IsWindowEnabled(wnd), "outer dialog still owns disable");
        }
        first.reject();
    });
    enter.start(10ms);
    t.check(first.exec(&owner) == ui::DialogResult::Rejected, "outer rejected");
    t.mark("outer.return", &owner, ::IsWindowEnabled(wnd));
    if (mode == "owner-close") t.check(!owner.nativeHandle(), "no owner resurrection");
    else t.check(bool(::IsWindowEnabled(wnd)) == (mode != "owner-disabled"), "original owner state");
}

// Isolate the queue pressure to this disposable test thread. Remove only our
// own messages before pumping. No unrelated post may revive a stranded task.
void saturated(ui::Application& app, Trace& t) {
    constexpr UINT filler = WM_APP + 37;
    MSG msg{};
    (void)::PeekMessageW(&msg, nullptr, 0, 0, PM_NOREMOVE);
    int filled = 0;
    while (filled < 20000 && ::PostThreadMessageW(t.thread, filler, 0, 0)) ++filled;
    const bool full = filled < 20000 && ::GetLastError() == ERROR_NOT_ENOUGH_QUOTA;
    int ran = 0;
    app.post([&] { ++ran; });
    int drained = 0;
    while (::PeekMessageW(&msg, nullptr, filler, filler, PM_REMOVE)) ++drained;
    t.mark("saturated", nullptr, filled);
    t.check(full && drained == filled, "reached local thread message quota");
    (void)app.processEvents();
    t.check(ran == 1, "task reachable after wake failure");
}

struct Repost {
    ui::Application& app;
    int& releases;
    int& calls;
    ~Repost() {
        ++releases;
        app.post([&count = calls] { ++count; });
    }
};

void repost(ui::Application& app, Trace& t) {
    int releases = 0, calls = 0;
    std::string order;
    app.post([&, cap = std::make_unique<Repost>(app, releases, calls)] {
        order += 'A';
        app.post([&] { order += 'C'; });
    });
    app.post([&] { order += 'B'; });
    (void)app.processEvents();
    (void)app.processEvents();
    t.mark(order, nullptr, releases);
    t.check(order == "ABC" && calls == 1 && releases == 1, "post from task or capture destructor");
}

void shutdown(Trace& t) {
    int releases = 0, calls = 0;
    {
        ui::Application app("First");
        app.post([&, cap = std::make_unique<Repost>(app, releases, calls)] { ++calls; });
    }
    {
        ui::Application app("Next");
        int fresh = 0;
        app.post([&] { ++fresh; });
        (void)app.processEvents();
        t.check(fresh == 1, "new instance accepts posts");
    }
    t.mark("shutdown.dropped", nullptr, releases);
    t.check(calls == 0 && releases == 1, "pending work destroyed without crossing instances");
}

// Completion still belongs to the original window and receiver. A raw
// reference captured by a post is not a lifetime guarantee.
void completion(ui::Application& app, Trace& t, bool remove) {
    ui::Window owner(ui::WindowOptions{});
    ui::Dialog dialog("Background completion", {260, 140});
    auto& receiver = owner.content().emplaceChild<ObserverButton>(t);
    int calls = 0, tasks = 0;
    ui::Signal<void()> done;
    ui::ScopedConnection link = done.connect([&] {
        ++calls;
        receiver.setText("Finished");
    });
    receiver.destroyed.connect([&] { link.disconnect(); });
    ui::Timer start;
    start.setSingleShot(true);
    start.timeout.connect([&] {
        std::jthread worker([&] {
            app.post([&] {
                t.mark("worker.result", &dialog, ++tasks);
                t.check(dialog.isModal() && t.thread == ::GetCurrentThreadId(), "completion at original UI thread");
                done.emit();
                dialog.accept();
            });
        });
        worker.join();
        if (remove) {
            t.check(owner.content().removeChild(receiver), "receiver removed");
            owner.content().emplaceChild<ui::Button>("Replacement");
        }
    });
    start.start(12ms);
    t.check(dialog.exec(&owner) == ui::DialogResult::Accepted, "worker closes dialog");
    t.check(tasks == 1 && calls == (remove ? 0 : 1), "delivery only to live receiver");
}

}  // namespace events
