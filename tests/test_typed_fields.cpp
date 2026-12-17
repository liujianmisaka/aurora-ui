#include <cstdio>
import std;
import aurora;
#include "aurora_test.inc"

namespace {
namespace ui = aurora;
}

TEST_CASE("fields.parse_format_strict_and_nullable") {
    auto result = ui::parseUiFields("n:int;f:float;b:bool;e:enum(tcp|udp);s:text;opt:int?");
    REQUIRE(result);
    auto& fields = *result;
    for (auto& [name, text] : ui::UiBindings{{"n", "-9223372036854775808"},
                                             {"f", "0.125"},
                                             {"s", ""},
                                             {"b", "false"},
                                             {"e", "udp"},
                                             {"opt", ""}}) {
        auto v = fields.at(name).parse(text);
        REQUIRE(v);
        CHECK_EQ(fields.at(name).format(*v).value(), text);
    }
    CHECK(std::holds_alternative<std::monostate>(*fields.at("opt").parse("")));
    CHECK(std::holds_alternative<std::string>(*fields.at("s").parse("")));
    CHECK(!fields.at("n").format(1.0));
    CHECK(!fields.at("e").format(std::string("udp")));
    CHECK(!fields.at("e").parse("UDP"));
    CHECK(!fields.at("b").parse("1"));
    for (auto v : {"1.0", "", " 1", "0xA", "9223372036854775808", "1x"})
        CHECK(!fields.at("n").parse(v));
    for (auto v : {"nan", "-inf", "1,2", "1.5x", "1e999"})
        CHECK(!fields.at("f").parse(v));
    for (auto v : {"a:", "a:int;a:int", "a:enum(x|x)", "a:enum()", "a:enum(a|)", "a:int;"})
        CHECK(!ui::parseUiFields(v));
}

TEST_CASE("fields.diagnostics_match_registry_and_custom_controls") {
    ui::UiRegistry registry;
    ui::UiRegistry::Control control;
    control.info.type = "meter37";
    control.info.title = "Meter";
    control.info.category = "Tests";
    control.info.properties["reading"].kind = ui::UiAttributeKind::Number;
    control.factory = [](const ui::UiNode&) { return std::make_unique<ui::Label>(""); };
    control.bindings["reading"].write = [](ui::Widget& w, const std::string& s) {
        dynamic_cast<ui::Label&>(w).setText(s);
    };
    REQUIRE(registry.registerControls({control}));
    const auto root = std::string("panel fields=\"n:int;flag:bool;rate:float:ro\"\n  ");
    auto fields =
        std::make_shared<ui::UiBindingContext>(ui::UiBindings{{"n", "3"}, {"flag", "true"}, {"rate", "2.5"}});
    for (auto bad : {"meter37 reading=@{rate}", "meter37 reading=${flag}", "textbox text=@{rate}",
                     "textbox text=@{missing}", "checkbox checked=@{n}"}) {
        auto source = root + bad;
        auto diags = registry.diagnostics(source);
        CHECK(std::ranges::any_of(diags, [](auto& d) { return d.severity == "error" && d.line == 2; }));
        auto form = ui::UiResource::parse(source);
        REQUIRE(form);
        CHECK(!registry.buildLive(form->root(), fields));
        CHECK(!registry.build(form->root(), fields->values()));
    }
    auto ok = root + "meter37 name=g reading=${rate}";
    CHECK(registry.diagnostics(ok).empty());
    auto tree = registry.buildLive(ui::UiResource::parse(ok)->root(), fields);
    REQUIRE(tree);
    CHECK(fields->setTyped("rate", 4.5));
    CHECK_EQ(dynamic_cast<ui::Label*>((*tree)->findByName("g"))->text(), std::string("4.5"));
    CHECK(!fields->setTyped("rate", false));
    CHECK_EQ(fields->bindingCount("rate"), 1u);
    fields->unbind(**tree);
    CHECK_EQ(fields->bindingCount(), 0u);
    CHECK(fields->setTyped("rate", 8.0));
    CHECK_EQ(dynamic_cast<ui::Label*>((*tree)->findByName("g"))->text(), std::string("4.5"));
}

