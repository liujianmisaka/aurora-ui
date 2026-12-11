// Aurora UI: .aurora.ui parser and widget builder.
module;

#include <windows.h>

module aurora.ui;

import std;
import :internal;

namespace aurora {

namespace {

std::string trim(std::string_view text) {
    std::size_t start = 0;
    while (start < text.size() && std::isspace(static_cast<unsigned char>(text[start])) != 0) {
        ++start;
    }
    std::size_t end = text.size();
    while (end > start && std::isspace(static_cast<unsigned char>(text[end - 1])) != 0) {
        --end;
    }
    return std::string(text.substr(start, end - start));
}

void appendUnescaped(std::string& output, char escaped) {
    switch (escaped) {
        case 'n':
            output.push_back('\n');
            break;
        case 'r':
            output.push_back('\r');
            break;
        case 't':
            output.push_back('\t');
            break;
        default:
            output.push_back(escaped);
            break;
    }
}

std::vector<std::string> tokenize(std::string_view line) {    std::vector<std::string> tokens;
    std::size_t index = 0;
    while (index < line.size()) {
        while (index < line.size() &&
               std::isspace(static_cast<unsigned char>(line[index])) != 0) {
            ++index;
        }
        if (index >= line.size()) {
            break;
        }
        if (line[index] == '"') {
            ++index;
            std::string value;
            while (index < line.size() && line[index] != '"') {
                if (line[index] == '\\' && index + 1 < line.size()) {
                    appendUnescaped(value, line[index + 1]);
                    index += 2;
                    continue;
                }
                value.push_back(line[index]);
                ++index;
            }
            if (index < line.size()) {
                ++index;
            }
            tokens.push_back(std::move(value));
            continue;
        }
        const std::size_t key_start = index;
        while (index < line.size() &&
               std::isspace(static_cast<unsigned char>(line[index])) == 0 &&
               line[index] != '=') {
            ++index;
        }
        if (index < line.size() && line[index] == '=') {
            std::string token = std::string(line.substr(key_start, index - key_start)) + "=";
            ++index;
            if (index < line.size() && line[index] == '"') {
                ++index;
                while (index < line.size() && line[index] != '"') {
                    if (line[index] == '\\' && index + 1 < line.size()) {
                        appendUnescaped(token, line[index + 1]);
                        index += 2;
                        continue;
                    }
                    token.push_back(line[index]);
                    ++index;
                }
                if (index < line.size()) {
                    ++index;
                }
            } else {
                while (index < line.size() &&
                       std::isspace(static_cast<unsigned char>(line[index])) == 0) {
                    token.push_back(line[index]);
                    ++index;
                }
            }
            tokens.push_back(std::move(token));
            continue;
        }
        tokens.emplace_back(line.substr(key_start, index - key_start));
    }
    return tokens;
}
std::unique_ptr<Widget> createWidget(const UiNode& node, std::string& error) {
    const std::string& type = node.type;
    const std::string text = node.attribute("text");
    if (type == "panel") {
        return std::make_unique<Panel>();
    }
    if (type == "label") {
        return std::make_unique<Label>(text);
    }
    if (type == "button") {
        return std::make_unique<Button>(text);
    }
    if (type == "checkbox") {
        return std::make_unique<CheckBox>(text);
    }
    if (type == "textbox") {
        auto box = std::make_unique<TextBox>();
        box->setPlaceholder(node.attribute("placeholder"));
        box->setText(text);
        return box;
    }
    if (type == "textarea") {
        return std::make_unique<TextArea>(text);
    }
    if (type == "slider") {
        auto slider = std::make_unique<Slider>();
        if (node.has("min") || node.has("max")) {
            slider->setRange(std::stof(node.attribute("min", "0")),
                             std::stof(node.attribute("max", "100")));
        }
        if (node.has("value")) {
            slider->setValue(std::stof(node.attribute("value")));
        }
        return slider;
    }
    if (type == "progress") {
        auto progress = std::make_unique<ProgressBar>();
        if (node.has("value")) {
            progress->setValue(std::stof(node.attribute("value")));
        }
        return progress;
    }
    if (type == "chart") {
        auto chart = std::make_unique<Chart>();
        const std::string values = node.attribute("values");
        std::vector<double> parsed;
        std::size_t start = 0;
        while (start <= values.size()) {
            const std::size_t comma = values.find(',', start);
            const std::string item =
                trim(std::string_view(values).substr(start, comma == std::string::npos
                                                               ? std::string::npos
                                                               : comma - start));
            if (!item.empty()) {
                parsed.push_back(std::stod(item));
            }
            if (comma == std::string::npos) {
                break;
            }
            start = comma + 1;
        }
        if (!parsed.empty()) {
            chart->setValues(std::move(parsed));
        }
        return chart;
    }
    if (type == "colorpicker") {
        return std::make_unique<ColorPicker>();
    }
    if (type == "richtextlabel") {
        auto label = std::make_unique<RichTextLabel>();
        label->appendRun(TextRun{.text = text});
        return label;
    }
    error = "unsupported UI node type: " + type;
    return nullptr;
}

bool applyGeometry(Widget& widget, const UiNode& node, std::string& error) {
    if (!node.has("x") && !node.has("y") && !node.has("width") && !node.has("height")) {
        return true;
    }
    try {
        widget.setGeometry({std::stof(node.attribute("x", "0")),
                            std::stof(node.attribute("y", "0")),
                            std::stof(node.attribute("width", "100")),
                            std::stof(node.attribute("height", "30"))});
    } catch (const std::exception&) {
        error = "invalid geometry on node: " + node.type;
        return false;
    }
    return true;
}

UiNode resolveBindings(const UiNode& node, const UiBuilder::Bindings& bindings) {
    UiNode resolved = node;
    for (auto& [key, value] : resolved.attributes) {
        (void)key;
        if (value.size() < 4) {
            continue;
        }
        const bool braced = (value.starts_with("@{") || value.starts_with("${")) &&
                            value.ends_with("}");
        if (!braced) {
            continue;
        }
        const std::string name = value.substr(2, value.size() - 3);
        const auto found = bindings.find(name);
        if (found != bindings.end()) {
            value = found->second;
        }
    }
    for (UiNode& child : resolved.children) {
        child = resolveBindings(child, bindings);
    }
    return resolved;
}

Result<std::unique_ptr<Widget>> buildNode(const UiNode& node, const UiBuilder::Bindings& bindings) {
    const UiNode resolved = resolveBindings(node, bindings);
    std::string error;
    std::unique_ptr<Widget> widget = createWidget(resolved, error);
    if (widget == nullptr) {
        return std::unexpected(Error::make(ErrorCode::InvalidFormat, std::move(error)));
    }
    if (resolved.has("name")) {
        widget->setName(resolved.attribute("name"));
    }
    if (resolved.has("enabled")) {
        widget->setEnabled(resolved.attribute("enabled", "true") != "false");
    }
    if (resolved.has("visible")) {
        widget->setVisible(resolved.attribute("visible", "true") != "false");
    }
    if (resolved.has("variant")) {
        if (auto* button = dynamic_cast<Button*>(widget.get())) {
            const std::string variant = resolved.attribute("variant");
            button->setVariant(variant == "primary"   ? ButtonVariant::Primary
                               : variant == "ghost"   ? ButtonVariant::Ghost
                               : variant == "danger"  ? ButtonVariant::Danger
                                                      : ButtonVariant::Default);
        }
    }
    if (resolved.has("checked")) {
        if (auto* check = dynamic_cast<CheckBox*>(widget.get())) {
            check->setChecked(resolved.attribute("checked", "true") != "false");
        }
    }
    if (resolved.has("placeholder")) {
        if (auto* textbox = dynamic_cast<TextBox*>(widget.get())) {
            textbox->setPlaceholder(resolved.attribute("placeholder"));
        }
    }
    if (!applyGeometry(*widget, resolved, error)) {
        return std::unexpected(Error::make(ErrorCode::InvalidFormat, std::move(error)));
    }
    for (const UiNode& child : resolved.children) {
        Result<std::unique_ptr<Widget>> child_widget = buildNode(child, bindings);
        if (!child_widget.has_value()) {
            return std::unexpected(child_widget.error());
        }
        widget->addChild(std::move(*child_widget));
    }
    return widget;
}

}  // namespace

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
        const std::string parsed = trim(line);
        if (parsed.empty() || parsed[0] == '#') {
            continue;
        }
        const std::vector<std::string> tokens = tokenize(parsed);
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
    return buildNode(node, {});
}

Result<std::unique_ptr<Widget>> UiBuilder::build(const UiNode& node, const Bindings& bindings) {
    return buildNode(node, bindings);
}

}  // namespace aurora



