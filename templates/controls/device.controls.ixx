// Standalone application module. The same registry supplies tools and both running applications.
export module device.controls;
import std;
import aurora.core;
import aurora.ui;

export namespace device {
namespace ui = aurora;

class Gauge final : public ui::ProgressBar {
public:
    explicit Gauge(std::string_view value) {
        setShowText(true);
        updatePercent(value);
    }
    void updatePercent(std::string_view value) { setValue(std::stof(std::string(value)) / 100.0f); }
    int percent() const { return static_cast<int>(std::lround(value() * 100)); }
};

inline ui::Status checkPercent(std::string_view text) {
    float value{};
    const auto end = text.data() + text.size();
    auto result = std::from_chars(text.data(), end, value);
    if (result.ec != std::errc{} || result.ptr != end || !std::isfinite(value) || value < 0 || value > 100)
        return std::unexpected(ui::Error::make(ui::ErrorCode::InvalidArgument, "Enter a number from 0 to 100"));
    return {};
}

inline void registerGauge(ui::UiRegistry& registry) {
    registry.registerType("gauge", {{"percent", ui::UiAttributeKind::Number}},
        [](const ui::UiNode& node) -> ui::Result<std::unique_ptr<ui::Widget>> {
            const auto value = node.attribute("percent", "0");
            if (auto ok = checkPercent(value); !ok) return std::unexpected(ok.error());
            return std::make_unique<Gauge>(value);
        }).value();
    registry.registerBinding("gauge", "percent", {
        .write = [](ui::Widget& w, const std::string& text) { dynamic_cast<Gauge&>(w).updatePercent(text); },
        .validate = [](const ui::Widget&, std::string_view text) { return checkPercent(text); }
    }).value();
}

inline bool exportSchema(const ui::UiRegistry& registry) {
    std::filesystem::create_directories("schema");
    std::ofstream out("schema/gauge.aurora.schema", std::ios::binary);
    out << registry.exportSchema("gauge").value();
    return out.flush().good();
}

struct Page {
    ui::UiRegistry registry;
    std::shared_ptr<ui::UiBindingContext> fields = std::make_shared<ui::UiBindingContext>();
    std::shared_ptr<ui::CommandTarget> target = std::make_shared<ui::CommandTarget>();
    std::shared_ptr<ui::CommandRouter> router = std::make_shared<ui::CommandRouter>();

    Page() {
        registerGauge(registry);
        router->setActive(target);
        fields->setValidator("percent", checkPercent);
    }
    // Literal sample values keep the form previewable before a device is connected.
    ui::Result<std::unique_ptr<ui::Widget>> open(const std::filesystem::path& path) {
        auto doc = ui::UiResource::load(path);
        if (!doc) return std::unexpected(doc.error());
        auto form = doc->root();
        for (auto& child : form.children) {
            if (child.type == "gauge") {
                auto initial = fields->set("percent", child.attribute("percent"));
                if (!initial) return std::unexpected(initial.error());
                child.attributes["percent"] = "@{percent}";
            }
            if (child.attribute("name") == "editor") child.attributes["text"] = "@{percent}";
        }
        return registry.buildLive(form, fields, router);
    }
    bool saveAndReopen(ui::Window& window) {
        auto form = ui::UiResource::load("form.aurora.ui").value().root();
        const auto value = fields->value("percent");
        for (auto& node : form.children)
            if (node.type == "gauge") node.attributes["percent"] = value;
        std::ofstream("saved.aurora.ui", std::ios::binary) << ui::UiResource::serialize(form);
        window.setContent(std::make_unique<ui::Panel>());
        if (fields->bindingCount() != 0 || !fields->set("percent", "0")) return false;
        auto reopened = open("saved.aurora.ui");
        if (!reopened || fields->value("percent") != value) return false;
        window.setContent(std::move(*reopened));
        auto* gauge = dynamic_cast<Gauge*>(window.content().findByName("reading"));
        return gauge && gauge->percent() == std::stoi(value) && !window.renderToImage().isNull();
    }
};
} // namespace device
