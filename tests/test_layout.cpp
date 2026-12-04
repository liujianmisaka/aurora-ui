// Numeric tests for the layout implementations: BoxLayout, GridLayout and
// FlowLayout. Only the public Widget/Layout API is used: widgets provide their
// natural size through an overridden sizeHint(), the test calls
// layout()->measure()/arrange() explicitly and asserts the resulting geometry.
#include "aurora_test.hpp"

#include <memory>

#include "aurora/layout/box_layout.hpp"
#include "aurora/layout/flow_layout.hpp"
#include "aurora/layout/grid_layout.hpp"
#include "aurora/layout/layout.hpp"
#include "aurora/widgets/panel.hpp"
#include "aurora/widgets/widget.hpp"

namespace {

using aurora::Align;
using aurora::BoxLayout;
using aurora::Constraints;
using aurora::FlowLayout;
using aurora::GridLayout;
using aurora::Insets;
using aurora::Orientation;
using aurora::Panel;
using aurora::Rect;
using aurora::Size;
using aurora::Widget;

// A leaf widget with a deterministic natural size; it never paints.
class TestWidget : public Widget {
public:
    explicit TestWidget(Size hint) : Widget("TestWidget"), hint_(hint) {}
    ~TestWidget() override = default;

    [[nodiscard]] Size sizeHint() const override { return hint_; }

    void setHint(Size hint) {
        hint_ = hint;
        invalidateLayout();
    }

private:
    Size hint_;
};

TestWidget& addTestWidget(Widget& parent, Size hint) {
    return parent.emplaceChild<TestWidget>(hint);
}

void checkRect(const Rect& actual, const Rect& expected) {
    CHECK_NEAR(actual.x, expected.x, 1.0e-3f);
    CHECK_NEAR(actual.y, expected.y, 1.0e-3f);
    CHECK_NEAR(actual.width, expected.width, 1.0e-3f);
    CHECK_NEAR(actual.height, expected.height, 1.0e-3f);
}

void checkSize(const Size& actual, const Size& expected) {
    CHECK_NEAR(actual.width, expected.width, 1.0e-3f);
    CHECK_NEAR(actual.height, expected.height, 1.0e-3f);
}

}  // namespace

TEST_CASE("layout.box_horizontal_measure") {
    auto parent = std::make_unique<Widget>();
    auto* layout = parent->setLayout<BoxLayout>(Orientation::Horizontal, 10.0f);
    layout->setMargins(Insets::all(5.0f));
    addTestWidget(*parent, Size{50.0f, 20.0f});
    addTestWidget(*parent, Size{60.0f, 30.0f});

    // main axis = 50 + spacing(10) + 60 = 120, cross axis = max(20, 30) = 30;
    // margins add 5 on each side on both axes.
    checkSize(layout->measure(*parent, Constraints::loose()), Size{130.0f, 40.0f});

    // A bounded constraint clamps the reported width.
    checkSize(layout->measure(*parent, Constraints::loose(Size{100.0f, 1000.0f})), Size{100.0f, 40.0f});
}

TEST_CASE("layout.box_vertical_measure") {
    auto parent = std::make_unique<Widget>();
    auto* layout = parent->setLayout<BoxLayout>(Orientation::Vertical, 10.0f);
    layout->setMargins(Insets::all(5.0f));
    addTestWidget(*parent, Size{50.0f, 20.0f});
    addTestWidget(*parent, Size{60.0f, 30.0f});

    // height = 20 + 10 + 30 = 60, width = max(50, 60) = 60, margins on both axes.
    checkSize(layout->measure(*parent, Constraints::loose()), Size{70.0f, 70.0f});
}

TEST_CASE("layout.box_margins_in_arrange") {
    auto parent = std::make_unique<Widget>();
    auto* layout = parent->setLayout<BoxLayout>(Orientation::Horizontal, 10.0f);
    layout->setMargins(Insets::all(5.0f));
    auto& first = addTestWidget(*parent, Size{50.0f, 20.0f});
    auto& second = addTestWidget(*parent, Size{60.0f, 30.0f});

    layout->arrange(*parent, Rect{0.0f, 0.0f, 300.0f, 100.0f});

    // Content rect is (5, 5, 290, 90); cross axis stretches by default.
    checkRect(first.geometry(), Rect{5.0f, 5.0f, 50.0f, 90.0f});
    checkRect(second.geometry(), Rect{65.0f, 5.0f, 60.0f, 90.0f});
}

