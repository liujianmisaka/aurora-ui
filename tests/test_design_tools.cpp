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
}  // namespace
