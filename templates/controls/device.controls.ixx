// Standalone application module. The same registry supplies tools and both running applications.
module;
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
export module device.controls;
import std;
import aurora.core;
import aurora.ui;

export namespace device {
namespace ui = aurora;

namespace fs = std::filesystem;

inline fs::path appDirectory() {
    std::wstring path(32768, L'\0');
    auto count = GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size()));
    if (!count || count >= path.size()) throw std::runtime_error("Cannot locate executable");
    path.resize(count);
    return fs::path(path).parent_path();
}

inline fs::path environmentPath(const wchar_t* name) {
    std::wstring path(32768, L'\0');
    auto count = GetEnvironmentVariableW(name, path.data(), static_cast<DWORD>(path.size()));
    if (!count || count >= path.size()) return {};
    path.resize(count);
    return fs::path(path);
}

inline std::string display(const fs::path& path) {
    const auto bytes = path.u8string();
    return {bytes.begin(),bytes.end()};
}

inline constexpr double minimumPercent = 0;
inline constexpr double maximumPercent = 100;

class Gauge final : public ui::ProgressBar {
public:
    explicit Gauge(std::string_view value) {
        setShowText(true);
        updatePercent(value);
    }
    void updatePercent(std::string_view value) { setValue(static_cast<float>(std::stod(std::string(value)) / maximumPercent)); }
    int percent() const { return static_cast<int>(std::lround(value() * 100)); }
};

inline ui::Status checkPercent(std::string_view text) {
    double value{};
    const auto end = text.data() + text.size();
    auto result = std::from_chars(text.data(), end, value);
    if (result.ec != std::errc{} || result.ptr != end || !std::isfinite(value) || value < minimumPercent || value > maximumPercent)
        return std::unexpected(ui::Error::make(ui::ErrorCode::InvalidArgument, std::format("Enter a number from {} to {}",minimumPercent, maximumPercent)));
    return {};
}

// Older SDKs can still use the runtime validator and version 1 metadata.
template<class Registry>
inline void registerGauge(Registry& registry) {
    registry.registerType("gauge", {{"percent", ui::UiAttributeKind::Number}},
        [](const ui::UiNode& node) -> ui::Result<std::unique_ptr<ui::Widget>> {
            const auto value = node.attribute("percent", "0");
            if (auto ok = checkPercent(value); !ok) return std::unexpected(ok.error());
            return std::make_unique<Gauge>(value);
        }).value();
    if constexpr (requires { registry.setNumberRange("gauge", "percent", {minimumPercent, maximumPercent}); })
        registry.setNumberRange("gauge", "percent", {minimumPercent, maximumPercent}).value();
    registry.registerBinding("gauge", "percent", {
        .write = [](ui::Widget& w, const std::string& text) { dynamic_cast<Gauge&>(w).updatePercent(text); },
        .validate = [](const ui::Widget&, std::string_view text) { return checkPercent(text); }
    }).value();
}

template<class Registry>
inline bool exportSchema(const Registry& registry) {
    std::filesystem::create_directories("schema");
    std::ofstream out("schema/gauge.aurora.schema", std::ios::binary);
    if constexpr (requires { registry.exportSchema("gauge", 2); })
        out << registry.exportSchema("gauge", 2).value();
    else
        out << registry.exportSchema("gauge").value();
    out.close();
    return out.good();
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
        fields->set("percent", "64").value();
        fields->set("error", "").value();
    }

    ui::Result<std::unique_ptr<ui::Widget>> open() const {
        auto path = appDirectory() / "resources" / "form.aurora.ui";
        auto doc = ui::UiResource::load(path);
        if (!doc) return std::unexpected(ui::Error::make(ui::ErrorCode::Io,
            display(path) + ": " + doc.error().message));
        // Check application-specific names and command IDs without modifying the document.
        std::unordered_set<std::string> names;
        const auto check = [&](auto&& self, const ui::UiNode& n) -> ui::Status {
            auto name = n.attribute("name");
            if (!name.empty() && !names.insert(name).second)
                return std::unexpected(ui::Error::make(ui::ErrorCode::InvalidArgument, "duplicate name: " + name));
            for (auto& [key, kind] : registry.attributes(n.type))
                if (kind == ui::UiAttributeKind::Command && n.has(key) && !target->contains(n.attribute(key)))
                    return std::unexpected(ui::Error::make(ui::ErrorCode::NotFound,
                        name + "." + key + ": unknown command " + n.attribute(key)));
            for (const auto& child : n.children)
                if (auto ok = self(self, child); !ok) return ok;
            return {};
        };
        if (auto ok = check(check,doc->root()); !ok) return std::unexpected(ok.error());
        return registry.buildLive(doc->root(), fields, router);
    }
};
} // namespace device
