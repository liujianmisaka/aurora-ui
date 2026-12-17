#include <cstdio>
import std;
import aurora;
#include "aurora_test.inc"

namespace {
namespace ui = aurora;
ui::UiRegistry::Control sampleControl(std::string type = "plant_state") {
    ui::UiRegistry::Control c;
    c.info.type = std::move(type);
    c.info.title = "Station state";
    c.info.category = "Plant floor";
    c.info.size = {215, 41};
    c.info.properties["state"] = {.initial = "ready",
                                  .choices = {"ready", "busy", "no signal"},
                                  .category = "Plant",
                                  .description = "Line status"};
    c.info.properties["limit"] = {
        .kind = ui::UiAttributeKind::Number, .initial = "20", .range = ui::UiNumberRange{1, 50}};
    c.factory = [](const ui::UiNode& n) { return std::make_unique<ui::Label>(n.attribute("state")); };
    c.bindings["state"].write = [](ui::Widget& w, const auto& text) { dynamic_cast<ui::Label&>(w).setText(text); };
    return c;
}
} // namespace

TEST_CASE("library.typed_enum_and_access") {
    ui::UiRegistry r;
    REQUIRE(r.registerControls({sampleControl()}));
    auto schema = ui::parseUiFields("good:enum(ready|busy);bad:enum(ready|typo)").value();
    CHECK(r.checkField(schema, "plant_state", "state", "${good}"));
    CHECK(!r.checkField(schema, "plant_state", "state", "${bad}"));
    CHECK(!r.checkField(schema, "plant_state", "state", "@{good}"));
}

TEST_CASE("library.descriptors_and_atomic_registration") {
    ui::UiRegistry r;
    auto bad = sampleControl("other");
    bad.info.properties.at("state").initial = "unknown";
    CHECK(!r.registerControls({sampleControl(), bad}));
    CHECK(!r.describe("plant_state"));
    CHECK(!r.registerControls({sampleControl(), sampleControl()}));
    CHECK(!r.registerControls({sampleControl("textbox")}));
    bad = sampleControl();
    bad.info.properties.at("state").choices.emplace_back("busy");
    CHECK(!r.registerControls({bad}));
    bad = sampleControl();
    bad.info.properties.at("limit").initial = "51";
    CHECK(!r.registerControls({bad}));
    bad = sampleControl();
    bad.info.properties["onClick"].kind = ui::UiAttributeKind::Command;
    CHECK(!r.registerControls({bad}));
    REQUIRE(r.registerControls({sampleControl()}));
    auto w = r.build({"plant_state", {}, {}});
    REQUIRE(w);
    CHECK_EQ((*w)->size().width, 215.0f);
    CHECK(dynamic_cast<ui::Label&>(**w).text() == "ready");
    CHECK(!r.build({"plant_state", {{"state", "nope"}}, {}}));
    CHECK(!r.build({"plant_state", {}, {{"label", {}, {}}}}));
    CHECK(!r.diagnostics("plant_state\n  button").empty());
    auto data = std::make_shared<ui::UiBindingContext>(ui::UiBindings{{"value", "no signal"}});
    auto label = r.buildLive({"plant_state", {{"state", "${value}"}}, {}}, data);
    REQUIRE(label);
    CHECK(!data->set("value", "bad"));
    CHECK(dynamic_cast<ui::Label&>(**label).text() == "no signal");
    CHECK(data->set("value", "busy"));
    CHECK(dynamic_cast<ui::Label&>(**label).text() == "busy");
    CHECK(!r.registerBinding("plant_state", "limit", {}));
}

