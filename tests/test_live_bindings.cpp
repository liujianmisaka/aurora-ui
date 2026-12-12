#include <cstdio>
import std;
import aurora;
#include "aurora_test.inc"

namespace {
namespace ui = aurora;

TEST_CASE("bindings.p20.monitor_and_settings_share_controls") {
    auto state = std::make_shared<ui::UiBindingContext>(ui::UiBindings{{"load", "10"}, {"name", "North"}});
    auto history = std::make_shared<ui::UndoStack>();
    state->setHistory(history);
    state->setValidator("name", [](std::string_view s) -> ui::Status {
        if (s.empty()) return std::unexpected(ui::Error::make(ui::ErrorCode::InvalidArgument, "required"));
        return {};
    });
    auto panel = ui::UiResource::parse(R"(panel
  label name=value text=@{load}
  label name=title text=@{name}
end)");
    auto form = ui::UiResource::parse(R"(panel
  textbox name=edit text=@{name}
  slider name=load min=0 max=80 value=@{load}
  textbox name=readonly text=${name}
end)");
    REQUIRE(panel && form);
    const auto& registry = ui::UiRegistry::defaults();
    auto monitor = registry.buildLive(panel->root(), state);
    auto settings = registry.buildLive(form->root(), state);
    REQUIRE(monitor && settings);
    auto* load = dynamic_cast<ui::Slider*>((*settings)->findByName("load"));
    auto* edit = dynamic_cast<ui::TextBox*>((*settings)->findByName("edit"));
    auto* oneWay = dynamic_cast<ui::TextBox*>((*settings)->findByName("readonly"));
    auto* value = dynamic_cast<ui::Label*>((*monitor)->findByName("value"));
    auto* title = dynamic_cast<ui::Label*>((*monitor)->findByName("title"));
    REQUIRE(load && edit && oneWay && value && title);
    CHECK(state->bindingCount() == 5);
    int updates = 0, errors = 0;
    state->changed.connect([&](const auto&, const auto&) { ++updates; });
    state->validationFailed.connect([&](const auto&, const auto&) { ++errors; });
    REQUIRE(state->set("load", "64"));
    CHECK(value->text() == "64");
    CHECK(load->value() == 64);
    CHECK(!history->canUndo());
    CHECK(!state->set("load", "92"));
    CHECK(!state->set("load", "NaN"));
    CHECK(state->value("load") == "64");
    CHECK(value->text() == "64");
    load->setValue(77);
    CHECK(state->value("load") == "77");
    CHECK(value->text() == "77");
    CHECK(updates == 2);
    edit->setText("");
    CHECK(state->error("name") == "required");
    CHECK(edit->text() == "North");
    CHECK(title->text() == "North");
    CHECK(errors == 3);
    oneWay->setText("local");
    CHECK(edit->text() == "North");
    edit->setText("South");
    CHECK(state->error("name").empty());
    CHECK(oneWay->text() == "South");
    CHECK(title->text() == "South");
    CHECK(history->undo());
    CHECK(edit->text() == "North");
    CHECK(history->redo());
    CHECK(edit->text() == "South");
    state->unbind(**settings);
    CHECK(state->bindingCount() == 2);
    edit->setText("No longer attached");
    CHECK(title->text() == "South");
    monitor->reset();
    CHECK(state->bindingCount() == 0);
    CHECK(state->set("name", "East").has_value());
    CHECK(!history->undo());
}

TEST_CASE("bindings.p20.custom_property_and_rollback_of_partial_build") {
    ui::UiRegistry registry;
    REQUIRE(registry.registerType("gauge", {{"percent", ui::UiAttributeKind::Number}},
        [](const ui::UiNode& node) { return std::make_unique<ui::Label>(node.attribute("percent")); }));
    REQUIRE(registry.registerBinding("gauge", "percent", {
        .write = [](ui::Widget& w, const std::string& value) {
            dynamic_cast<ui::Label&>(w).setText(value + "%");
        }}));
    auto state = std::make_shared<ui::UiBindingContext>(ui::UiBindings{{"load", "6"}});
    ui::UiNode node{"gauge", {{"percent", "@{load}"}}, {}};
    auto page = registry.buildLive(node, state);
    REQUIRE(page);
    auto& gauge = dynamic_cast<ui::Label&>(**page);
    CHECK(gauge.text() == "6%");
    CHECK(!state->set("load", "bad"));
    CHECK(state->set("load", "22").has_value());
    CHECK(gauge.text() == "22%");
    ui::UiNode missing{"label", {{"text", "@{unavailable}"}}, {}};
    CHECK(!registry.buildLive({"panel", {}, {node, missing}}, state));
    CHECK(state->bindingCount() == 1);
    state.reset();
    CHECK(gauge.text() == "22%");
}
}  // namespace
