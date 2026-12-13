#include <windows.h>
#include <cstdio>
import std;
import aurora;

#include "events.inc"

namespace events {

void click(ui::Window& window, ui::Widget& button) {
    const auto point = button.mapToWindow({20, 12});
    window.dispatchMousePress(point);
    window.dispatchMouseRelease(point);
}

void removal(ui::Application& app, Trace& t, std::string_view mode) {
    ui::Window owner(ui::WindowOptions{});
    auto& panel = owner.content();
    auto& button = panel.emplaceChild<ObserverButton>(t);
    button.setGeometry({10, 10, 140, 36});
    int callbacks = 0;
    int ordinary = 0;
    button.clicked.connect([&] {
        ++callbacks;
        t.mark("click.enter", &owner);
        button.deleteLater();
        if (mode != "click") {
            button.deleteLater();
            app.post([&] {
                ++ordinary;
                t.mark("ordinary", &owner);
            });
            if (mode == "modal") {
                ui::Dialog dialog("P28", {260, 140});
                ui::Timer close;
                close.setSingleShot(true);
                close.timeout.connect([&] {
                    t.mark("timer.close", &dialog);
                    t.check(dialog.isModal() && dialog.isVisible(), "dialog running");
                    dialog.accept();
                });
                close.start(15ms);
                t.check(dialog.exec(&owner) == ui::DialogResult::Accepted, "modal result");
            } else {
                (void)app.processEvents();
            }
            t.check(ordinary == 1, "ordinary post in nested pump");
        }
        t.mark("click.return", &owner);
        t.check(!t.destroyed, "destroyed inside signal");
    });
    if (mode == "prequeued") button.deleteLater();
    click(owner, button);
    t.mark("input.return", &owner);
    t.check(callbacks == 1 && !t.destroyed && panel.childCount() == 1, "alive through dispatch");
    (void)app.processEvents();
    t.check(t.destroyed == 1 && panel.childCount() == 0, "one eventual destruction");
    t.check(!owner.focusWidget(), "focus cleared");
}

void ownership(ui::Application& app, Trace& t, std::string_view mode) {
    ui::Window owner(ui::WindowOptions{});
    auto& a = owner.content().emplaceChild<ui::Panel>();
    auto& b = owner.content().emplaceChild<ui::Panel>();
    auto child = std::make_unique<ObserverButton>(t);
    auto* const original = child.get();
    ui::Panel* parent = &a;
    if (mode.starts_with("unowned")) {
        child->deleteLater();
        t.mark("unowned.request", &owner);
        if (mode == "unowned-pump") (void)app.processEvents();
        a.addChild(std::move(child));
    } else {
        a.addChild(std::move(child));
        original->deleteLater();
        auto taken = a.takeChild(*original);
        t.mark("detach", &owner);
        if (mode == "detached") (void)app.processEvents();
        if (mode == "transfer") parent = &b;
        parent->addChild(std::move(taken));
    }
    (void)app.processEvents();
    t.mark("pump.return", &owner);
    t.check(!t.destroyed && parent->childCount() == 1, "old request followed a new attachment");
    if (t.destroyed) return;
    original->deleteLater();
    original->deleteLater();
    (void)app.processEvents();
    t.check(t.destroyed == 1 && !parent->childCount(), "new attachment accepts deletion");
}

struct Immediate final : ui::Widget {
    ui::Application& app;
    Trace& trace;
    int& calls;
    Immediate(ui::Application& a, Trace& t, int& count) : app(a), trace(t), calls(count) {
        setFocusPolicy(ui::FocusPolicy::StrongFocus);
    }
    void handle() {
        // Use local observers even if the old SDK destroys this widget.
        Trace& record = trace;
        ++calls;
        record.mark("input.enter");
        deleteLater();
        (void)app.processEvents();
        record.check(!record.destroyed, "retired inside input");
        record.mark("input.leaving");
    }
    void mouseReleaseEvent(ui::MouseEvent& event) override { event.accept(); handle(); }
    void keyPressEvent(ui::KeyEvent& event) override { event.accept(); handle(); }
    ~Immediate() override { ++trace.destroyed; trace.mark("input.destroy"); }
};

void dispatching(ui::Application& app, Trace& t, std::string_view mode) {
    int calls = 0;
    ui::Window window(ui::WindowOptions{});
    auto& target = window.content().emplaceChild<Immediate>(app, t, calls);
    target.setGeometry({0, 0, 180, 60});
    target.setFocus();
    auto enter = [&] {
        t.mark("callback.enter", &window);
        ++calls;
        target.deleteLater();
        (void)app.processEvents();
        t.mark("callback.return", &window);
        t.check(!t.destroyed, "retired inside callback");
    };
    if (mode == "signal" || mode == "outer-signal") {
        ui::Signal<void()> signal, outer;
        signal.connect(enter);
        outer.connect([&] {
            signal.emit();
            (void)app.processEvents();
            t.check(!t.destroyed, "retired inside outer signal");
        });
        if (mode == "signal") signal.emit();
        else outer.emit();
    } else if (mode == "timer") {
        ui::Timer timer;
        timer.setSingleShot(true);
        timer.timeout.connect([&] { enter(); app.quit(); });
        timer.start(10ms);
        t.check(app.run() == 0, "timer run");
    } else if (mode == "native") {
        auto hwnd = static_cast<HWND>(window.nativeHandle());
        ::SendMessageW(hwnd, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(10, 10));
        ::SendMessageW(hwnd, WM_LBUTTONUP, 0, MAKELPARAM(10, 10));
    } else if (mode == "key") {
        window.dispatchKeyPress(ui::Key::Enter);
    } else {
        click(window, target);
    }
    (void)app.processEvents();
    t.check(calls == 1 && t.destroyed == 1, "handler and destructor each run once");
    t.check(!window.focusWidget() && ::GetCapture() != window.nativeHandle(), "no stale focus or mouse capture");
}

}  // namespace events
