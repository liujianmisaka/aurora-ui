#include <cstdio>
import std;
import aurora;
#include "aurora_test.inc"

namespace {
namespace ui = aurora;
}

TEST_CASE("forms.selection.live_index") {
    ui::UiRegistry registry;
    auto form = ui::UiResource::parse("combobox items=A|B current=@{type}");
    REQUIRE(form);
    auto fields = std::make_shared<ui::UiBindingContext>(ui::UiBindings{{"type", "1"}});
    REQUIRE(registry.build(form->root(), fields->values()));
    auto tree = registry.buildLive(form->root(), fields);
    REQUIRE(tree);
    auto& box = dynamic_cast<ui::ComboBox&>(**tree);
    CHECK_EQ(box.currentIndex(), 1);
    box.setCurrentIndex(0);
    CHECK_EQ(fields->value("type"), std::string("0"));
    CHECK(!fields->set("type", "2"));
    CHECK_EQ(box.currentIndex(), 0);
    CHECK(fields->set("type", "-1"));
    CHECK_EQ(box.currentIndex(), -1);
    auto listForm = ui::UiResource::parse("listbox items=A|B current=@{type}");
    REQUIRE(listForm);
    auto result = registry.buildLive(listForm->root(), fields);
    REQUIRE(result);
    auto& list = dynamic_cast<ui::ListBox&>(**result);
    list.setCurrentIndex(0);
    list.insertItem(0, "Before");
    CHECK(fields->value("type") == "1" && list.currentText() == "A");
    CHECK(list.removeItem(0));
    CHECK(fields->value("type") == "0" && list.currentText() == "A");
}

TEST_CASE("forms.coverage_and_selection_values") {
    auto registry = ui::desktopRegistry();
    using Mode = ui::UiBindingMode;
    int types = 0, events = 0, properties = 0;
    for (auto& type : registry.nodeTypes()) {
        ++types;
        const auto attrs = registry.attributes(type);
        CHECK(attrs.contains("tabIndex"));
        CHECK(registry.bindingMode(type, "enabled") == Mode::Read);
        for (auto& [name, kind] : attrs) {
            const auto mode = registry.bindingMode(type, name);
            CHECK(mode != Mode::Unknown);
            if (kind == ui::UiAttributeKind::Command) {
                CHECK(mode == Mode::Static);
                ++events;
            }
            if (name != "enabled" && name != "visible" && mode != Mode::Static) ++properties;
        }
    }
    CHECK(registry.bindingMode("button", "bogus") == Mode::Unknown);
    CHECK(!registry.diagnostics("button variant=@{style}").empty());
    CHECK(!registry.diagnostics("label text=@{input}").empty());
    CHECK(!registry.diagnostics("slider value=101").empty());
    CHECK(!registry.diagnostics("scrollbar max=10 value=11").empty());
    CHECK(!registry.diagnostics("datepicker date=2025-02-29").empty());
    CHECK_EQ(types, 42);
    CHECK_EQ(events, 24);
    CHECK_EQ(properties, 21);
    CHECK(registry.bindingMode("listbox", "value") == Mode::WriteBack);
    CHECK(registry.bindingMode("label", "text") == Mode::Read);
    auto fields = std::make_shared<ui::UiBindingContext>(ui::UiBindings{{"type", "plc"}});
    auto root = ui::UiResource::parse(R"(panel
  listbox name=list choices="plc;PLC|hmi;Screen" value=@{type}
  combobox name=box choices="hmi;Panel|plc;Controller" value=${type}
  statusbar name=bar rightText=${type})");
    REQUIRE(root);
    auto made = registry.buildLive(root->root(), fields);
    REQUIRE(made);
    auto& list = dynamic_cast<ui::ListBox&>(*(*made)->findByName("list"));
    auto& box = dynamic_cast<ui::ComboBox&>(*(*made)->findByName("box"));
    CHECK_EQ(box.currentIndex(), 1);
    list.setCurrentIndex(1);
    CHECK(fields->value("type") == "hmi" && box.currentIndex() == 0);
    box.setCurrentIndex(1);
    CHECK(fields->value("type") == "hmi");
    CHECK(!fields->set("type", "bad"));
    CHECK(list.currentIndex() == 1 && box.currentIndex() == 0);
    CHECK(list.removeItem(1));
    CHECK(fields->value("type").empty() && box.currentIndex() == -1);
    fields->unbind(**made);
    CHECK_EQ(fields->bindingCount(), 0u);
    CHECK(!registry.build({"combobox", {{"items", "a|b"}, {"current", "2"}}, {}}));
    CHECK(!registry.build({"combobox", {{"choices", "a;A|a;B"}}, {}}));
    CHECK(!registry.build({"listbox", {{"choices", "a;A"}, {"value", "missing"}}, {}}));
    CHECK(registry.build({"listbox", {{"current", "-1"}}, {}}));
    CHECK(!registry.build({"panel", {{"stretch", "-1"}}, {}}));
    ui::UiRows rows{{"a;b", "A|B%"}, {"b", "中文 空格"}};
    CHECK(ui::parseUiRows("choices", ui::serializeUiRows(rows)).value() == rows);
}

