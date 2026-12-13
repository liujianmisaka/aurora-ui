#include <cstdio>
import std;
import aurora;
#include "aurora_test.inc"

namespace {
namespace ui = aurora;

TEST_CASE("tools.p23.desktop_catalog_constructs_every_widget") {
    const auto registry = ui::desktopRegistry();
    const auto names = registry.nodeTypes();
    for (std::string type : {"activexhost", "button", "chart", "checkbox", "colorpicker", "colorpickerbutton",
         "combobox", "datepicker", "daterangepicker", "dockcontainer", "documenthost", "documentview",
         "documentworkspace", "groupbox", "imageview", "label", "listbox", "menubar", "notification",
         "panel", "progress", "propertygrid", "radiobutton", "ribbon", "richtexteditor", "richtextlabel",
         "scrollbar", "scrollview", "separator", "slider", "spacer", "statusbar", "tableview", "tabview",
         "textarea", "textbox", "toast", "toolbar", "treeview", "videoplayer", "webview", "wizard"}) {
        CHECK(std::ranges::find(names, type) != names.end());
        CHECK(registry.build(ui::UiNode{type, {}, {}}).has_value());
    }
    auto form = ui::UiResource::parse("tabview\n  scrollview title=A\n    combobox items=a|b current=1\n");
    REQUIRE(form.has_value());
    auto view = registry.build(form->root());
    REQUIRE(view.has_value());
    auto* tabs = dynamic_cast<ui::TabView*>(view->get());
    REQUIRE(tabs != nullptr);
    CHECK_EQ(tabs->currentIndex(), 0);
    auto invalid = ui::UiResource::parse("scrollview\n  panel\n  label\n");
    REQUIRE(invalid.has_value());
    CHECK(!registry.build(invalid->root()));
}

TEST_CASE("tools.p23.layout_commands_and_inspection_survive_roundtrip") {
    auto form = ui::UiResource::parse("panel width=400 height=300\n  button name=apply text=OK stretch=2\n  textbox\n");
    REQUIRE(form.has_value());
    ui::UiDesigner designer(*form);
    const std::array<int, 1> button{0}, box{1};
    CHECK(!designer.setLayout({}, "grid", 4, 0));
    CHECK(!designer.bindEvent(button, "text", "save"));
    CHECK(!designer.bindEvent(button, "onClick", "two words"));
    CHECK(!designer.canUndo());
    REQUIRE(designer.setLayout({}, "grid", 4, 2).has_value());
    CHECK(designer.undo());
    CHECK(!designer.nodeAt({})->has("layout"));
    CHECK(designer.redo());
    REQUIRE(designer.bindEvent(button, "onClick", "doc.save").has_value());
    REQUIRE(designer.bindEvent(box, "onSubmit", "doc.save").has_value());
    auto saved = ui::UiResource::serialize(designer.resource().root());
    CHECK(designer.registry().diagnostics(saved).empty());
    auto reopened = ui::UiResource::parse(saved);
    REQUIRE(reopened.has_value());
    int hits = 0;
    auto target = std::make_shared<ui::CommandTarget>();
    target->add("doc.save", [&] { ++hits; return true; });
    auto commands = std::make_shared<ui::CommandRouter>();
    commands->setApplication(target);
    auto root = designer.registry().build(reopened->root(), {}, commands);
    REQUIRE(root.has_value());
    CHECK(dynamic_cast<ui::GridLayout*>((*root)->layout()) != nullptr);
    REQUIRE((*root)->childCount() == 2);
    auto& action = dynamic_cast<ui::Button&>(*(*root)->children()[0]);
    CHECK_EQ(action.layoutStretch(), 2);
    action.clicked.emit();
    dynamic_cast<ui::TextBox&>(*(*root)->children()[1]).submitted.emit();
    CHECK_EQ(hits, 2);
    target->remove("doc.save");
    CHECK(!action.isEnabled());
    auto live = std::make_shared<ui::UiBindingContext>();
    auto live_form = designer.registry().buildLive(reopened->root(), live, commands);
    REQUIRE(live_form.has_value());
    CHECK(!(*live_form)->children().front()->isEnabled());
    auto report = ui::inspectWidgetTree(**root);
    CHECK(report.contains("apply"));
    CHECK(report.contains("disabled"));
    for (const auto bad : {"panel layout=wraps", "panel columns=-1", "panel columns=2.5",
                            "panel spacing=-1", "panel stretch=1e33", "button onClick=\"\""}) {
        CHECK(!designer.registry().diagnostics(bad).empty());
        CHECK(!designer.registry().build(ui::UiResource::parse(bad)->root()));
    }
}

TEST_CASE("tools.p23.schema_discovery_is_atomic_and_metadata_only") {
    ui::UiRegistry runtime;
    REQUIRE(runtime.registerType("gauge", {{"percent", ui::UiAttributeKind::Number}},
        [](const ui::UiNode& n) {
            auto gauge = std::make_unique<ui::ProgressBar>();
            gauge->setValue(std::stof(n.attribute("percent", "0")) / 100.0f);
            return gauge;
        }).has_value());
    auto schema = runtime.exportSchema("gauge");
    REQUIRE(schema.has_value());
    auto dir = std::filesystem::current_path() / std::format("p23_{}", std::chrono::steady_clock::now().time_since_epoch().count());
    REQUIRE(std::filesystem::create_directory(dir));
    std::ofstream(dir / "a.aurora.schema") << *schema;
    std::ofstream(dir / "b.aurora.schema") << *schema;
    std::ofstream(dir / "untrusted.dll") << "ignored";
    auto tools = std::make_shared<ui::UiRegistry>();
    CHECK(!tools->discoverSchemas(dir));
    CHECK(tools->completions("gauge").empty());
    std::ofstream(dir / "b.aurora.schema") << "AuroraSchema 1 second\nbad nonsense";
    CHECK(!tools->discoverSchemas(dir));
    CHECK(tools->completions("gauge").empty());
    std::filesystem::remove(dir / "b.aurora.schema");
    REQUIRE(tools->discoverSchemas(dir).has_value());
    CHECK(tools->attributes("gauge") == runtime.attributes("gauge"));
    CHECK(tools->diagnostics("gauge percent=12").empty());
    CHECK(!tools->diagnostics("gauge percent=bad").empty());
    auto resource = ui::UiResource::parse("gauge percent=12");
    REQUIRE(resource.has_value());
    ui::UiDesigner editor(*resource, tools);
    CHECK(!editor.setAttribute({}, "percent", "bad"));
    REQUIRE(editor.setAttribute({}, "percent", "23").has_value());
    REQUIRE(editor.save(dir / "test.aurora.ui").has_value());
    auto restored = ui::UiResource::load(dir / "test.aurora.ui");
    REQUIRE(restored.has_value());
    auto proxy = tools->build(restored->root());
    auto live = runtime.build(restored->root());
    REQUIRE(proxy && live);
    CHECK(dynamic_cast<ui::Label*>(proxy->get()) != nullptr);
    CHECK_EQ(dynamic_cast<ui::ProgressBar&>(**live).value(), 0.23f);
    std::filesystem::remove_all(dir);
}
TEST_CASE("tools.p31.shared_range_and_transactional_import") {
    auto registry = std::make_shared<ui::UiRegistry>();
    REQUIRE(registry->registerType("thermo", {{"degrees",ui::UiAttributeKind::Number}},
        [](const ui::UiNode&) -> ui::Result<std::unique_ptr<ui::Widget>> {
            return std::make_unique<ui::Label>();
        }).has_value());
    REQUIRE(registry->registerBinding("thermo","degrees",{
        .write = [](ui::Widget& w, const std::string& v) { dynamic_cast<ui::Label&>(w).setText(v); }
    }).has_value());
    CHECK(!registry->setNumberRange("thermo","degrees",{5, -3}));
    REQUIRE(registry->setNumberRange("thermo","degrees",{-3, 5}).has_value());
    CHECK(!registry->setNumberRange("thermo","degrees",{-1, 9}));
    CHECK(!registry->setNumberRange("thermo","name",{0,1}));
    auto dir = std::filesystem::current_path() / std::format("p31_{}", std::chrono::steady_clock::now().time_since_epoch().count());
    std::filesystem::create_directories(dir);
    auto schema = registry->exportSchema("thermo",2);
    REQUIRE(schema.has_value());
    CHECK_EQ(*registry->exportSchema("thermo"),std::string("AuroraSchema 1 thermo\ndegrees number\n"));
    auto file = dir / "test.aurora.schema";
    ui::UiRegistry tools;
    for (auto bad : {"5 -3", "nan 2", "1 inf", "1", "1 2\n@range degrees 1 3"}) {
        std::ofstream(file) << "AuroraSchema 2 thermo\ndegrees number\n@range degrees " << bad;
        CHECK(!tools.discoverSchemas(dir));
        CHECK(!tools.diagnostics("thermo degrees=1").empty());
    }
    std::ofstream(file) << *schema;
    REQUIRE(tools.discoverSchemas(dir).has_value());
    for (auto ok : {"-3", "0.1", "5"}) CHECK(tools.validateAttribute("thermo","degrees",ok).has_value());
    for (auto bad : {"-4", "5.01", "inf", "bad"}) {
        CHECK(!tools.validateAttribute("thermo","degrees",bad));
        CHECK(!registry->build(ui::UiResource::parse(std::format("thermo degrees={}",bad))->root()));
    }
    auto doc = ui::UiResource::parse("thermo degrees=${value}");
    REQUIRE(doc.has_value());
    ui::UiDesigner editor(*doc,registry);
    CHECK(!editor.setAttribute({}, "degrees","8"));
    auto fields = std::make_shared<ui::UiBindingContext>();
    CHECK(!registry->buildLive(doc->root(),fields));
    REQUIRE(fields->set("value","1").has_value());
    auto widget = registry->buildLive(doc->root(),fields);
    REQUIRE(widget.has_value());
    CHECK(!fields->set("value","-4"));
    CHECK_EQ(fields->value("value"),std::string("1"));
    CHECK_EQ(dynamic_cast<ui::Label&>(**widget).text(),std::string("1"));
    std::filesystem::remove_all(dir);
}

TEST_CASE("tools.p31.move_into_nested_container_preserves_geometry_and_history") {
    auto doc = ui::UiResource::parse("panel\n  textbox name=edit text=@{p} x=84 y=91\n  panel x=10 y=20\n    panel x=4 y=1\n");
    REQUIRE(doc.has_value());
    ui::UiDesigner d(*doc);
    const auto before = ui::UiResource::serialize(d.resource().root());
    CHECK(!d.setAttribute(std::array{1}, "name","edit"));
    CHECK(!d.reparent(std::array{1},std::array{1,0}));
    CHECK(!d.reparent(std::array{1},std::array{0}));
    CHECK(!d.reparent(std::array{0},std::array{0}));
    CHECK(!d.undo());
    auto path = d.reparent(std::array{0},std::array{1,0});
    REQUIRE(path.has_value());
    CHECK((*path == std::vector<int>{0,0,0}));
    CHECK_EQ(d.nodeAt(*path)->attribute("x"),std::string("70"));
    CHECK_EQ(d.nodeAt(*path)->attribute("y"),std::string("70"));
    CHECK_EQ(d.nodeAt(*path)->attribute("text"),std::string("@{p}"));
    const auto after = ui::UiResource::serialize(d.resource().root());
    REQUIRE(d.undo());
    CHECK_EQ(before,ui::UiResource::serialize(d.resource().root()));
    REQUIRE(d.redo());
    CHECK_EQ(after,ui::UiResource::serialize(d.resource().root()));
    REQUIRE(d.duplicateNode(*path).has_value());
    CHECK(d.nodeAt(std::array{0,0,1})->attribute("name") != "edit");
}
}  // namespace
