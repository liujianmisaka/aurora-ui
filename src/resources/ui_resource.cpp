// Aurora UI: .aurora.ui parser and widget builder.
module aurora.ui;

import std;
import :ui_syntax;

namespace aurora {

Result<UiResource> UiResource::parse(std::string_view text) {
    struct FlatNode {
        std::string type;
        std::unordered_map<std::string, std::string> attributes;
        int depth = 0;
    };
    std::vector<FlatNode> flat;
    std::size_t line_number = 0;
    std::size_t position = 0;
    while (position <= text.size()) {
        const std::size_t newline = text.find('\n', position);
        const std::string_view line = text.substr(
            position, newline == std::string_view::npos ? std::string_view::npos
                                                        : newline - position);
        ++line_number;
        position = newline == std::string_view::npos ? text.size() + 1 : newline + 1;
        const auto start = line.find_first_not_of(" \t\r");
        if (start == std::string_view::npos) continue;
        const auto parsed = line.substr(start);
        if (parsed.empty() || parsed[0] == '#') {
            continue;
        }
        auto fields = detail::tokenize(parsed);
        if (!fields) return std::unexpected(fields.error());
        const auto& tokens = *fields;
        if (tokens.empty()) {
            continue;
        }
        if (tokens[0] == "end") {
            continue;
        }
        FlatNode node;
        node.type = tokens[0];
        const std::size_t indent = line.find_first_not_of(" \t");
        node.depth = static_cast<int>((indent == std::string_view::npos ? 0 : indent) / 2);
        for (std::size_t index = 1; index < tokens.size(); ++index) {
            const std::string& token = tokens[index];
            const std::size_t equals = token.find('=');
            if (equals == std::string::npos) {
                return std::unexpected(Error::make(
                    ErrorCode::InvalidFormat,
                    "expected key=value at line " + std::to_string(line_number)));
            }
            node.attributes[token.substr(0, equals)] = token.substr(equals + 1);
        }
        flat.push_back(std::move(node));
    }
    if (flat.empty()) {
        return std::unexpected(Error::make(ErrorCode::InvalidFormat, "empty UI resource"));
    }
    std::size_t index = 0;
    std::function<UiNode(int)> build = [&](int expected_depth) -> UiNode {
        UiNode node;
        node.type = flat[index].type;
        node.attributes = std::move(flat[index].attributes);
        const int node_depth = flat[index].depth;
        ++index;
        while (index < flat.size() && flat[index].depth > node_depth) {
            node.children.push_back(build(expected_depth + 1));
        }
        return node;
    };
    UiResource resource;
    resource.root_ = build(0);
    if (index != flat.size()) {
        return std::unexpected(Error::make(ErrorCode::InvalidFormat, "multiple root nodes"));
    }
    return resource;
}
Result<UiResource> UiResource::load(const std::filesystem::path& path) {
    std::ifstream stream(path, std::ios::binary);
    if (!stream) {
        return std::unexpected(Error::make(ErrorCode::Io, "cannot open UI resource"));
    }
    std::string text((std::istreambuf_iterator<char>(stream)),
                     std::istreambuf_iterator<char>());
    return parse(text);
}

Status UiResource::compileFile(const std::filesystem::path& input,
                               const std::filesystem::path& output) {
    std::ifstream source(input, std::ios::binary);
    if (!source) {
        return std::unexpected(Error::make(ErrorCode::Io, "cannot open UI resource input"));
    }
    std::string text((std::istreambuf_iterator<char>(source)),
                     std::istreambuf_iterator<char>());
    Result<UiResource> parsed = parse(text);
    if (!parsed.has_value()) {
        return std::unexpected(parsed.error());
    }
    std::ofstream compiled(output, std::ios::binary | std::ios::trunc);
    if (!compiled) {
        return std::unexpected(Error::make(ErrorCode::Io, "cannot open compiled output"));
    }
    constexpr char kMagic[8] = {'A', 'U', 'R', 'O', 'R', 'U', 'I', '1'};
    const std::uint32_t size = static_cast<std::uint32_t>(text.size());
    compiled.write(kMagic, sizeof(kMagic));
    compiled.write(reinterpret_cast<const char*>(&size), sizeof(size));
    compiled.write(text.data(), static_cast<std::streamsize>(text.size()));
    if (!compiled) {
        return std::unexpected(Error::make(ErrorCode::Io, "cannot write compiled resource"));
    }
    return {};
}

Result<UiResource> UiResource::loadCompiled(const std::filesystem::path& path) {
    std::ifstream stream(path, std::ios::binary);
    if (!stream) {
        return std::unexpected(Error::make(ErrorCode::Io, "cannot open compiled UI resource"));
    }
    char magic[8]{};
    std::uint32_t size = 0;
    stream.read(magic, sizeof(magic));
    stream.read(reinterpret_cast<char*>(&size), sizeof(size));
    constexpr char kMagic[8] = {'A', 'U', 'R', 'O', 'R', 'U', 'I', '1'};
    if (std::memcmp(magic, kMagic, sizeof(kMagic)) != 0 || size > 16U * 1024U * 1024U) {
        return std::unexpected(Error::make(ErrorCode::InvalidFormat,
                                           "invalid compiled UI resource header"));
    }
    std::string text(size, '\0');
    stream.read(text.data(), static_cast<std::streamsize>(size));
    if (!stream) {
        return std::unexpected(Error::make(ErrorCode::Io, "truncated compiled UI resource"));
    }
    return parse(text);
}

ResourceWatcher::ResourceWatcher(std::filesystem::path path) : path_(std::move(path)) {
    poll();
}

void ResourceWatcher::poll() {
    std::error_code error;
    const std::filesystem::file_time_type write_time =
        std::filesystem::last_write_time(path_, error);
    if (error) {
        return;
    }
    if (loaded_ && write_time == last_write_) {
        return;
    }
    Result<UiResource> resource =
        path_.extension() == ".auroraui" ? UiResource::loadCompiled(path_)
                                         : UiResource::load(path_);
    if (!resource.has_value()) {
        return;
    }
    resource_ = std::move(*resource);
    last_write_ = write_time;
    loaded_ = true;
    changed.emit();
}

Result<std::unique_ptr<Widget>> UiBuilder::build(const UiNode& node) {
    return UiRegistry::defaults().build(node, {});
}

Result<std::unique_ptr<Widget>> UiBuilder::build(const UiNode& node, const Bindings& bindings) {
    return UiRegistry::defaults().build(node, bindings);
}

}  // namespace aurora



