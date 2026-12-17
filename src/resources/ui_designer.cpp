// Aurora UI: designer editing model and .aurora.ui serialization.
module aurora.ui;

import std;

namespace aurora {

namespace {

bool needsQuotes(std::string_view value) {
    return value.empty() || value.find_first_of(" \t\"\\\r\n") != std::string_view::npos;
}

void appendEscaped(std::string& output, std::string_view value) {
    for (const char character : value) {
        switch (character) {
            case '\\':
                output += "\\\\";
                break;
            case '"':
                output += "\\\"";
                break;
            case '\n':
                output += "\\n";
                break;
            case '\r':
                output += "\\r";
                break;
            case '\t':
                output += "\\t";
                break;
            default:
                output.push_back(character);
                break;
        }
    }
}

void appendNode(std::string& output, const UiNode& node, int depth) {
    output.append(static_cast<std::size_t>(depth) * 2U, ' ');
    output += node.type;
    // Undo snapshots copy unordered maps. Attribute order must not mark a form dirty.
    std::map<std::string_view, std::string_view> sorted(node.attributes.begin(), node.attributes.end());
    for (const auto& [key, value] : sorted) {
        output.push_back(' ');
        output += key;
        output.push_back('=');
        if (needsQuotes(value)) {
            output.push_back('"');
            appendEscaped(output, value);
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

UiDesigner::UiDesigner(UiResource resource) : UiDesigner(std::move(resource), {}) {}

const UiRegistry& UiDesigner::registry() const {
    return registry_ ? *registry_ : UiRegistry::defaults();
}

UiDesigner::UiDesigner(UiResource resource, std::shared_ptr<const UiRegistry> registry)
    : registry_(std::move(registry)), resource_(std::move(resource)) {
    history_.push_back(resource_.root_);
}

void UiDesigner::record() {
    if (transaction_depth_ > 0) {
        transaction_changed_ = true;
        return;
    }
    if (history_index_ + 1 < static_cast<int>(history_.size())) {
        history_.erase(history_.begin() + history_index_ + 1, history_.end());
    }
    history_.push_back(resource_.root_);
    constexpr std::size_t kMaxUndoSteps = 100;
    if (history_.size() > kMaxUndoSteps) {
        history_.erase(history_.begin());
    }
    history_index_ = static_cast<int>(history_.size()) - 1;
}

void UiDesigner::beginTransaction() {
    if (transaction_depth_ == 0) {
        transaction_changed_ = false;
    }
    ++transaction_depth_;
}

bool UiDesigner::endTransaction() {
    if (transaction_depth_ == 0) {
        return false;
    }
    --transaction_depth_;
    if (transaction_depth_ > 0) {
        return transaction_changed_;
    }
    const bool changed = transaction_changed_;
    transaction_changed_ = false;
    if (changed) {
        record();
    }
    return changed;
}

bool UiDesigner::undo() {
    if (!canUndo()) {
        return false;
    }
    --history_index_;
    resource_.root_ = history_[static_cast<std::size_t>(history_index_)];
    return true;
}

bool UiDesigner::redo() {
    if (!canRedo()) {
        return false;
    }
    ++history_index_;
    resource_.root_ = history_[static_cast<std::size_t>(history_index_)];
    return true;
}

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

Status UiDesigner::setLayout(std::span<const int> path, std::string layout, float spacing, int columns) {
    auto* node = nodeAt(path);
    if (!node || !registry().attributes(node->type).contains("layout"))
        return std::unexpected(Error::make(ErrorCode::InvalidArgument, "layout requires a container"));
    const std::map<std::string, std::string> changes{
        {"layout", std::move(layout)}, {"spacing", std::to_string(spacing)}, {"columns", std::to_string(columns)}};
    for (const auto& [key, value] : changes)
        if (auto ok = registry().validateAttribute(node->type, key, value); !ok) return ok;
    for (const auto& [key, value] : changes) node->attributes[key] = value;
    record();
    return {};
}

Status UiDesigner::bindEvent(std::span<const int> path, std::string event, std::string command) {
    auto* node = nodeAt(path);
    if (node) {
        const auto attrs = registry().attributes(node->type);
        if (auto it = attrs.find(event); it != attrs.end() && it->second == UiAttributeKind::Command) {
            return setAttribute(path, std::move(event), std::move(command));
        }
    }
    return std::unexpected(Error::make(ErrorCode::InvalidArgument, "unknown event: " + event));
}

Status UiDesigner::setAttribute(std::span<const int> path, std::string key, std::string value) {
    UiNode* node = nodeAt(path);
    if (node == nullptr) {
        return std::unexpected(Error::make(ErrorCode::NotFound, "designer node not found"));
    }
    if (key == "name" && !value.empty()) {
        const auto conflict = [&](auto&& self, const UiNode& item) -> bool {
            if (&item != node && item.attribute("name") == value) return true;
            for (const auto& child : item.children) if (self(self,child)) return true;
            return false;
        };
        if (conflict(conflict,resource_.root_))
            return std::unexpected(Error::make(ErrorCode::InvalidArgument, "duplicate name: " + value));
    }
    // Keep unknown attributes for forward-compatible round trips.
    if (auto valid = registry().validateAttribute(node->type, key, value); !valid) {
        return valid;
    }
    node->attributes[std::move(key)] = std::move(value);
    record();
    return {};
}

Status UiDesigner::removeAttribute(std::span<const int> path, std::string_view key) {
    UiNode* node = nodeAt(path);
    if (node == nullptr) {
        return std::unexpected(Error::make(ErrorCode::NotFound, "designer node not found"));
    }
    node = nodeAt(path);
    node->attributes.erase(std::string(key));
    record();
    return {};
}

Status UiDesigner::moveNode(std::span<const int> path, float dx, float dy) {
    UiNode* node = nodeAt(path);
    if (node == nullptr) {
        return std::unexpected(Error::make(ErrorCode::NotFound, "designer node not found"));
    }
    float x = 0.0f;
    float y = 0.0f;
    try {
        x = std::stof(node->attribute("x", "0")) + dx;
        y = std::stof(node->attribute("y", "0")) + dy;
    } catch (const std::exception&) {
        return std::unexpected(Error::make(ErrorCode::InvalidFormat, "invalid node geometry"));
    }
    if (grid_size_ > 0.0f) {
        x = std::round(x / grid_size_) * grid_size_;
        y = std::round(y / grid_size_) * grid_size_;
    }
    node = nodeAt(path);
    node->attributes["x"] = std::format("{:.0f}", x);
    node->attributes["y"] = std::format("{:.0f}", y);
    record();
    return {};
}

Status UiDesigner::resizeNode(std::span<const int> path, float width, float height) {
    if (nodeAt(path) == nullptr) {
        return std::unexpected(Error::make(ErrorCode::NotFound, "designer node not found"));
    }
    if (width < 1.0f || height < 1.0f) {
        return std::unexpected(Error::make(ErrorCode::InvalidArgument, "invalid node size"));
    }
    UiNode* node = nodeAt(path);
    node->attributes["width"] = std::format("{:.0f}", width);
    node->attributes["height"] = std::format("{:.0f}", height);
    record();
    return {};
}

namespace {
// Preserve all names that are free, including children of a pasted subtree.
void avoidNameCollisions(const UiNode& root, UiNode& copy) {
    std::unordered_set<std::string> used;
    const auto scan = [&](auto&& self, const UiNode& node) -> void {
        if (node.has("name")) used.insert(node.attribute("name"));
        for (const auto& c : node.children) self(self,c);
    };
    scan(scan, root);
    const auto rename = [&](auto&& self, UiNode& node) -> void {
        auto name = node.attribute("name");
        if (!name.empty() && !used.insert(name).second) {
            int i = 2;
            std::string candidate;
            do { candidate = std::format("{}_{}", name, i++); } while (!used.insert(candidate).second);
            node.attributes["name"] = std::move(candidate);
        }
        for (auto& c : node.children) self(self,c);
    };
    rename(rename, copy);
}
}  // namespace

Result<std::vector<int>> UiDesigner::reparent(std::span<const int> path, std::span<const int> parent) {
    auto* source = nodeAt(path);
    auto* dest = nodeAt(parent);
    if (!source || !dest || path.empty() || !registry().isContainer(dest->type) ||
        std::ranges::starts_with(parent, path))
        return std::unexpected(Error::make(ErrorCode::InvalidArgument, "choose a separate container"));
    auto old = path.first(path.size() - 1);
    if (std::ranges::equal(old, parent)) return std::vector<int>(path.begin(), path.end());
    if (dest->type=="scrollview" && !dest->children.empty())
        return std::unexpected(Error::make(ErrorCode::InvalidArgument, "scrollview expects one child"));
    UiNode copy = *source;
    if (dest->attribute("layout","absolute") == "absolute") {
        const auto offset = [&](std::span<const int> indices, auto get) {
            float total = 0;
            for (std::size_t i = 1; i <= indices.size(); ++i) total += get(*nodeAt(indices.first(i)));
            return total;
        };
        copy.attributes["x"] = std::format("{}",offset(path,nodeX) - offset(parent,nodeX));
        copy.attributes["y"] = std::format("{}",offset(path,nodeY) - offset(parent,nodeY));
    }
    // Erasing a preceding sibling shifts the destination's path.
    std::vector<int> result(parent.begin(),parent.end());
    if (std::ranges::starts_with(parent,old) && result.size() > old.size() && result[old.size()] > path.back())
        --result[old.size()];
    result.push_back(static_cast<int>(dest->children.size()));
    dest->children.push_back(std::move(copy));
    auto& siblings = nodeAt(old)->children;
    siblings.erase(siblings.begin() + path.back());
    record();
    return result;
}

Status UiDesigner::duplicateNode(std::span<const int> path) {
    if (path.empty()) {
        return std::unexpected(Error::make(ErrorCode::InvalidArgument, "cannot duplicate root"));
    }
    const UiNode* source = nodeAt(path);
    if (source == nullptr) {
        return std::unexpected(Error::make(ErrorCode::NotFound, "designer node not found"));
    }
    UiNode copy = *source;
    avoidNameCollisions(resource_.root_, copy);
    copy.attributes["x"] = std::format("{:.0f}", nodeX(copy) + 16.0f);
    copy.attributes["y"] = std::format("{:.0f}", nodeY(copy) + 16.0f);
    const std::span<const int> parent_path = path.first(path.size() - 1);
    UiNode* parent = nodeAt(parent_path);
    if (parent == nullptr) {
        return std::unexpected(Error::make(ErrorCode::NotFound, "designer parent not found"));
    }
    if (parent->type=="scrollview")
        return std::unexpected(Error::make(ErrorCode::InvalidArgument, "scrollview expects one child"));
    const int index = path.back();
    parent->children.insert(parent->children.begin() + index + 1, std::move(copy));
    record();
    return {};
}

Status UiDesigner::reorderNode(std::span<const int> path, int new_index) {
    if (path.empty()) {
        return std::unexpected(Error::make(ErrorCode::InvalidArgument, "cannot reorder root"));
    }
    const std::span<const int> parent_path = path.first(path.size() - 1);
    UiNode* parent = nodeAt(parent_path);
    if (parent == nullptr) {
        return std::unexpected(Error::make(ErrorCode::NotFound, "designer parent not found"));
    }
    const int old_index = path.back();
    const int count = static_cast<int>(parent->children.size());
    if (old_index < 0 || old_index >= count) {
        return std::unexpected(Error::make(ErrorCode::NotFound, "designer node not found"));
    }
    if (new_index < 0 || new_index >= count || new_index == old_index) {
        return std::unexpected(
            Error::make(ErrorCode::InvalidArgument, "reorder target out of range"));
    }
    UiNode node = std::move(parent->children[static_cast<std::size_t>(old_index)]);
    parent->children.erase(parent->children.begin() + old_index);
    parent->children.insert(parent->children.begin() + new_index, std::move(node));
    record();
    return {};
}

void UiDesigner::setGridSize(float size) noexcept {
    grid_size_ = size > 0.0f ? size : 0.0f;
}

Status UiDesigner::addChild(std::span<const int> parent_path, UiNode child) {
    if (nodeAt(parent_path) == nullptr) {
        return std::unexpected(Error::make(ErrorCode::NotFound, "designer parent not found"));
    }
    UiNode* parent = nodeAt(parent_path);
    if (parent->type=="scrollview" && !parent->children.empty())
        return std::unexpected(Error::make(ErrorCode::InvalidArgument, "scrollview expects one child"));
    if (registry().describe(parent->type) && !registry().isContainer(parent->type))
        return std::unexpected(Error::make(ErrorCode::InvalidArgument, "control does not accept children"));
    avoidNameCollisions(resource_.root_, child);
    parent->children.push_back(std::move(child));
    record();
    return {};
}

Status UiDesigner::removeNode(std::span<const int> path) {
    if (path.empty()) {
        return std::unexpected(Error::make(ErrorCode::InvalidArgument, "cannot remove root"));
    }
    const std::span<const int> parent_path = path.first(path.size() - 1);
    if (nodeAt(parent_path) == nullptr) {
        return std::unexpected(Error::make(ErrorCode::NotFound, "designer node not found"));
    }
    UiNode* parent = nodeAt(parent_path);
    const int index = path.back();
    if (index < 0 || index >= static_cast<int>(parent->children.size())) {
        return std::unexpected(Error::make(ErrorCode::NotFound, "designer node not found"));
    }
    parent->children.erase(parent->children.begin() + index);
    record();
    return {};
}

float UiDesigner::nodeX(const UiNode& node) {
    try {
        return std::stof(node.attribute("x", "0"));
    } catch (const std::exception&) {
        return 0.0f;
    }
}

float UiDesigner::nodeY(const UiNode& node) {
    try {
        return std::stof(node.attribute("y", "0"));
    } catch (const std::exception&) {
        return 0.0f;
    }
}

float UiDesigner::nodeWidth(const UiNode& node) {
    try {
        return std::stof(node.attribute("width", "120"));
    } catch (const std::exception&) {
        return 120.0f;
    }
}

float UiDesigner::nodeHeight(const UiNode& node) {
    try {
        return std::stof(node.attribute("height", "28"));
    } catch (const std::exception&) {
        return 28.0f;
    }
}

Status UiDesigner::align(const std::vector<std::vector<int>>& paths,
                         DesignerAlignment alignment) {
    if (paths.empty() || nodeAt(paths.front()) == nullptr) {
        return std::unexpected(Error::make(ErrorCode::InvalidArgument, "empty alignment selection"));
    }
    const UiNode& reference = *nodeAt(paths.front());
    const float reference_x = nodeX(reference);
    const float reference_y = nodeY(reference);
    const float reference_width = nodeWidth(reference);
    const float reference_height = nodeHeight(reference);
    for (const std::vector<int>& raw_path : paths) {
        if (nodeAt(raw_path) == nullptr) {
            return std::unexpected(Error::make(ErrorCode::NotFound, "designer node not found"));
        }
    }
    for (const std::vector<int>& raw_path : paths) {
        UiNode* node = nodeAt(raw_path);
        const float width = nodeWidth(*node);
        const float height = nodeHeight(*node);
        switch (alignment) {
            case DesignerAlignment::Left:
                node->attributes["x"] = std::format("{:.0f}", reference_x);
                break;
            case DesignerAlignment::CenterX:
                node->attributes["x"] = std::format(
                    "{:.0f}", reference_x + (reference_width - width) / 2.0f);
                break;
            case DesignerAlignment::Right:
                node->attributes["x"] = std::format(
                    "{:.0f}", reference_x + reference_width - width);
                break;
            case DesignerAlignment::Top:
                node->attributes["y"] = std::format("{:.0f}", reference_y);
                break;
            case DesignerAlignment::CenterY:
                node->attributes["y"] = std::format(
                    "{:.0f}", reference_y + (reference_height - height) / 2.0f);
                break;
            case DesignerAlignment::Bottom:
                node->attributes["y"] = std::format(
                    "{:.0f}", reference_y + reference_height - height);
                break;
        }
    }
    record();
    return {};
}

Status UiDesigner::save(const std::filesystem::path& path) const {
    const std::string text = UiResource::serialize(resource_.root());
    const auto roundtrip = UiResource::parse(text);
    if (!roundtrip.has_value()) {
        return std::unexpected(Error::make(ErrorCode::InvalidFormat,
                                           "serialized designer resource does not parse"));
    }
    if (UiResource::serialize(roundtrip->root()) != text) {
        return std::unexpected(Error::make(ErrorCode::InvalidFormat,
                                           "serialized designer resource changed on reload"));
    }
    Document document;
    document.setContent(text);
    return document.saveAs(path);
}

}  // namespace aurora

