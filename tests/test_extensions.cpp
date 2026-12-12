#include <cstdio>

import std;
import aurora;
namespace ui = aurora;
#include "aurora_test.inc"

TEST_CASE("resources.p19.same_grammar_and_contract") {
    constexpr auto form = "panel name=root\n"
                          "  label text=\"Hello World\"\n"
                          "  button variant=primary\n"
                          "  slider value=@{percent}\nend\n";
    auto document = ui::UiResource::parse(form);
    REQUIRE(document.has_value());
    auto result = ui::UiBuilder::build(document->root(), {{"percent", "45"}});
    REQUIRE(result.has_value());
    CHECK(ui::UiLanguageService::diagnostics(form).empty());
    CHECK(!ui::UiLanguageService::diagnostics("slider value=12no").empty());
    auto bad = ui::UiResource::parse("slider value=12no");
    REQUIRE(bad.has_value());
    CHECK(!ui::UiBuilder::build(bad->root()).has_value());
}

TEST_CASE("resources.p19.local_control_registry") {
    class Gauge final : public ui::Widget {
    public:
        Gauge() : Widget("Gauge") {}
        int percent = 0;
    };
    auto registry = std::make_shared<ui::UiRegistry>();
    REQUIRE(registry->registerType("gauge", {{"percent", ui::UiAttributeKind::Number}},
        [](const ui::UiNode& node) -> ui::Result<std::unique_ptr<ui::Widget>> {
            auto gauge = std::make_unique<Gauge>();
            gauge->percent = std::stoi(node.attribute("percent", "0"));
            return gauge;
        }).has_value());
    CHECK(!registry->registerType<Gauge>("gauge").has_value());
    CHECK(!registry->registerType<Gauge>("button").has_value());
    CHECK(registry->registerType<Gauge>("meter").has_value());
    constexpr auto source = "panel\n  gauge name=cpu percent=@{load}\n  meter\n";
    auto resource = ui::UiResource::parse(source);
    REQUIRE(resource.has_value());
    CHECK(registry->diagnostics(source).empty());
    CHECK(!ui::UiLanguageService::diagnostics(source).empty());
    CHECK(!registry->completions("perc").empty());
    ui::UiDesigner designer(*resource, registry);
    const std::array path{0};
    CHECK(!designer.setAttribute(path, "percent", "nan").has_value());
    auto tree = designer.registry().build(designer.resource().root(), {{"load", "65"}});
    REQUIRE(tree.has_value());
    REQUIRE((*tree)->children().size() == 2);
    auto* gauge = dynamic_cast<Gauge*>((*tree)->children().front());
    REQUIRE(gauge != nullptr);
    CHECK(gauge->percent == 65);
    CHECK(gauge->name() == "cpu");
    CHECK(!registry->build(resource->root(), {{"load", "oops"}}).has_value());
    CHECK(!ui::UiBuilder::build(resource->root()).has_value());
}
