#include <cstdio>
import std;
import aurora;
#include "aurora_test.inc"

namespace {
namespace ui = aurora;

TEST_CASE("commands.p20.focus_document_application_and_shortcut") {
    auto router = std::make_shared<ui::CommandRouter>();
    auto app = std::make_shared<ui::CommandTarget>();
    auto doc = std::make_shared<ui::CommandTarget>();
    auto view = std::make_shared<ui::CommandTarget>();
    int appCount = 0, docCount = 0, viewCount = 0;
    bool dirty = false;
    CHECK(app->add("save", [&] { ++appCount; return true; }));
    CHECK(doc->add("save", [&] { ++docCount; dirty = false; return true; }, [&] { return dirty; }));
    CHECK(view->add("save", [&] { ++viewCount; return true; }));
    CHECK(!view->add("save", [] { return true; }));
    router->setApplication(app);
    router->setShortcut(ui::Key::S, ui::Modifier::Control, "save");
    ui::Window window(ui::WindowOptions{});
    window.setCommandRouter(router);
    ui::MenuBar bar;
    auto& menu = bar.addMenu("File");
    menu.addCommand("Save", router, "save", "Ctrl+S");
    ui::ToolBar strip;
    auto& save = strip.addButton("Save");
    ui::bindCommand(save, router, "save");
    CHECK(menu.trigger(0));
    CHECK(appCount == 1);
    router->setActive(doc);
    CHECK(!save.isEnabled());
    CHECK(!menu.isItemEnabled(0));
    CHECK(!menu.trigger(0));
    window.dispatchKeyPress(ui::Key::S, ui::Modifier::Control);
    CHECK(appCount == 1 && docCount == 0);
    dirty = true;
    doc->invalidate();
    CHECK(save.isEnabled());
    CHECK(menu.isItemEnabled(0));
    save.clicked.emit();
    CHECK(docCount == 1);
    CHECK(!save.isEnabled());
    router->setActive(doc, view);
    window.dispatchKeyPress(ui::Key::S, ui::Modifier::Control | ui::Modifier::NumLock);
    CHECK(viewCount == 1);
    router->setActive(nullptr);
    window.dispatchKeyPress(ui::Key::S, ui::Modifier::Control);
    CHECK(appCount == 2);
}

TEST_CASE("commands.p20.history_branch_failure_reentry_and_switch") {
    auto a = std::make_shared<ui::CommandTarget>();
    auto b = std::make_shared<ui::CommandTarget>();
    auto history = std::make_shared<ui::UndoStack>(2);
    a->setHistory(history);
    b->setHistory(std::make_shared<ui::UndoStack>());
    ui::CommandRouter router;
    router.setActive(a);
    int n = 0;
    bool allow = true;
    const auto add = [&](int amount) {
        return history->execute({"increase", [&, amount] {
            CHECK(!history->undo());
            n += amount;
            return true;
        }, [&, amount] {
            if (!allow) return false;
            n -= amount;
            return true;
        }});
    };
    CHECK(add(2));
    CHECK(add(3));
    CHECK(add(4));
    REQUIRE(router.canExecute("undo"));
    router.setActive(b);
    CHECK(!router.canExecute("undo"));
    router.setActive(a);
    allow = false;
    CHECK(!router.execute("undo"));
    CHECK(n == 9);
    allow = true;
    CHECK(router.execute("undo"));
    CHECK(n == 5);
    CHECK(router.execute("redo"));
    CHECK(router.execute("undo"));
    CHECK(router.execute("undo"));
    CHECK(!router.execute("undo"));
    CHECK(n == 2);
    CHECK(!history->execute({"bad", [] { return false; }, [] { return true; }}));
    CHECK(history->canRedo());
    CHECK(add(6));
    CHECK(!history->canRedo());
    CHECK(n == 8);
}
}  // namespace
