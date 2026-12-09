// Aurora UI: lightweight .aurora.ui language service (diagnostics/completion).
module;

#include <windows.h>

module aurora.ui;

import std;
import :internal;

namespace aurora {

namespace {

constexpr std::string_view kNodeTypes[] = {"panel", "label",   "button",  "checkbox",
                                           "textbox", "textarea", "slider", "progress",
                                           "chart", "colorpicker", "richtextlabel"};
constexpr std::string_view kAttributes[] = {
    "name",  "text",    "title", "placeholder", "x",      "y",    "width", "height",
    "min",   "max",     "value", "values",      "checked", "visible", "enabled"};

std::vector<std::string> splitTokens(std::string_view line) {
    std::vector<std::string> tokens;
    std::size_t index = 0;
    while (index < line.size()) {
        while (index < line.size() && (line[index] == ' ' || line[index] == '\t')) {
            ++index;
        }
        if (index >= line.size()) {
            break;
        }
        if (line[index] == '"') {
            const std::size_t start = index++;
            while (index < line.size() && line[index] != '"') {
                ++index;
            }
            if (index < line.size()) {
                ++index;
            }
            tokens.emplace_back(line.substr(start, index - start));
            continue;
        }
        const std::size_t start = index;
        while (index < line.size() && line[index] != ' ' && line[index] != '\t') {
            ++index;
        }
        tokens.emplace_back(line.substr(start, index - start));
    }
    return tokens;
}

bool contains(std::span<const std::string_view> values, std::string_view value) {
    return std::find(values.begin(), values.end(), value) != values.end();
}

bool isNumber(std::string_view value) {
    if (value.empty()) {
        return false;
    }
    const std::string text(value);
    char* end = nullptr;
    (void)std::strtod(text.c_str(), &end);
    return end != nullptr && end != text.c_str() && *end == '\0';
}

}  // namespace

std::vector<std::string> UiLanguageService::nodeTypes() {
    return {std::begin(kNodeTypes), std::end(kNodeTypes)};
}

std::vector<UiDiagnostic> UiLanguageService::diagnostics(std::string_view source) {
    std::vector<UiDiagnostic> result;
    std::size_t position = 0;
    int line_number = 0;
    int previous_depth = 0;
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
        if (line.starts_with("end")) {
            continue;
        }
        const int depth = static_cast<int>(indent / 2);
        if (depth > previous_depth + 1) {
            result.push_back({line_number, 1, "error", "indentation jumps more than one level"});
        }
        const std::vector<std::string> tokens = splitTokens(line);
        if (tokens.empty()) {
            continue;
        }
        const std::string_view type = tokens.front();
        if (!contains(kNodeTypes, type)) {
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
            if (!contains(kAttributes, key)) {
                result.push_back({line_number, static_cast<int>(indent) + 1, "warning",
                                  "unknown attribute: " + std::string(key)});
            }
            if ((key == "x" || key == "y" || key == "width" || key == "height" ||
                 key == "min" || key == "max" || key == "value") &&
                !isNumber(value)) {
                result.push_back({line_number, static_cast<int>(indent) + 1, "error",
                                  "numeric attribute expected: " + std::string(key)});
            }
        }
        previous_depth = depth;
    }
    if (result.empty()) {
        const Result<UiResource> parsed = UiResource::parse(source);
        if (!parsed) {
            result.push_back({1, 1, "error", parsed.error().message});
        }
    }
    return result;
}

std::vector<std::string> UiLanguageService::completions(std::string_view prefix) {
    std::vector<std::string> result;
    for (const std::string_view type : kNodeTypes) {
        if (prefix.empty() || type.starts_with(prefix)) {
            result.emplace_back(type);
        }
    }
    for (const std::string_view attribute : kAttributes) {
        if (prefix.empty() || attribute.starts_with(prefix)) {
            result.emplace_back(std::string(attribute) + "=");
        }
    }
    return result;
}

}  // namespace aurora


