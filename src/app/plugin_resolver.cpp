// Aurora UI: plugin semantic versions and dependency resolution.
module;

#include <windows.h>

module aurora.ui;

import std;
import :internal;

namespace aurora {

namespace {

struct VersionRange {
    std::string operation;
    SemanticVersion version;
};

Result<VersionRange> parseRange(std::string_view text) {
    const std::size_t operator_position = text.find_first_of("<>=");
    if (operator_position == std::string_view::npos) {
        return std::unexpected(Error::make(ErrorCode::InvalidArgument, "version range is empty"));
    }
    std::size_t length = 1;
    if (operator_position + 1 < text.size() && text[operator_position + 1] == '=') {
        length = 2;
    }
    VersionRange range;
    range.operation = std::string(text.substr(operator_position, length));
    Result<SemanticVersion> version = SemanticVersion::parse(text.substr(operator_position + length));
    if (!version.has_value()) {
        return std::unexpected(version.error());
    }
    range.version = *version;
    return range;
}

}  // namespace

Result<SemanticVersion> SemanticVersion::parse(std::string_view text) {
    if (text.empty()) {
        return std::unexpected(Error::make(ErrorCode::InvalidFormat, "empty version"));
    }
    SemanticVersion version;
    int* parts[] = {&version.major, &version.minor, &version.patch};
    std::size_t part = 0;
    std::size_t start = 0;
    while (start <= text.size() && part < 3) {
        const std::size_t dot = text.find('.', start);
        const std::string_view piece = text.substr(
            start, dot == std::string_view::npos ? std::string_view::npos : dot - start);
        if (piece.empty()) {
            return std::unexpected(Error::make(ErrorCode::InvalidFormat, "invalid version"));
        }
        int value = 0;
        for (char character : piece) {
            if (character < '0' || character > '9') {
                return std::unexpected(Error::make(ErrorCode::InvalidFormat, "invalid version"));
            }
            value = value * 10 + (character - '0');
        }
        *parts[part] = value;
        ++part;
        if (dot == std::string_view::npos) {
            start = text.size() + 1;
        } else {
            start = dot + 1;
        }
    }
    if (part == 0 || start <= text.size()) {
        return std::unexpected(Error::make(ErrorCode::InvalidFormat, "invalid version"));
    }
    return version;
}

std::string SemanticVersion::toString() const {
    return std::to_string(major) + "." + std::to_string(minor) + "." + std::to_string(patch);
}

bool SemanticVersion::satisfies(std::string_view range) const {
    if (range.empty()) {
        return true;
    }
    Result<VersionRange> parsed = parseRange(range);
    if (!parsed.has_value()) {
        return false;
    }
    const auto comparison = *this <=> parsed->version;
    if (parsed->operation == "=") {
        return comparison == 0;
    }
    if (parsed->operation == ">=") {
        return comparison >= 0;
    }
    if (parsed->operation == ">") {
        return comparison > 0;
    }
    if (parsed->operation == "<=") {
        return comparison <= 0;
    }
    if (parsed->operation == "<") {
        return comparison < 0;
    }
    return false;
}

Result<PluginDependency> PluginDependency::parse(std::string_view text) {
    PluginDependency dependency;
    const std::size_t operator_position = text.find_first_of("<>=");
    if (operator_position == std::string_view::npos) {
        dependency.name = std::string(text);
    } else {
        dependency.name = std::string(text.substr(0, operator_position));
        dependency.version_range = std::string(text.substr(operator_position));
    }
    if (dependency.name.empty()) {
        return std::unexpected(Error::make(ErrorCode::InvalidFormat, "dependency name is empty"));
    }
    return dependency;
}

void PluginResolver::add(PluginManifest manifest) {
    manifests_.push_back(std::move(manifest));
}

void PluginResolver::clear() {
    manifests_.clear();
}

Result<std::vector<std::string>> PluginResolver::resolve() const {
    std::unordered_map<std::string, const PluginManifest*> by_name;
    for (const PluginManifest& manifest : manifests_) {
        if (manifest.name.empty()) {
            return std::unexpected(Error::make(ErrorCode::InvalidFormat, "plugin name is empty"));
        }
        if (by_name.contains(manifest.name)) {
            return std::unexpected(Error::make(
                ErrorCode::InvalidArgument, "duplicate plugin: " + manifest.name));
        }
        Result<SemanticVersion> version = SemanticVersion::parse(manifest.version);
        if (!version.has_value()) {
            return std::unexpected(version.error());
        }
        by_name.emplace(manifest.name, &manifest);
    }
    std::unordered_map<std::string, int> state;  // 0 unvisited, 1 visiting, 2 done
    std::vector<std::string> order;
    std::function<Status(const std::string&)> visit = [&](const std::string& name) -> Status {
        int& current = state[name];
        if (current == 2) {
            return {};
        }
        if (current == 1) {
            return std::unexpected(Error::make(ErrorCode::InvalidArgument,
                                              "plugin dependency cycle at " + name));
        }
        current = 1;
        const PluginManifest& manifest = *by_name.at(name);
        for (const std::string& dependency_text : manifest.dependencies) {
            Result<PluginDependency> dependency = PluginDependency::parse(dependency_text);
            if (!dependency.has_value()) {
                return std::unexpected(dependency.error());
            }
            const auto found = by_name.find(dependency->name);
            if (found == by_name.end()) {
                return std::unexpected(Error::make(
                    ErrorCode::NotFound, "missing plugin dependency: " + dependency->name));
            }
            Result<SemanticVersion> required = SemanticVersion::parse(found->second->version);
            if (!required.has_value()) {
                return std::unexpected(required.error());
            }
            if (!required->satisfies(dependency->version_range)) {
                return std::unexpected(Error::make(
                    ErrorCode::InvalidArgument,
                    "version mismatch: " + dependency->name + " " +
                        found->second->version + " does not satisfy " +
                        dependency->version_range));
            }
            Status result = visit(dependency->name);
            if (!result.has_value()) {
                return result;
            }
        }
        current = 2;
        order.push_back(name);
        return {};
    };
    for (const PluginManifest& manifest : manifests_) {
        Status result = visit(manifest.name);
        if (!result.has_value()) {
            return std::unexpected(result.error());
        }
    }
    return order;
}

}  // namespace aurora