TEST_CASE("fields.derived_graph_and_teardown") {
    auto ctx = std::make_shared<ui::UiBindingContext>(ui::UiBindings{{"a", "1"}, {"b", "2"}});
    REQUIRE(ctx->derive("sum", {"a", "b"}, [](const auto& r) { return r.at("a") + r.at("b"); }));
    REQUIRE(ctx->derive("b", {"a"}, [](const auto& r) {
        if (r.at("a") == "bad")
            throw std::runtime_error("invalid");
        return r.at("a") + "!";
    }));
    CHECK(!ctx->derive("a", {"sum"}, [](const auto&) { return "x"; }));
    CHECK(!ctx->derive("x", {"x"}, [](const auto&) { return ""; }));
    CHECK(!ctx->derive("x", {"other"}, [](const auto&) { return ""; }));
    CHECK(!ctx->set("sum", "x"));
    auto form =
        ui::UiResource::parse("panel dialog=true\n  textbox name=input text=@{a}\n  label text=${sum}");
    REQUIRE(form);
    ui::UiRegistry registry;
    for (int i = 0; i < 3; ++i) {
        {
            auto dialog = ui::Dialog::fromForm(registry, form->root(), ctx, {}, [] { return true; });
            REQUIRE(dialog);
            CHECK_EQ(ctx->bindingCount(), 2u);
            auto& input = dynamic_cast<ui::TextBox&>(*(*dialog)->bodyWidget()->findByName("input"));
            input.setText("3");
            CHECK_EQ(ctx->value("sum"), std::string("33!"));
            input.setText("bad");
            CHECK_EQ(input.text(), std::string("3"));
            CHECK_EQ(ctx->value("sum"), std::string("33!"));
        }
        CHECK_EQ(ctx->bindingCount(), 0u);
        CHECK(ctx->set("a", "4"));
        CHECK(ctx->set("a", "5"));
    }
}

TEST_CASE("fields.submit_draft_cross_field_validation") {
    auto form = ui::UiResource::parse(
        "panel fields=lo:int;hi:int\n  textbox name=start text=@{lo}\n  textbox name=end text=@{hi}");
    REQUIRE(form);
    ui::FormSession session({{"lo", "2"}, {"hi", "4"}});
    auto ctx = session.fields();
    REQUIRE(ctx->derive("range", {"lo", "hi"},
                        [](const auto& row) { return row.at("lo") + "-" + row.at("hi"); }));
    CHECK(!session.dirty());
    auto tree = ui::UiRegistry{}.buildLive(form->root(), ctx);
    REQUIRE(tree);
    session.addRule("end", [](const auto& row) -> ui::Status {
        if (std::stoi(row.at("lo")) <= std::stoi(row.at("hi")))
            return {};
        return std::unexpected(ui::Error::make(ui::ErrorCode::InvalidArgument, "end before start"));
    });
    int saves = 0;
    auto apply = [&] {
        return session.apply(form->root(), [&](auto&) -> ui::Status {
            ++saves;
            return {};
        });
    };
    auto& input = dynamic_cast<ui::TextBox&>(*(*tree)->findByName("start"));
    input.setText("1x");
    CHECK(!apply());
    CHECK_EQ(session.invalidControl(), std::string("start"));
    CHECK_EQ(input.text(), std::string("1x"));
    CHECK(!ctx->typedValue("lo"));
    CHECK(ctx->setTyped("lo", std::int64_t(8)));
    CHECK(!apply());
    CHECK_EQ(session.invalidControl(), std::string("end"));
    CHECK_EQ(saves, 0);
    CHECK(ctx->setTyped("hi", std::int64_t(9)));
    CHECK(apply());
    CHECK_EQ(saves, 1);
    CHECK(ctx->set("lo", "4"));
    CHECK(session.dirty());
    CHECK(session.reset());
    CHECK_EQ(ctx->value("range"), std::string("8-9"));
    CHECK(!session.dirty());
}