TEST_CASE("library.schema3_roundtrip_and_rejection") {
    auto dir = std::filesystem::current_path() /
               std::format("p34-{}", std::chrono::steady_clock::now().time_since_epoch().count());
    REQUIRE(std::filesystem::create_directory(dir));
    ui::UiRegistry original;
    REQUIRE(original.registerControls({sampleControl()}));
    auto schema = original.exportSchema("plant_state", 3);
    REQUIRE(schema);
    auto path = dir / "plant.aurora.schema";
    std::ofstream(path) << *schema;
    ui::UiRegistry tools;
    REQUIRE(tools.discoverSchemas(dir));
    REQUIRE(tools.describe("plant_state"));
    CHECK(tools.describe("plant_state")->category == "Plant floor");
    CHECK(tools.isProxy("plant_state"));
    CHECK(tools.bindingMode("plant_state", "state") == ui::UiBindingMode::Read);
    CHECK(tools.exportSchema("plant_state", 3).value() == *schema);
    CHECK(!tools.validateAttribute("plant_state", "state", "offline"));
    CHECK(!tools.validateAttribute("plant_state", "limit", "51"));
    CHECK(!tools.diagnostics("plant_state state=@{field}").empty());
    auto proxy = tools.build({"plant_state", {}, {}});
    REQUIRE(proxy);
    CHECK(dynamic_cast<ui::Label&>(**proxy).text().contains("[plant_state]"));

    for (auto invalid : {"AuroraSchema 4 type", "AuroraSchema 3 type 9 20 30 a b c",
                         "AuroraSchema 3 x 0 40 30 a b c\np text 2 a b 0 0 2 repeated repeated",
                         "AuroraSchema 3 x 0 40 30 a b c\np text 2 a b 0 0 1000000"}) {
        std::ofstream(path) << invalid;
        CHECK(!tools.discoverSchemas(dir));
        CHECK(!tools.describe("x"));
        CHECK(tools.describe("plant_state") != nullptr);
    }
    std::filesystem::remove_all(dir);
}

TEST_CASE("library.composite_scope_and_recursion") {
    ui::UiRegistry r;
    ui::UiRegistry::Control closed, open, cycle;
    closed.info.type = "closed";
    closed.info.role = ui::UiControlRole::Composite;
    closed.factory = [](const auto&) {
        auto body = std::make_unique<ui::Panel>();
        body->emplaceChild<ui::TextBox>().setName("private");
        return body;
    };
    open.info.type = "stack";
    open.info.role = ui::UiControlRole::Container;
    open.factory = [](const auto&) { return std::make_unique<ui::Panel>(); };
    cycle.info.type = "recursive";
    cycle.factory = [&](const ui::UiNode& n) { return r.build(n); };
    REQUIRE(r.registerControls({closed, open, cycle}));
    CHECK(!r.build({"recursive", {}, {}}));
    CHECK(r.isContainer("stack"));
    CHECK(!r.isContainer("closed"));
    auto form = ui::UiResource::parse("stack\n  closed name=a\n  closed name=b").value();
    auto modelDoc = ui::UiResource::parse("panel\n  stack name=s\n  closed name=editor\n  label name=label").value();
    ui::UiDesigner model(modelDoc, std::make_shared<ui::UiRegistry>(r));
    CHECK(!model.addChild(std::array{1}, {"label", {}, {}}));
    CHECK(model.reparent(std::array{2}, std::array{0}));
    REQUIRE(model.nodeAt(std::array{0, 0}));
    CHECK(model.nodeAt(std::array{0, 0})->attribute("name") == "label");
    CHECK(model.undo());
    CHECK(model.redo());
    auto tree = r.build(form.root());
    REQUIRE(tree);
    REQUIRE((*tree)->findByName("a") && (*tree)->findByName("b"));
    CHECK(!(*tree)->findByName("private"));
    CHECK((*tree)->findByName("a")->findByName("private") != (*tree)->findByName("b")->findByName("private"));
}

TEST_CASE("library.custom_form_validation") {
    struct Field : ui::Panel, ui::UiFormField {
        bool valid = false;
        ui::Status validateInput() override {
            if (valid) return {};
            return std::unexpected(ui::Error::make(ui::ErrorCode::InvalidArgument, "invalid field"));
        }
    };
    ui::FormSession draft({});
    ui::Panel root;
    auto& field = root.emplaceChild<Field>();
    field.setName("endpoint");
    int writes = 0;
    auto save = [&](const auto&) -> ui::Status {
        ++writes;
        return {};
    };
    CHECK(!draft.apply({}, save, &root));
    CHECK(writes == 0 && draft.invalidControl() == "endpoint");
    field.valid = true;
    CHECK(draft.apply({}, save, &root));
    CHECK(writes == 1 && draft.invalidControl().empty());
}
