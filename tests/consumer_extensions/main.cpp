// An out-of-tree control using public APIs only.
import std;
import aurora.core;
import aurora.ui;

namespace ui = aurora;

class Gauge final : public ui::Widget {
public:
    explicit Gauge(double value) : Widget("Gauge"), value_(value) {}

    ui::AccessibleInfo accessibility() override {
        ui::AccessibleInfo info;
        info.role = ui::AccessibleRole::Slider;
        info.range = ui::AccessibleRange{value_, 0, 100, 1,
            [this](double value) { value_ = std::clamp(value, 0.0, 100.0); }};
        return info;
    }

private:
    double value_;
};

int main() {
    ui::Application app("External control");
    auto registry = std::make_shared<ui::UiRegistry>();
    auto registered = registry->registerType("gauge", {{"percent", ui::UiAttributeKind::Number}},
        [](const ui::UiNode& node) -> ui::Result<std::unique_ptr<ui::Widget>> {
            return std::make_unique<Gauge>(std::stod(node.attribute("percent", "0")));
        });
    if (!registered || registry->completions("perc").empty()) return 1;
    auto schema = registry->exportSchema("gauge");
    if (!schema || *schema != "AuroraSchema 1 gauge\npercent number\n") return 6;
    constexpr auto source = "gauge percent=@{load}";
    auto resource = ui::UiResource::parse(source);
    if (!resource || !registry->diagnostics(source).empty()) return 2;
    ui::UiDesigner designer(*resource, registry);
    auto control = designer.registry().build(designer.resource().root(), {{"load", "64"}});
    if (!control) return 3;
    auto info = (*control)->accessibility();
    if (!info.range || info.range->value != 64 || !info.range->set) return 4;
    info.range->set(77);
    auto updated = (*control)->accessibility();
    return updated.range && updated.range->value == 77 ? 0 : 5;
}