TEST_CASE("forms.shared_commands_and_shortcuts") {
    auto doc = ui::UiResource::parse(R"(panel
  menubar name=bar menus="File;Edit;edit;F2|File;-;;"
  toolbar name=tools actions="Edit;edit;F2;*;Edit item")");
    REQUIRE(doc);
    auto router = std::make_shared<ui::CommandRouter>();
    auto target = std::make_shared<ui::CommandTarget>();
    int calls = 0;
    bool enabled = false;
    target->add(
        "edit",
        [&] {
            ++calls;
            return true;
        },
        [&] { return enabled; });
    router->setApplication(target);
    auto tree = ui::UiRegistry::defaults().build(doc->root(), {}, router);
    REQUIRE(tree);
    auto* menu = dynamic_cast<ui::MenuBar&>(*(*tree)->findByName("bar")).menuAt(0);
    auto& button = dynamic_cast<ui::Button&>(*(*tree)->findByName("edit"));
    REQUIRE(menu);
    CHECK(!button.isEnabled() && !menu->isItemEnabled(0));
    CHECK(!menu->trigger(0));
    (void)router->dispatch(ui::Key::F2, ui::Modifier::None);
    CHECK_EQ(calls, 0);
    enabled = true;
    target->invalidate();
    CHECK(button.isEnabled() && menu->isItemEnabled(0));
    CHECK(menu->trigger(0));
    button.clicked.emit();
    CHECK(router->dispatch(ui::Key::F2, ui::Modifier::None));
    CHECK_EQ(calls, 3);
    CHECK(!ui::UiRegistry::defaults().diagnostics("menubar menus=A;B;a;F2|A;C;b;F2").empty());
}

TEST_CASE("forms.columns_mapping_and_permissions") {
    struct Model final : ui::TableModel {
        int sorted = -1;
        int rowCount() const override { return 1; }
        int columnCount() const override { return 2; }
        std::string cellText(int, int c) const override { return c ? "Bee" : "Aye"; }
        void sort(int c, bool) override { sorted = c; }
    };
    auto tree = ui::UiRegistry::defaults().build(
        {"tableview",
         {{"columnsSpec", "b;Title;110;center;true;true|a;Number;75;right;false;false"},
          {"sorting", "true"},
          {"editable", "true"},
          {"sampleRows", "sample;5"}},
         {}});
    REQUIRE(tree);
    auto& t = dynamic_cast<ui::TableView&>(**tree);
    CHECK(t.model()->cellText(0, 0) == "sample");
    auto data = std::make_shared<Model>();
    CHECK(!t.setMappedModel(data, std::array<std::string, 2>{"a", "c"}));
    CHECK(t.model()->rowCount() == 1);
    REQUIRE(t.setMappedModel(data, std::array<std::string, 2>{"a", "b"}));
    CHECK(t.columnOrder() == std::vector<int>({1, 0}));
    CHECK_EQ(t.columnWidth(1), 110.0f);
    CHECK_EQ(t.columnWidth(0), 75.0f);
    ui::Window window({.size = {400, 250}});
    window.setContent(std::move(*tree));
    REQUIRE(!window.renderToImage().isNull());
    window.dispatchMousePress({22, 10});
    window.dispatchMouseRelease({22, 10});
    CHECK_EQ(data->sorted, 1);
    t.moveColumn(0, 1);
    data->sorted = -1;
    window.dispatchMousePress({22, 10});
    window.dispatchMouseRelease({22, 10});
    CHECK_EQ(data->sorted, -1);
    auto before = t.childCount();
    t.beginEdit(0, 0);
    CHECK_EQ(t.childCount(), before);
    t.beginEdit(0, 1);
    CHECK(t.childCount() > before);
    t.cancelEdit();
    CHECK(!ui::parseUiRows("columnsSpec", "x;A;-5;left;true;false"));
    CHECK(!ui::parseUiRows("columnsSpec", "x;A;5;top;true;false"));
}

