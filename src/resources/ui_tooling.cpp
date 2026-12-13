module aurora.ui;

import std;

namespace aurora {
namespace {
using Kind = UiAttributeKind;
constexpr std::array<std::string_view, 10> kinds{
    "text", "number", "bool", "numbers", "command", "layout", "spacing", "columns", "index", "dock"};

Status readSchema(UiRegistry& candidate, const std::filesystem::path& path) {
    std::ifstream input(path, std::ios::binary);
    const auto invalid = [&] {
        return std::unexpected(Error::make(ErrorCode::InvalidFormat, "invalid schema: " + path.string()));
    };
    std::string header, version, type;
    if (!(input >> header >> version >> type) || header != "AuroraSchema" || (version != "1" && version != "2")) return invalid();
    std::vector<std::pair<std::string, UiNumberRange>> limits;
    UiRegistry::Attributes attrs;
    for (std::string key, token; input >> key;) {
        if (!(input >> token)) return invalid();
        if (version == "2" && key == "@range") {
            UiNumberRange range{};
            if (!(input >> range.minimum >> range.maximum)) return invalid();
            limits.emplace_back(token, range);
            continue;
        }
        const auto kind = std::ranges::find(kinds, token);
        if (kind == kinds.end() || !attrs.emplace(key, static_cast<Kind>(kind - kinds.begin())).second)
            return invalid();
    }
    if (!input.eof()) return invalid();
    auto registered = candidate.registerType(type, std::move(attrs), [type](const UiNode& n) {
        return std::make_unique<Label>("[" + type + "] " + n.attribute("text", n.attribute("name")));
    });
    if (!registered) return registered;
    for (const auto& [key, range] : limits)
        if (!candidate.setNumberRange(type, key, range)) return invalid();
    return {};
}
}  // namespace

Result<std::string> UiRegistry::exportSchema(std::string_view type) const {
    return exportSchema(type, 1);
}

Result<std::string> UiRegistry::exportSchema(std::string_view type, int version) const {
    if (version != 1 && version != 2)
        return std::unexpected(Error::make(ErrorCode::InvalidArgument, "unsupported schema version"));
    if (!entries_.contains(type))
        return std::unexpected(Error::make(ErrorCode::NotFound, "unknown node: " + std::string(type)));
    std::string schema = std::format("AuroraSchema {} {}", version, type) + "\n";
    const auto common = attributes({});
    for (const auto& [key, kind] : attributes(type)) {
        if (!common.contains(key)) schema += std::format("{} {}\n", key, kinds.at(static_cast<std::size_t>(kind)));
    }
    if (version == 2) {
        for (const auto& [key, range] : entries_.find(type)->second.ranges)
            schema += std::format("@range {} {} {}\n", key, range.minimum, range.maximum);
    }
    return schema;
}

Status UiRegistry::discoverSchemas(const std::filesystem::path& directory) {
    std::vector<std::filesystem::path> files;
    try {
        for (const auto& entry : std::filesystem::directory_iterator(directory)) {
            if (entry.path().filename().string().ends_with(".aurora.schema") &&
                !entry.is_symlink() && entry.is_regular_file()) {
                if (entry.file_size() > 65536)
                    return std::unexpected(Error::make(ErrorCode::InvalidFormat, "oversized schema"));
                files.push_back(entry.path());
            }
        }
    } catch (const std::filesystem::filesystem_error& ex) {
        return std::unexpected(Error::make(ErrorCode::Io, ex.what()));
    }
    std::ranges::sort(files);
    auto candidate = *this;
    for (const auto& file : files)
        if (auto ok = readSchema(candidate, file); !ok) return ok;
    auto proxies = proxies_;
    for (const auto& [type, entry] : candidate.entries_)
        if (!entries_.contains(type)) proxies.insert(type);
    proxies_.swap(proxies);
    entries_.swap(candidate.entries_);
    return {};
}

std::string inspectWidgetTree(const Widget& root) {
    std::string report;
    const auto visit = [&](auto&& self, const Widget& w, std::size_t depth) -> void {
        auto rect = w.geometry();
        report += std::format("{}{} {} x={} y={} width={} height={} {} {}{}\n",
            std::string(depth * 2, ' '), w.className(), w.name(), rect.x, rect.y, rect.width, rect.height,
            w.isVisible() ? "visible" : "hidden", w.isEnabled() ? "enabled" : "disabled",
            w.layout() ? " layout" : "");
        for (const auto* child : w.children()) self(self, *child, depth + 1);
    };
    visit(visit, root, 0);
    return report;
}
}  // namespace aurora
