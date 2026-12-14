module aurora.ui;

import std;

namespace aurora {
namespace {
using Kind = UiAttributeKind;
constexpr std::array<std::string_view, 10> kinds{"text",   "number",  "bool",    "numbers", "command",
                                                 "layout", "spacing", "columns", "index",   "dock"};

Status readSchema(UiRegistry& candidate, const std::filesystem::path& path, std::optional<UiControlInfo>& metadata) {
    std::ifstream input(path, std::ios::binary);
    const auto invalid = [&] {
        return std::unexpected(Error::make(ErrorCode::InvalidFormat, "invalid schema: " + path.string()));
    };
    std::string header, version, type;
    if (!(input >> header >> version >> type) || header != "AuroraSchema" ||
        (version != "1" && version != "2" && version != "3"))
        return invalid();
    if (version == "3") {
        auto& info = metadata.emplace();
        info.type = type;
        int role = 0;
        if (!(input >> role >> info.size.width >> info.size.height >> std::quoted(info.title) >>
              std::quoted(info.category) >> std::quoted(info.description)) ||
            role < 0 || role > 2)
            return invalid();
        info.role = static_cast<UiControlRole>(role);
        for (std::string key, token; input >> key;) {
            int mode = 0;
            bool initial = false, limited = false;
            UiPropertyInfo prop;
            if (!(input >> token >> mode >> std::quoted(prop.category) >> std::quoted(prop.description) >> initial) ||
                mode < 0 || mode > 3)
                return invalid();
            auto kind = std::ranges::find(kinds, token);
            if (kind == kinds.end()) return invalid();
            prop.kind = static_cast<Kind>(kind - kinds.begin());
            prop.mode = static_cast<UiBindingMode>(mode);
            if (initial && !(input >> std::quoted(prop.initial.emplace()))) return invalid();
            if (!(input >> limited)) return invalid();
            if (limited) {
                auto& range = prop.range.emplace();
                if (!(input >> range.minimum >> range.maximum)) return invalid();
            }
            unsigned count = 0;
            if (!(input >> count) || count > 1024) return invalid();
            while (count--)
                if (!(input >> std::quoted(prop.choices.emplace_back()))) return invalid();
            if (!info.properties.emplace(key, std::move(prop)).second) return invalid();
        }
        if (!input.eof()) return invalid();
        return {};
    }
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
} // namespace

Result<std::string> UiRegistry::exportSchema(std::string_view type) const {
    return exportSchema(type, 1);
}

Result<std::string> UiRegistry::exportSchema(std::string_view type, int version) const {
    if (version == 3) {
        const auto* info = describe(type);
        if (!info) return std::unexpected(Error::make(ErrorCode::NotFound, "no V3 descriptor: " + std::string(type)));
        std::ostringstream out;
        out << std::setprecision(17) << "AuroraSchema 3 " << type << ' ' << static_cast<int>(info->role) << ' '
            << info->size.width << ' ' << info->size.height << ' ' << std::quoted(info->title) << ' '
            << std::quoted(info->category) << ' ' << std::quoted(info->description) << '\n';
        for (const auto& [key, prop] : info->properties) {
            out << key << ' ' << kinds.at(static_cast<size_t>(prop.kind)) << ' ' << static_cast<int>(prop.mode) << ' '
                << std::quoted(prop.category) << ' ' << std::quoted(prop.description) << ' '
                << prop.initial.has_value();
            if (prop.initial) out << ' ' << std::quoted(*prop.initial);
            out << ' ' << prop.range.has_value();
            if (prop.range) out << ' ' << prop.range->minimum << ' ' << prop.range->maximum;
            out << ' ' << prop.choices.size();
            for (const auto& option : prop.choices)
                out << ' ' << std::quoted(option);
            out << '\n';
        }
        if (out.str().size() > 65536) return std::unexpected(Error::make(ErrorCode::InvalidFormat, "oversized schema"));
        return out.str();
    }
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
            if (entry.path().filename().string().ends_with(".aurora.schema") && !entry.is_symlink() &&
                entry.is_regular_file()) {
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
    for (const auto& file : files) {
        std::optional<UiControlInfo> info;
        if (auto ok = readSchema(candidate, file, info); !ok) return ok;
        if (info) {
            Control control;
            control.info = std::move(*info);
            if (auto ok = candidate.installControl(std::move(control), true); !ok)
                return std::unexpected(Error::make(ErrorCode::InvalidFormat,
                                                   "invalid schema: " + file.string() + " " + ok.error().message));
        }
    }
    descriptions_.swap(candidate.descriptions_);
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
        report +=
            std::format("{}{} {} x={} y={} width={} height={} {} {}{}\n", std::string(depth * 2, ' '), w.className(),
                        w.name(), rect.x, rect.y, rect.width, rect.height, w.isVisible() ? "visible" : "hidden",
                        w.isEnabled() ? "enabled" : "disabled", w.layout() ? " layout" : "");
        for (const auto* child : w.children())
            self(self, *child, depth + 1);
    };
    visit(visit, root, 0);
    return report;
}
} // namespace aurora
