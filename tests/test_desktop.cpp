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
