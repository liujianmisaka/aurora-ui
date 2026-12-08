// Aurora UI: designer editing model and .aurora.ui serialization.
module;

#include <windows.h>

module aurora;

import std;
import :internal;

namespace aurora {

namespace {

bool needsQuotes(std::string_view value) {
    return value.empty() || value.find_first_of(" \t\"") != std::string_view::npos;
}

void appendNode(std::string& output, const UiNode& node, int depth) {
    output.append(static_cast<std::size_t>(depth) * 2U, ' ');
    output += node.type;
    for (const auto& [key, value] : node.attributes) {
        output.push_back(' ');
        output += key;
        output.push_back('=');
        if (needsQuotes(value)) {
            output.push_back('"');
            output += value;
            output.push_back('"');
        } else {
            output += value;
        }
    }
    output.push_back('\n');
    for (const UiNode& child : node.children) {
        appendNode(output, child, depth + 1);
    }
}

}  // namespace

std::string UiResource::serialize(const UiNode& node) {
    std::string output;
    appendNode(output, node, 0);
    return output;
}

UiDesigner::UiDesigner(UiResource resource) : resource_(std::move(resource)) {}

UiNode* UiDesigner::nodeAt(std::span<const int> path) {
    UiNode* node = &resource_.root_;
    for (int index : path) {
        if (index < 0 || index >= static_cast<int>(node->children.size())) {
            return nullptr;
        }
        node = &node->children[static_cast<std::size_t>(index)];
    }
    return node;
}

const UiNode* UiDesigner::nodeAt(std::span<const int> path) const {
    return const_cast<UiDesigner*>(this)->nodeAt(path);
}

Status UiDesigner::setAttribute(std::span<const int> path, std::string key, std::string value) {
    UiNode* node = nodeAt(path);
    if (node == nullptr) {
        return std::unexpected(Error::make(ErrorCode::NotFound, "designer node not found"));
    }
    node->attributes[std::move(key)] = std::move(value);
    return {};
}

Status UiDesigner::removeAttribute(std::span<const int> path, std::string_view key) {
    UiNode* node = nodeAt(path);
    if (node == nullptr) {
        return std::unexpected(Error::make(ErrorCode::NotFound, "designer node not found"));
    }
    node->attributes.erase(std::string(key));
    return {};
}

Status UiDesigner::moveNode(std::span<const int> path, float dx, float dy) {
    UiNode* node = nodeAt(path);
    if (node == nullptr) {
        return std::unexpected(Error::make(ErrorCode::NotFound, "designer node not found"));
    }
    try {
        const float x = std::stof(node->attribute("x", "0")) + dx;
        const float y = std::stof(node->attribute("y", "0")) + dy;
        node->attributes["x"] = std::format("{:.0f}", x);
        node->attributes["y"] = std::format("{:.0f}", y);
    } catch (const std::exception&) {
        return std::unexpected(Error::make(ErrorCode::InvalidFormat, "invalid node geometry"));
    }
    return {};
}

Status UiDesigner::addChild(std::span<const int> parent_path, UiNode child) {
    UiNode* parent = nodeAt(parent_path);
    if (parent == nullptr) {
        return std::unexpected(Error::make(ErrorCode::NotFound, "designer parent not found"));
    }
    parent->children.push_back(std::move(child));
    return {};
}

Status UiDesigner::removeNode(std::span<const int> path) {
    if (path.empty()) {
        return std::unexpected(Error::make(ErrorCode::InvalidArgument, "cannot remove root"));
    }
    std::span<const int> parent_path = path.first(path.size() - 1);
    UiNode* parent = nodeAt(parent_path);
    const int index = path.back();
    if (parent == nullptr || index < 0 || index >= static_cast<int>(parent->children.size())) {
        return std::unexpected(Error::make(ErrorCode::NotFound, "designer node not found"));
    }
    parent->children.erase(parent->children.begin() + index);
    return {};
}

Status UiDesigner::save(const std::filesystem::path& path) const {
    std::ofstream stream(path, std::ios::binary | std::ios::trunc);
    if (!stream) {
        return std::unexpected(Error::make(ErrorCode::Io, "cannot write designer resource"));
    }
    const std::string text = UiResource::serialize(resource_.root());
    stream.write(text.data(), static_cast<std::streamsize>(text.size()));
    if (!stream) {
        return std::unexpected(Error::make(ErrorCode::Io, "cannot write designer resource"));
    }
    return {};
}

}  // namespace aurora