TEST_CASE("layout.box_compact_without_stretch") {
    auto parent = std::make_unique<Widget>();
    auto* layout = parent->setLayout<BoxLayout>(Orientation::Horizontal, 10.0f);
    auto& first = addTestWidget(*parent, Size{50.0f, 20.0f});
    auto& second = addTestWidget(*parent, Size{60.0f, 30.0f});

    layout->arrange(*parent, Rect{0.0f, 0.0f, 300.0f, 100.0f});

    // No child has a stretch: natural sizes, packed from the start.
    checkRect(first.geometry(), Rect{0.0f, 0.0f, 50.0f, 100.0f});
    checkRect(second.geometry(), Rect{60.0f, 0.0f, 60.0f, 100.0f});
}

TEST_CASE("layout.box_stretch_distribution") {
    auto parent = std::make_unique<Widget>();
    auto* layout = parent->setLayout<BoxLayout>(Orientation::Horizontal, 10.0f);
    auto& first = addTestWidget(*parent, Size{50.0f, 20.0f});
    auto& second = addTestWidget(*parent, Size{60.0f, 30.0f});
    first.setLayoutStretch(1);
    second.setLayoutStretch(2);

    layout->arrange(*parent, Rect{0.0f, 0.0f, 300.0f, 100.0f});

    // natural = 50 + 60 + spacing 10 = 120, leftover = 180 shared 1:2 (60 / 120).
    checkRect(first.geometry(), Rect{0.0f, 0.0f, 110.0f, 100.0f});
    checkRect(second.geometry(), Rect{120.0f, 0.0f, 180.0f, 100.0f});
    CHECK_NEAR(first.geometry().width + second.geometry().width + 10.0f, 300.0f, 1.0e-3f);
}

TEST_CASE("layout.box_cross_axis_alignment") {
    auto parent = std::make_unique<Widget>();
    auto* layout = parent->setLayout<BoxLayout>(Orientation::Horizontal, 0.0f);
    auto& child = addTestWidget(*parent, Size{40.0f, 20.0f});

    layout->arrange(*parent, Rect{0.0f, 0.0f, 200.0f, 100.0f});
    checkRect(child.geometry(), Rect{0.0f, 0.0f, 40.0f, 100.0f});  // default Stretch

    child.setLayoutAlignment(Align::Start);
    layout->arrange(*parent, Rect{0.0f, 0.0f, 200.0f, 100.0f});
    checkRect(child.geometry(), Rect{0.0f, 0.0f, 40.0f, 20.0f});

    child.setLayoutAlignment(Align::Center);
    layout->arrange(*parent, Rect{0.0f, 0.0f, 200.0f, 100.0f});
    checkRect(child.geometry(), Rect{0.0f, 40.0f, 40.0f, 20.0f});

    child.setLayoutAlignment(Align::End);
    layout->arrange(*parent, Rect{0.0f, 0.0f, 200.0f, 100.0f});
    checkRect(child.geometry(), Rect{0.0f, 80.0f, 40.0f, 20.0f});

    child.setLayoutAlignment(Align::Stretch);
    layout->arrange(*parent, Rect{0.0f, 0.0f, 200.0f, 100.0f});
    checkRect(child.geometry(), Rect{0.0f, 0.0f, 40.0f, 100.0f});
}

TEST_CASE("layout.box_hidden_child_takes_no_space") {
    auto parent = std::make_unique<Widget>();
    auto* layout = parent->setLayout<BoxLayout>(Orientation::Horizontal, 10.0f);
    auto& visible_child = addTestWidget(*parent, Size{50.0f, 20.0f});
    auto& hidden_child = addTestWidget(*parent, Size{60.0f, 30.0f});

    hidden_child.hide();
    checkSize(layout->measure(*parent, Constraints::loose()), Size{50.0f, 20.0f});

    layout->arrange(*parent, Rect{0.0f, 0.0f, 200.0f, 100.0f});
    checkRect(visible_child.geometry(), Rect{0.0f, 0.0f, 50.0f, 100.0f});
    // The hidden child keeps its previous (default) geometry.
    checkRect(hidden_child.geometry(), Rect{});

    hidden_child.show();
    // Cross axis is the max hint height again: max(20, 30) = 30.
    checkSize(layout->measure(*parent, Constraints::loose()), Size{120.0f, 30.0f});
}

