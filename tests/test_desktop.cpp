#include <cstdio>
import std;
import aurora;
#include "aurora_test.inc"

namespace {
namespace ui = aurora;

TEST_CASE("desktop.p21.lazy_tree_sort_filter_and_keyboard") {
    ui::Window window(ui::WindowOptions{});
    auto& tree = window.content().emplaceChild<ui::TreeView>();
    tree.setGeometry({0, 0, 360, 300});
    tree.root().setExpanded(true);
    auto& z = tree.root().addChild("Zone");
    auto& a = tree.root().addChild("Alpha");
    int loads = 0;
    z.setLoader([&]() -> ui::Result<std::vector<std::string>> {
        if (++loads == 1) return std::unexpected(ui::Error::make(ui::ErrorCode::Io, "offline"));
        return std::vector<std::string>{"West", "East"};
    });
    tree.setNodeSort([](const auto& l, const auto& r) { return l.text() < r.text(); });
    CHECK(tree.nodeRect(&a).y < tree.nodeRect(&z).y);
    CHECK(tree.root().children().front() == &z);
    CHECK(loads == 0);
    tree.setFocus();
    tree.setCurrentNode(&z);
    window.dispatchKeyPress(ui::Key::Right);
    CHECK(!z.isExpanded() && z.loadError() == "offline");
    window.dispatchKeyPress(ui::Key::Right);
    REQUIRE(z.isExpanded() && z.children().size() == 2);
    window.dispatchKeyPress(ui::Key::Right);
    CHECK(tree.currentNode() == z.children()[1]);
    tree.setNodeFilter([](const auto& node) { return node.text() == "West"; });
    CHECK(tree.currentNode() == nullptr);
    CHECK(tree.nodeRect(&a).isEmpty());
    CHECK(!tree.nodeRect(&z).isEmpty());
    CHECK(!tree.nodeRect(z.children()[0]).isEmpty());
    tree.setNodeFilter({});
    z.setExpanded(false);
    z.setExpanded(true);
    CHECK(loads == 2);
    CHECK(!window.renderToImage().isNull());
}

TEST_CASE("desktop.p21.custom_property_guard_and_recycled_form") {
    ui::PropertyGrid grid;
    grid.setProperties({{"Fan", "Limit", "60", "limit"}});
    grid.setValidator("limit", [](std::string_view v) -> ui::Status {
        if (v != "50" && v != "60")
            return std::unexpected(ui::Error::make(ui::ErrorCode::InvalidArgument, "out of range"));
        return {};
    });
    int updates = 0;
    grid.valueChanged.connect([&](const auto&, const auto&) { ++updates; });
    std::function<void(std::string)> submit;
    grid.setEditorFactory("limit", [&](const ui::PropertyGrid::EditorContext& context) {
        submit = context.commit;
        auto slider = std::make_unique<ui::Slider>();
        slider->setValue(std::stof(context.value));
        return slider;
    });
    grid.activate(0);
    REQUIRE(submit);
    submit("1000");
    CHECK(grid.value("limit") == "60");
    CHECK(grid.validationError("limit") == "out of range");
    CHECK(updates == 0);
    grid.activate(0);
    submit("50");
    CHECK(grid.value("limit") == "50");
    CHECK(grid.validationError("limit").empty());
    CHECK(updates == 1);
    grid.activate(0);
    grid.setProperties({{"Fan", "Limit", "60", "limit"}});
    submit("50");
    CHECK(grid.value("limit") == "60");
    CHECK(!grid.setValue("limit", "90"));
}
}  // namespace

