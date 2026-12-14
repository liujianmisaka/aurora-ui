module device.controls;
import std;
import aurora.core;
import aurora.ui;

namespace device {
ui::UiRegistry::Control gaugeControl() {
    ui::UiRegistry::Control spec;
    auto& info = spec.info;
    info.type = "gauge";
    info.title = "Gauge";
    info.category = "Device";
    info.description = "Scale percentage into an engineering range";
    info.size = {200, 32};
    info.properties["percent"] = {.kind = ui::UiAttributeKind::Number,
                                  .initial = "0",
                                  .range = ui::UiNumberRange{minimumPercent, maximumPercent},
                                  .category = "Data",
                                  .description = "Input percentage"};
    for (auto key : {"minimum", "maximum", "warning"})
        info.properties[key] = {.kind = ui::UiAttributeKind::Number,
                                .initial = std::string_view(key) == "minimum" ? "0" : "100"};
    info.properties["unit"].initial = "%";
    info.properties["showText"] = {.kind = ui::UiAttributeKind::Boolean, .initial = "true"};
    spec.factory = [](const ui::UiNode& n) -> ui::Result<std::unique_ptr<ui::Widget>> {
        auto g = std::make_unique<Gauge>(n.attribute("percent"));
        g->low = std::stod(n.attribute("minimum"));
        g->high = std::stod(n.attribute("maximum"));
        if (g->high <= g->low) throw std::invalid_argument("invalid gauge scale");
        g->warning = std::stod(n.attribute("warning"));
        g->unit = n.attribute("unit");
        g->setShowText(n.attribute("showText") == "true");
        return g;
    };
    spec.bindings["percent"].write = [](ui::Widget& w, const std::string& value) {
        dynamic_cast<Gauge&>(w).updatePercent(value);
    };
    return spec;
}

ui::UiRegistry::Control statusControl() {
    ui::UiRegistry::Control spec;
    auto& info = spec.info;
    info.type = "statusindicator";
    info.title = "Status indicator";
    info.category = "Device";
    info.description = "Theme-aware device status";
    info.properties["state"] = {.initial = "offline",
                                .choices = {"offline", "online", "alarm"},
                                .category = "Data",
                                .description = "Connection state"};
    spec.factory = [](const ui::UiNode& n) { return std::make_unique<StatusIndicator>(n.attribute("state")); };
    spec.bindings["state"].write = [](ui::Widget& w, const std::string& state) {
        dynamic_cast<StatusIndicator&>(w).setState(state);
    };
    return spec;
}

ui::UiRegistry::Control endpointControl(std::filesystem::path resources) {
    ui::UiRegistry::Control spec;
    auto& info = spec.info;
    info.type = "endpointeditor";
    info.title = "Endpoint editor";
    info.category = "Device";
    info.description = "Address, port and transport";
    info.size = {424, 132};
    info.role = ui::UiControlRole::Composite;
    spec.factory = [resources](const ui::UiNode& n) {
        return std::make_unique<EndpointEditor>(resources / "endpointeditor.aurora.ui", n);
    };
    using Box = ui::TextBox& (EndpointEditor::*)();
    auto text = [&](std::string key, Box get, std::string initial, size_t limit) {
        info.properties[key] = {.initial = initial, .category = "Connection"};
        spec.bindings[key] = {
            .write = [get](ui::Widget& w,
                           const std::string& value) { (dynamic_cast<EndpointEditor&>(w).*get)().setText(value); },
            .observe =
                [get](ui::Widget& w, auto emit) {
                    auto& box = (dynamic_cast<EndpointEditor&>(w).*get)();
                    return box.textChanged.connect([&box, emit] { emit(box.text()); });
                },
            .validate = [limit](const ui::Widget&, std::string_view v) -> ui::Status {
                if (ui::utf8ToWide(v).size() > limit)
                    return std::unexpected(ui::Error::make(ui::ErrorCode::InvalidArgument, "Field too long"));
                return {};
            }};
    };
    text("address", &EndpointEditor::address, "", 120);
    text("port", &EndpointEditor::port, "502", 5);
    info.properties["protocol"] = {.initial = "tcp", .choices = {"tcp", "udp"}, .category = "Connection"};
    spec.bindings["protocol"] = {.write =
                                     [](ui::Widget& w, const std::string& v) {
                                         auto& box = dynamic_cast<EndpointEditor&>(w).protocol();
                                         box.setCurrentIndex(box.indexOfValue(v));
                                     },
                                 .observe =
                                     [](ui::Widget& w, auto emit) {
                                         auto& box = dynamic_cast<EndpointEditor&>(w).protocol();
                                         return box.currentChanged.connect(
                                             [&box, emit](int) { emit(box.currentValue()); });
                                     }};
    auto event = [&](std::string key, auto signal) {
        info.properties[key].kind = ui::UiAttributeKind::Command;
        spec.events[key] = [signal](ui::Widget& w, auto router, std::string id) {
            (dynamic_cast<EndpointEditor&>(w).*signal).connect([router, id] { router->execute(id); });
        };
    };
    event("onTest", &EndpointEditor::testRequested);
    event("onChange", &EndpointEditor::changed);
    return spec;
}

ui::Status registerLibrary(ui::UiRegistry& registry, const std::filesystem::path& resources) {
    return registry.registerControls({gaugeControl(), statusControl(), endpointControl(resources)});
}
void registerGauge(ui::UiRegistry& registry) {
    registry.registerControls({gaugeControl()}).value();
}
bool exportSchema(const ui::UiRegistry& registry) {
    std::filesystem::create_directories("schema");
    for (auto& type : registry.nodeTypes()) {
        if (!registry.describe(type)) continue;
        std::ofstream out("schema/" + type + ".aurora.schema", std::ios::binary);
        out << registry.exportSchema(type, 3).value();
        out.close();
        if (!out.good()) return false;
    }
    return true;
}
} // namespace device