TEST_CASE("layout.box_empty") {
    auto parent = std::make_unique<Widget>();
    auto* layout = parent->setLayout<BoxLayout>(Orientation::Vertical, 8.0f);
    layout->setMargins(Insets::all(4.0f));

    checkSize(layout->measure(*parent, Constraints::loose()), Size{8.0f, 8.0f});
    layout->arrange(*parent, Rect{0.0f, 0.0f, 100.0f, 100.0f});
    CHECK_EQ(parent->childCount(), std::size_t{0});
}

TEST_CASE("layout.panel_size_hint_includes_padding") {
    Panel panel;
    panel.setPadding(Insets::all(3.0f));
    panel.setLayout<BoxLayout>(Orientation::Horizontal, 10.0f);
    addTestWidget(panel, Size{50.0f, 20.0f});
    addTestWidget(panel, Size{60.0f, 30.0f});

    // Box measure = 120 x 30; Panel adds its padding on top.
    checkSize(panel.sizeHint(), Size{126.0f, 36.0f});
}

TEST_CASE("layout.grid_measure_and_cells") {
    auto parent = std::make_unique<Widget>();
    auto* layout = parent->setLayout<GridLayout>(2, 10.0f);
    auto& first = addTestWidget(*parent, Size{50.0f, 20.0f});
    auto& second = addTestWidget(*parent, Size{60.0f, 30.0f});
    auto& third = addTestWidget(*parent, Size{70.0f, 40.0f});

    // Column 0 = max(50, 70) = 70, column 1 = 60; row 0 = max(20, 30) = 30,
    // row 1 = 40 (only the third child, partial last row).
    checkSize(layout->measure(*parent, Constraints::loose()), Size{140.0f, 80.0f});

    layout->arrange(*parent, Rect{0.0f, 0.0f, 140.0f, 80.0f});

    checkRect(first.geometry(), Rect{0.0f, 0.0f, 70.0f, 30.0f});
    checkRect(second.geometry(), Rect{80.0f, 0.0f, 60.0f, 30.0f});
    checkRect(third.geometry(), Rect{0.0f, 40.0f, 70.0f, 40.0f});
}

TEST_CASE("layout.grid_expands_last_column") {
    auto parent = std::make_unique<Widget>();
    auto* layout = parent->setLayout<GridLayout>(2, 10.0f);
    auto& first = addTestWidget(*parent, Size{50.0f, 20.0f});
    auto& second = addTestWidget(*parent, Size{60.0f, 30.0f});
    addTestWidget(*parent, Size{70.0f, 40.0f});

    // Natural width is 140; the 60 extra pixels go to the last used column.
    layout->arrange(*parent, Rect{0.0f, 0.0f, 200.0f, 80.0f});

    checkRect(first.geometry(), Rect{0.0f, 0.0f, 70.0f, 30.0f});
    checkRect(second.geometry(), Rect{80.0f, 0.0f, 120.0f, 30.0f});
}

TEST_CASE("layout.grid_margins") {
    auto parent = std::make_unique<Widget>();
    auto* layout = parent->setLayout<GridLayout>(2, 10.0f);
    layout->setMargins(Insets::all(5.0f));
    auto& first = addTestWidget(*parent, Size{50.0f, 20.0f});
    auto& second = addTestWidget(*parent, Size{60.0f, 30.0f});
    auto& third = addTestWidget(*parent, Size{70.0f, 40.0f});

    checkSize(layout->measure(*parent, Constraints::loose()), Size{150.0f, 90.0f});

    layout->arrange(*parent, Rect{0.0f, 0.0f, 150.0f, 90.0f});
    checkRect(first.geometry(), Rect{5.0f, 5.0f, 70.0f, 30.0f});
    checkRect(second.geometry(), Rect{85.0f, 5.0f, 60.0f, 30.0f});
    checkRect(third.geometry(), Rect{5.0f, 45.0f, 70.0f, 40.0f});
}

