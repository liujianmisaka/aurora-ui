// Application-only path helpers, initial state and page commands.
module;
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
export module device.app;
export import device.controls;
import std;
import aurora.core;
import aurora.ui;

export namespace device {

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
    return {bytes.begin(), bytes.end()};
}

struct Page {
    ui::UiRegistry registry;
    std::shared_ptr<ui::UiBindingContext> fields = std::make_shared<ui::UiBindingContext>();
    std::shared_ptr<ui::CommandTarget> target = std::make_shared<ui::CommandTarget>();
    std::shared_ptr<ui::CommandRouter> router = std::make_shared<ui::CommandRouter>();

    Page() {
        registerLibrary(registry, appDirectory() / "resources").value();
        router->setActive(target);
        fields->setValidator("percent", checkPercent);
        fields->set("percent", "64").value();
        fields->set("error", "").value();
    }

    ui::Result<std::unique_ptr<ui::Widget>> open() const {
        auto path = appDirectory() / "resources" / "form.aurora.ui";
        auto doc = ui::UiResource::load(path);
        if (!doc)
            return std::unexpected(ui::Error::make(ui::ErrorCode::Io, display(path) + ": " + doc.error().message));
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
        if (auto ok = check(check, doc->root()); !ok) return std::unexpected(ok.error());
        return registry.buildLive(doc->root(), fields, router);
    }
};
} // namespace device
