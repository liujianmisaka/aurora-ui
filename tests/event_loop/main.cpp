#include <windows.h>
#include <cstdio>
import std;
import aurora;

namespace {
namespace ui = aurora;
using namespace std::chrono_literals;

// No assertion throws through a window procedure. The observer outlives the
// window tree and never reads a possibly destroyed button or editor.
struct Trace {
    const DWORD thread = ::GetCurrentThreadId();
    int seq = 0;
    int failures = 0;
    int destroyed = 0;

    void mark(std::string_view name, const ui::Window* window = nullptr, int value = 0) {
        std::println("seq={} thread={} window={} event={} value={} destroyed={}",
                     ++seq, ::GetCurrentThreadId(), window ? window->nativeHandle() : nullptr,
                     name, value, destroyed);
        std::fflush(stdout);
    }
    void check(bool ok, std::string_view what) {
        if (!ok) {
            ++failures;
            std::println("FAIL {}", what);
            std::fflush(stdout);
        }
    }
};

struct ObserverButton final : ui::Button {
    Trace& trace;
    explicit ObserverButton(Trace& t) : ui::Button("Remove"), trace(t) {}
    ~ObserverButton() override {
        ++trace.destroyed;
        trace.mark("button.destroy");
    }
};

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


struct Site final : ui::ItemModel {
    int writes = 0;
    std::string name = "West";
    int rowCount() const override { return 1; }
    int columnCount() const override { return 1; }
    std::optional<std::string> rowKey(int row) const override {
        if (row == 0) return "ac-1";
        return {};
    }
    std::optional<std::string> data(const ui::ItemIndex& i, ui::ItemRole role) const override {
        if (i.row != 0 || i.column != 0 || (role != ui::ItemRole::Edit && role != ui::ItemRole::Display)) return {};
        return name;
    }
    bool setData(const ui::ItemIndex& i, ui::ItemRole role, std::string next) override {
        if (role != ui::ItemRole::Edit || !data(i, role)) return false;
        ++writes;
        name = std::move(next);
        notifyCellsChanged(i, i);
        return true;
    }
};

void editing(ui::Application& app, Trace& t, std::string_view mode) {
    int committed = 0, rejected = 0, validations = 0;
    auto a = std::make_shared<Site>();
    auto b = std::make_shared<Site>();
    auto proxy = std::make_shared<ui::SortFilterProxyModel>(a);
    ui::Window window(ui::WindowOptions{});
    auto& view = window.content().emplaceChild<ui::TableView>();
    view.setGeometry({0, 0, 300, 150});
    view.setModel(proxy);
    view.setEditable(true);
    auto confirm = [&] {
        ui::Dialog dialog("Confirm edit", {260, 140});
        ui::Timer close;
        close.setSingleShot(true);
        close.timeout.connect([&] {
            t.mark("confirmation", &dialog);
            t.check(!t.destroyed && dialog.isModal(), "editor alive during confirmation");
            if (mode == "table-switch") proxy->setSource(b);
            if (mode == "table-reject" || mode == "table-cancel") dialog.reject();
            else dialog.accept();
        });
        close.start(10ms);
        return dialog.exec(&window) == ui::DialogResult::Accepted;
    };
    view.setCellEditValidator([&](int r, int c, std::string_view value) {
        t.mark("validator.enter", &window, ++validations);
        t.check(r == 0 && c == 0 && proxy->rowKey(r) == "ac-1" && value == "North", "original target");
        const bool accepted = confirm();
        t.mark("validator.return", &window);
        return accepted;
    });
    view.cellEdited.connect([&](int r, int c, std::string value) {
        t.mark("committed", &window, ++committed);
        t.check(r == 0 && c == 0 && value == "North", "commit coordinates");
    });
    view.editRejected.connect([&](int, int) { t.mark("rejected", &window, ++rejected); });
    view.beginEdit(0, 0);
    auto* box = dynamic_cast<ui::TextBox*>(window.focusWidget());
    t.check(box != nullptr, "editor focus");
    if (!box) return;
    box->setText("North");
    box->destroyed.connect([&] { ++t.destroyed; t.mark("editor.destroy", &window); });
    if (mode == "table-cancel") {
        ui::Signal<void()> cancel;
        cancel.connect([&] {
            view.cancelEdit();
            t.check(!confirm(), "cancelled");
        });
        cancel.emit();
    } else if (mode == "table-direct") {
        view.commitEdit();
    } else {
        window.dispatchKeyPress(ui::Key::Enter);
    }
    t.mark("edit.return", &window, a->writes);
    t.check(!t.destroyed, "editor lives through callback");
    t.check(a->writes == (mode == "table-accept" || mode == "table-direct" ? 1 : 0) && b->writes == 0 && b->name == "West", "only original source written");
    t.check(a->name == (mode == "table-accept" || mode == "table-direct" ? "North" : "West"), "original value");
    t.check(validations == (mode != "table-cancel" ? 1 : 0) && committed == a->writes &&
            rejected == (mode == "table-reject" ? 1 : 0), "edit signal counts");
    (void)app.processEvents();
    t.check(t.destroyed == 1 && view.children().empty(), "editor released once");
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


void relatedEditors(ui::Application& app, Trace& t, std::string_view mode) {
    int changes = 0;
    ui::Window window(ui::WindowOptions{});
    auto& tree = window.content().emplaceChild<ui::TreeView>();
    tree.setGeometry({0, 0, 320, 180});
    tree.root().setExpanded(true);
    auto& node = tree.root().addChild("Original");
    tree.refresh();
    tree.setEditable(true);
    auto& grid = window.content().emplaceChild<ui::PropertyGrid>();
    grid.setGeometry({0, 190, 320, 160});
    grid.setProperties({{"", "Site", "Original", "id"}});
    auto& view = window.content().emplaceChild<ui::TableView>();
    view.setGeometry({330, 0, 240, 150});
    auto site = std::make_shared<Site>();
    view.setModel(site);
    view.setEditable(true);
    const bool stale = mode.starts_with("stale-");
    auto changed = [&] {
        t.mark("changed.enter", &window, ++changes);
        if (!stale) {
            ui::Dialog dialog("Edited", {260, 140});
            ui::Timer close;
            close.setSingleShot(true);
            close.timeout.connect([&] {
                t.mark("changed.modal", &dialog);
                t.check(!t.destroyed, "active editor retired in nested modal");
                dialog.accept();
            });
            close.start(10ms);
            t.check(dialog.exec(&window) == ui::DialogResult::Accepted, "editor confirmation");
        }
        t.mark("changed.return", &window);
    };
    tree.nodeRenamed.connect([&](ui::TreeNode* item, const std::string& text) {
        t.check(item == &node && text == "Changed", "tree signal");
        changed();
    });
    grid.valueChanged.connect([&](const std::string& id, const std::string& value) {
        t.check(id == "id" && value == "Changed", "property signal");
        changed();
    });
    view.cellEdited.connect([&](int, int, std::string) { changed(); });
    auto begin = [&] {
        if (mode.ends_with("tree")) tree.beginEdit(&node);
        else if (mode.ends_with("property")) grid.beginEdit(0);
        else view.beginEdit(0, 0);
        auto* editor = dynamic_cast<ui::TextBox*>(window.focusWidget());
        t.check(editor != nullptr, "editor opened");
        return editor;
    };
    auto* old = stale ? begin() : nullptr;
    auto* editor = begin();
    if (!editor) return;
    editor->destroyed.connect([&] { ++t.destroyed; t.mark("editor.destroy", &window); });
    editor->setText("Changed");
    if (old) {
        t.mark("old.submit", &window);
        old->submitted.emit();
        t.check(!changes && !site->writes && window.focusWidget() == editor, "stale submission committed replacement");
        if (changes) return;
    }
    if (mode == "direct-tree") tree.commitEdit();
    else if (mode == "direct-property") grid.commitEdit();
    else window.dispatchKeyPress(ui::Key::Enter);
    t.mark("key.return", &window, changes);
    t.check(changes == 1 && !t.destroyed, "one commit before retirement");
    if (mode.ends_with("tree")) t.check(node.text() == "Changed", "tree value");
    else if (mode.ends_with("property")) t.check(grid.value("id") == "Changed", "property value");
    else t.check(site->writes == 1 && site->name == "Changed", "table value");
    (void)app.processEvents();
    t.check(t.destroyed == 1 && tree.children().empty() && grid.children().empty() &&
            view.children().empty() && !window.focusWidget(), "editor cleanup");
}

}  // namespace

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    const std::string_view mode = argv[1];
    Trace t;
    t.mark(mode);
    if (mode == "shutdown") shutdown(t);
    else {
        ui::Application app("Aurora events");
        if (mode == "click" || mode == "manual" || mode == "modal" || mode == "prequeued")
            removal(app, t, mode);
        else if (mode.starts_with("quit")) quitting(app, t, mode);
        else if (mode.starts_with("unowned") || mode == "transfer" || mode == "reattach" || mode == "detached")
            ownership(app, t, mode);
        else if (mode == "pair" || mode == "order") posting(app, t, mode == "order");
        else if (mode.starts_with("owner-")) owners(t, mode);
        else if (mode.starts_with("table-")) editing(app, t, mode);
        else if (mode == "signal" || mode == "timer" || mode == "native" || mode == "injection" ||
                 mode == "key" || mode == "outer-signal")
            dispatching(app, t, mode);
        else if (mode == "saturated") saturated(app, t);
        else if (mode == "repost") repost(app, t);
        else if (mode == "tree" || mode == "property" || mode.starts_with("stale-") || mode.starts_with("direct-"))
            relatedEditors(app, t, mode);
        else return 2;
    }
    t.mark("exit", nullptr, t.failures ? 1 : 0);
    return t.failures ? 1 : 0;
}