TEST_CASE("forms.draft_submit_and_rollback") {
    auto doc = ui::UiResource::parse(
        R"(panel dialog=true title=Edit width=420 height=240 applyText=Apply
  textbox name=port text=@{p} required=true minimum=1 maximum=65535 maxLength=6 tabIndex=2
  textbox name=host text=@{h} required=true minLength=2 tabIndex=1
  textarea name=description readOnly=true text=${h}
  radiobutton name=one group=alpha checked=@{a}
  radiobutton name=two group=alpha checked=@{b}
  radiobutton name=three group=beta checked=true)");
    REQUIRE(doc);
    ui::FormSession draft({{"p", "80"}, {"h", "aa"}, {"a", "true"}, {"b", "false"}});
    auto& fields = *draft.fields();
    int count = 0;
    auto save = [&](const auto&) -> ui::Status {
        ++count;
        return {};
    };
    draft.addRule("port", [](auto& values) -> ui::Status {
        if (values.at("h") == "aa" && values.at("p") == "22")
            return std::unexpected(ui::Error::make(ui::ErrorCode::InvalidArgument, "reserved"));
        return {};
    });
    auto built = ui::Dialog::fromForm(ui::UiRegistry::defaults(), doc->root(), draft.fields(), {},
                                      [&] { return draft.apply(doc->root(), save).has_value(); });
    REQUIRE(built);
    auto& dialog = **built;
    auto& root = *dialog.bodyWidget();
    auto& port = dynamic_cast<ui::TextBox&>(*root.findByName("port"));
    auto& host = dynamic_cast<ui::TextBox&>(*root.findByName("host"));
    CHECK(dynamic_cast<ui::TextArea&>(*root.findByName("description")).isReadOnly());
    CHECK(!draft.dirty());
    port.setText("-");
    CHECK(fields.value("p") == "-");
    CHECK(!draft.apply(doc->root(), save));
    CHECK(draft.invalidControl() == "port");
    CHECK(!fields.set("p", "1234567"));
    port.setText("22");
    CHECK(!draft.apply(doc->root(), save));
    CHECK_EQ(count, 0);
    host.setText("bb");
    CHECK(!draft.apply(doc->root(), [](auto&) -> ui::Status {
        return std::unexpected(ui::Error::make(ui::ErrorCode::Io, "denied"));
    }));
    CHECK(draft.dirty() && port.text() == "22");
    REQUIRE(draft.reset());
    CHECK(port.text() == "80" && host.text() == "aa");
    dynamic_cast<ui::RadioButton&>(*root.findByName("two")).setChecked(true);
    CHECK(fields.value("a") == "false" && fields.value("b") == "true");
    CHECK(dynamic_cast<ui::RadioButton&>(*root.findByName("three")).isChecked());
    dialog.dispatchKeyPress(ui::Key::Tab);
    CHECK(host.hasFocus());
    dialog.dispatchKeyPress(ui::Key::Tab);
    CHECK(port.hasFocus());
    REQUIRE(draft.apply(doc->root(), save));
    CHECK(!draft.dirty());
    built->reset();
    CHECK_EQ(fields.bindingCount(), 0u);
}

TEST_CASE("forms.calendar_and_container_bindings") {
    auto form = ui::UiResource::parse(R"(panel
  datepicker name=day date=@{day}
  daterangepicker name=range start=@{day} end=@{end}
  treeview name=tree nodes="Line/PLC|Line/HMI"
  imageview stretchImage=true
  scrollbar name=scroll value=@{pos} max=25 page=5
  tabview name=tabs current=@{tab}
    panel title=A
    panel title=B)");
    REQUIRE(form);
    auto fields = std::make_shared<ui::UiBindingContext>(
        ui::UiBindings{{"day", "2024-02-29"}, {"end", "2024-03-01"}, {"pos", "5"}, {"tab", "1"}});
    auto made = ui::UiRegistry::defaults().buildLive(form->root(), fields);
    REQUIRE(made);
    auto& tabs = dynamic_cast<ui::TabView&>(*(*made)->findByName("tabs"));
    CHECK(tabs.currentIndex() == 1);
    tabs.setCurrentIndex(0);
    CHECK(fields->value("tab") == "0" && !fields->set("tab", "2"));
    CHECK(!fields->set("day", "2025-02-29"));
    CHECK(!fields->set("day", "1899-01-01"));
    CHECK(fields->value("day") == "2024-02-29");
    dynamic_cast<ui::DateRangePicker&>(*(*made)->findByName("range")).setEndDate({2024, 4, 1});
    CHECK(fields->value("end") == "2024-04-01");
    CHECK(!fields->set("pos", "30"));
    dynamic_cast<ui::ScrollBar&>(*(*made)->findByName("scroll")).setValue(10);
    CHECK(fields->value("pos") == "10");
}