TEST_CASE("desktop.p21.dock_float_autohide_restart") {
    ui::Window window(ui::WindowOptions{});
    auto& docks = window.content().emplaceChild<ui::DockContainer>();
    docks.setGeometry({0, 0, 740, 430});
    auto& center = docks.emplaceDock<ui::TabView>(ui::DockSide::Fill);
    REQUIRE(docks.dockNamed("props", std::make_unique<ui::PropertyGrid>(), ui::DockSide::Right, 190));
    REQUIRE(docks.dockNamed("tree", std::make_unique<ui::TreeView>(), ui::DockSide::Left, 140));
    CHECK(!docks.dockNamed("tree", std::make_unique<ui::Panel>(), ui::DockSide::Left));
    CHECK(center.geometry().width < 420);
    auto* pane = docks.dockWidget("props");
    REQUIRE(pane);
    CHECK(docks.setDockMode("props", ui::DockMode::Floating));
    auto* floating = docks.floatingWindow("props");
    REQUIRE(floating && floating->isVisible());
    CHECK(pane->window() == floating);
    floating->setSize({370, 280});
    CHECK(docks.setDockMode("tree", ui::DockMode::AutoHide));
    auto* tree = docks.dockWidget("tree");
    REQUIRE(tree);
    CHECK(!tree->isVisible());
    CHECK(docks.reveal("tree"));
    CHECK(tree->isVisible());
    CHECK(center.geometry().width > 650);
    window.dispatchMousePress({500, 300});
    window.dispatchMouseRelease({500, 300});
    CHECK(!tree->isVisible());
    const auto saved = docks.saveLayout();
    CHECK(!docks.restoreLayout(saved + " extra"));
    CHECK(docks.saveLayout() == saved);
    floating->close();
    (void)ui::Application::instance()->processEvents();
    CHECK(pane->window() == &window);
    CHECK(!docks.floatingWindow("props"));
    docks.clearDocks();
    ui::Window next(ui::WindowOptions{});
    auto& restored = next.content().emplaceChild<ui::DockContainer>();
    restored.setGeometry({0, 0, 740, 430});
    CHECK(restored.dockNamed("tree", std::make_unique<ui::TreeView>(), ui::DockSide::Top));
    CHECK(restored.dockNamed("props", std::make_unique<ui::PropertyGrid>(), ui::DockSide::Bottom));
    const auto file = std::filesystem::current_path() /
        ("aurora-dock-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".ini");
    ui::Settings prefs(file);
    prefs.setValue("workspace", saved);
    REQUIRE(prefs.sync());
    const auto reloaded = ui::Settings(file).value("workspace");
    std::filesystem::remove(file);
    REQUIRE(restored.restoreLayout(reloaded));
    REQUIRE(restored.floatingWindow("props"));
    CHECK_NEAR(restored.floatingWindow("props")->size().width, 370.0f, 2.0f);
    CHECK(!restored.dockWidget("tree")->isVisible());
    CHECK(restored.setDockMode("tree", ui::DockMode::Docked));
    CHECK_NEAR(restored.dockWidget("tree")->geometry().width, 140.0f, 1.0f);
    CHECK(restored.placeDock("props", ui::DockSide::Bottom, 110));
    CHECK_NEAR(restored.dockWidget("props")->geometry().height, 110.0f, 1.0f);
    CHECK(!next.renderToImage().isNull());
}

TEST_CASE("desktop.p21.mixed_documents_route_save_and_guard_dirty_close") {
    ui::Window window(ui::WindowOptions{});
    auto router = std::make_shared<ui::CommandRouter>();
    window.setCommandRouter(router);
    auto& host = window.content().emplaceChild<ui::DocumentWorkspace>(router);
    host.setGeometry({0, 0, 740, 430});
    auto text = std::make_shared<ui::Document>("Readme");
    auto plain = ui::DocumentSession::text(text);
    REQUIRE(plain);
    CHECK(host.open(plain) == 0);
    CHECK(host.open(plain) == 1);
    text->setContent("updated");
    CHECK(router->canExecute("save"));
    auto* view = dynamic_cast<ui::DocumentView*>(host.currentView());
    REQUIRE(view && view->editor().text() == "updated");
    bool dirty = true, fail = true;
    int saves = 0;
    auto drawing = std::make_shared<ui::DocumentSession>("Plan", [] {
        return std::make_unique<ui::Panel>();
    }, [&] { return dirty; }, [&]() -> ui::Status {
        ++saves;
        if (fail) return std::unexpected(ui::Error::make(ui::ErrorCode::Io, "read only"));
        dirty = false;
        return {};
    });
    CHECK(host.open(drawing) == 2);
    CHECK(!host.close(2, ui::ClosePolicy::Save));
    CHECK(saves == 1 && host.count() == 3);
    CHECK(drawing->lastError() == "read only");
    CHECK(!host.close(2));
    fail = false;
    router->setShortcut(ui::Key::S, ui::Modifier::Control, "save");
    window.dispatchKeyPress(ui::Key::S, ui::Modifier::Control);
    CHECK(saves == 2 && !dirty);
    CHECK(!router->canExecute("save"));
    host.setCurrentIndex(1);
    CHECK(host.close(1));
    CHECK(host.currentIndex() == 1);
    CHECK(host.currentSession() == drawing);
    CHECK(!router->canExecute("save"));
    CHECK(!host.close(0));
    CHECK(host.close(0, ui::ClosePolicy::Discard));
    CHECK(host.close(0));
    CHECK(host.currentIndex() == -1 && !router->canExecute("save"));
}

TEST_CASE("desktop.p21.template_keeps_model_and_history") {
    auto prototype = std::make_shared<ui::Document>("Plan");
    prototype->setContent("from template");
    ui::DocumentManager manager;
    manager.registerTemplate(std::make_shared<ui::DocumentTemplate>("drawing", [=] { return prototype; }));
    auto& created = manager.createFromTemplate("drawing");
    CHECK(&created == prototype.get());
    CHECK(created.content() == "from template");
    CHECK(manager.hasUnsavedChanges());
}
