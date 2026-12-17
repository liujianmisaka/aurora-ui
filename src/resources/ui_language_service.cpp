// Aurora UI: lightweight .aurora.ui language service (diagnostics/completion).
module aurora.ui;

import std;
import :ui_syntax;

namespace aurora {

std::vector<std::string> UiRegistry::nodeTypes() const {
    std::vector<std::string> names;
    for (const auto& entry : entries_) names.push_back(entry.first);
    return names;
}

std::vector<UiDiagnostic> UiRegistry::diagnostics(std::string_view source) const {
    std::vector<UiDiagnostic> result;
    std::size_t position = 0;
    int line_number = 0;
    int previous_depth = 0;
    UiFieldSchema declared;
    while (position <= source.size()) {
        const std::size_t newline = source.find('\n', position);
        const std::string_view raw = source.substr(
            position, newline == std::string_view::npos ? source.size() - position
                                                        : newline - position);
        ++line_number;
        position = newline == std::string_view::npos ? source.size() + 1 : newline + 1;
        const std::size_t indent = raw.find_first_not_of(" \t");
        if (indent == std::string_view::npos) {
            continue;
        }
        const std::string_view line = raw.substr(indent);
        if (line.empty() || line[0] == '#') {
            continue;
        }
        const int depth = static_cast<int>(indent / 2);
        if (depth > previous_depth + 1) {
            result.push_back({line_number, 1, "error", "indentation jumps more than one level"});
        }
        auto fields = detail::tokenize(line);
        if (!fields) {
            result.push_back({line_number, 1, "error", fields.error().message});
            continue;
        }
        const auto& tokens = *fields;
        if (tokens.empty()) {
            continue;
        }
        const std::string_view type = tokens.front();
        if (type == "end") continue;
        const auto schema = attributes(type);
        for (const auto& token : tokens) {
            if (!token.starts_with("fields=")) continue;
            auto parsed = parseUiFields(std::string_view(token).substr(7));
            if (!parsed || depth != 0)
                result.push_back({line_number, 1, "error", parsed ? "declare fields on the form root" : parsed.error().message});
            else declared = std::move(*parsed);
        }
        if (!entries_.contains(type)) {
            result.push_back({line_number, 1, "error", "unknown node type: " + std::string(type)});
        }
        for (std::size_t index = 1; index < tokens.size(); ++index) {
            const std::string& token = tokens[index];
            const std::size_t equals = token.find('=');
            if (equals == std::string::npos) {
                result.push_back(
                    {line_number, static_cast<int>(indent) + 1, "error", "expected key=value"});
                continue;
            }
            const std::string_view key = std::string_view(token).substr(0, equals);
            const std::string_view value = std::string_view(token).substr(equals + 1);
            if (!schema.contains(key)) {
                result.push_back({line_number, static_cast<int>(indent) + 1, "warning",
                                  "unknown attribute: " + std::string(key)});
            }
            // Local extensions can support snapshot substitution before a live observer is registered.
            if (detail::isBinding(value) && (defaults().entries_.contains(type) || describe(type))) {
                const auto mode = bindingMode(type, key);
                if (mode == UiBindingMode::Static || (mode == UiBindingMode::Read && value.front() == '@')) {
                    result.push_back({line_number, static_cast<int>(indent) + 1, "warning",
                        (mode == UiBindingMode::Static ? "no live binding: " : "no write-back: ") +
                        std::string(type) + "." + std::string(key)});
                }
            }
            if (auto valid = checkField(declared, type, key, value); !valid)
                result.push_back({line_number, static_cast<int>(indent) + 1, "error", valid.error().message});
            if (auto valid = validateAttribute(type, key, value); !valid) {
                result.push_back({line_number, static_cast<int>(indent) + 1, "error", valid.error().message});
            }
        }
        previous_depth = depth;
    }
    if (std::ranges::none_of(result, [](const auto& item) { return item.severity == "error"; })) {
        const Result<UiResource> parsed = UiResource::parse(source);
        if (!parsed) {
            result.push_back({1, 1, "error", parsed.error().message});
        } else if (auto ok = validateForm(parsed->root()); !ok) {
            result.push_back({1, 1, "error", ok.error().message});
        } else {
            auto visit = [&](auto&& self, const UiNode& n) -> void {
                if (describe(n.type) && !isContainer(n.type) && !n.children.empty())
                    result.push_back({1, 1, "error", n.type + " cannot contain children"});
                for (const auto& child : n.children) self(self, child);
            };
            visit(visit, parsed->root());
        }
    }
    return result;
}

std::vector<std::string> UiRegistry::completions(std::string_view prefix) const {
    std::set<std::string> matches;
    for (const auto& [name, entry] : entries_) {
        if (name.starts_with(prefix)) matches.insert(name);
        for (const auto& attr : entry.attributes) {
            if (attr.first.starts_with(prefix)) matches.insert(attr.first + "=");
        }
    }
    return {matches.begin(), matches.end()};
}

std::vector<std::string> UiLanguageService::nodeTypes() {
    return UiRegistry::defaults().nodeTypes();
}

std::vector<UiDiagnostic> UiLanguageService::diagnostics(std::string_view source) {
    return UiRegistry::defaults().diagnostics(source);
}

std::vector<std::string> UiLanguageService::completions(std::string_view prefix) {
    return UiRegistry::defaults().completions(prefix);
}

}  // namespace aurora