TEST_CASE("layout.grid_column_count_clamping") {
    auto parent = std::make_unique<Widget>();
    auto* layout = parent->setLayout<GridLayout>(2, 10.0f);
    addTestWidget(*parent, Size{50.0f, 20.0f});
    addTestWidget(*parent, Size{60.0f, 30.0f});
    addTestWidget(*parent, Size{70.0f, 40.0f});

    layout->setColumnCount(0);
    CHECK_EQ(layout->columnCount(), 1);
    // One column: width = max(50, 60, 70) = 70, height = 20 + 10 + 30 + 10 + 40.
    checkSize(layout->measure(*parent, Constraints::loose()), Size{70.0f, 110.0f});

    layout->setColumnCount(-3);
    CHECK_EQ(layout->columnCount(), 1);

    layout->setColumnCount(3);
    CHECK_EQ(layout->columnCount(), 3);
    // Three columns: 50 + 10 + 60 + 10 + 70 wide, one row 40 high.
    checkSize(layout->measure(*parent, Constraints::loose()), Size{200.0f, 40.0f});
}

TEST_CASE("layout.grid_empty") {
    auto parent = std::make_unique<Widget>();
    auto* layout = parent->setLayout<GridLayout>(2, 8.0f);
    checkSize(layout->measure(*parent, Constraints::loose()), Size{0.0f, 0.0f});
    layout->arrange(*parent, Rect{0.0f, 0.0f, 100.0f, 100.0f});
    CHECK_EQ(parent->childCount(), std::size_t{0});
}

TEST_CASE("layout.flow_measure_wrapping") {
    auto parent = std::make_unique<Widget>();
    auto* layout = parent->setLayout<FlowLayout>(10.0f);
    addTestWidget(*parent, Size{60.0f, 20.0f});
    addTestWidget(*parent, Size{60.0f, 20.0f});
    addTestWidget(*parent, Size{60.0f, 20.0f});

    // Bounded width 140: two children fit on the first row (130 px), the third
    // child wraps to a second row. Height = 20 + spacing 10 + 20 = 50.
    checkSize(layout->measure(*parent, Constraints::loose(Size{140.0f, 1000.0f})), Size{130.0f, 50.0f});

    // Unbounded width: everything stays on a single line.
    checkSize(layout->measure(*parent, Constraints::loose()), Size{200.0f, 20.0f});
}

TEST_CASE("layout.flow_arrange_wrapping") {
    auto parent = std::make_unique<Widget>();
    auto* layout = parent->setLayout<FlowLayout>(10.0f);
    auto& first = addTestWidget(*parent, Size{60.0f, 20.0f});
    auto& second = addTestWidget(*parent, Size{60.0f, 20.0f});
    auto& third = addTestWidget(*parent, Size{60.0f, 20.0f});

    layout->arrange(*parent, Rect{0.0f, 0.0f, 140.0f, 100.0f});

    checkRect(first.geometry(), Rect{0.0f, 0.0f, 60.0f, 20.0f});
    checkRect(second.geometry(), Rect{70.0f, 0.0f, 60.0f, 20.0f});
    checkRect(third.geometry(), Rect{0.0f, 30.0f, 60.0f, 20.0f});

    // A wider content rect re-flows everything onto one line.
    layout->arrange(*parent, Rect{0.0f, 0.0f, 400.0f, 100.0f});
    checkRect(third.geometry(), Rect{140.0f, 0.0f, 60.0f, 20.0f});
}

TEST_CASE("layout.flow_empty") {
    auto parent = std::make_unique<Widget>();
    auto* layout = parent->setLayout<FlowLayout>(8.0f);
    checkSize(layout->measure(*parent, Constraints::loose()), Size{0.0f, 0.0f});
    layout->arrange(*parent, Rect{0.0f, 0.0f, 100.0f, 100.0f});
    CHECK_EQ(parent->childCount(), std::size_t{0});
}
