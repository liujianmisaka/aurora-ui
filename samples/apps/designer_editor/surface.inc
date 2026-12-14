// A snapshot contains values only. A rebuild invalidates all widget identities.
using NodePath = std::vector<int>;
using Point = aurora::Point;
using Rect = aurora::Rect;
using Size = aurora::Size;

NodePath parentOf(NodePath path) {
    if (!path.empty())
        path.pop_back();
    return path;
}

bool container(const aurora::UiRegistry& registry, const aurora::UiNode* n) {
    return n && registry.isContainer(n->type);
}

struct ArrangedNode {
    Rect bounds;
    Rect clip;
    Rect local;
};

struct Surface {
    std::map<NodePath, ArrangedNode> nodes;
    Size size{640, 420};
    aurora::Image image;
    std::string inspection, error;
    float dpi = 1;

    void collect(const aurora::UiRegistry& registry, const aurora::UiNode& node, const aurora::Widget& widget, NodePath path, Rect clip) {
        const Rect bounds = widget.boundsInWindow();
        clip = widget.isVisible() ? clip.intersected(bounds) : Rect{};
        nodes.emplace(path, ArrangedNode{bounds, clip, widget.geometry()});
        // Container factories append the authored children after factory-owned widgets.
        // Special hosts can wrap their children. Treat those hosts as one selection.
        if (!container(registry, &node))
            return;
        const auto& children = widget.children();
        if (children.size() < node.children.size())
            throw std::runtime_error("Incomplete container");
        const auto offset = children.size() - node.children.size();
        for (std::size_t i = 0; i < node.children.size(); ++i) {
            path.push_back(static_cast<int>(i));
            collect(registry, node.children[i], *children[offset + i], path, clip);
            path.pop_back();
        }
    }

    void build(const aurora::UiDesigner& model, const aurora::UiBindings& bindings,
               std::optional<Size> simulated, float scale) {
        *this = {};
        dpi = scale;
        const auto& root = model.resource().root();
        try {
            auto made = model.registry().build(root, bindings);
            if (!made)
                throw std::runtime_error(made.error().message);
            size = simulated.value_or(formSize(root, bindings));
            // Bound raster allocation, never silently change the layout of a large form.
            if (size.width * scale > 16384 || size.height * scale > 16384 ||
                size.width * size.height * scale * scale > 32000000)
                throw std::runtime_error("Form too large to render. Choose a smaller preview size.");
            aurora::Window window({.title = "Design surface", .size = size, .minimumSize = {1, 1}});
            window.setContent(std::move(*made));
            image = window.renderToImage(scale);
            if (image.isNull())
                throw std::runtime_error("Preview rendering failed");
            collect(model.registry(), root, window.content(), {}, {Point{}, size});
            inspection = aurora::inspectWidgetTree(window.content());
        } catch (const std::exception& ex) {
            nodes.clear();
            image = {};
            error = ex.what();
        }
    }

    ArrangedNode at(const NodePath& path) const {
        const auto it = nodes.find(path);
        return it == nodes.end() ? ArrangedNode{} : it->second;
    }

    NodePath hit(Point p) const {
        // Reverse preorder gives children and later siblings precedence.
        for (const auto& [path, node] : nodes | std::views::reverse)
            if (!node.clip.isEmpty() && node.clip.contains(p))
                return path;
        return {};
    }
};

struct SelectionHistory {
    struct Step {
        NodePath before, after;
    };
    std::vector<Step> undo, redo;
    void record(NodePath before, NodePath after) {
        undo.push_back({std::move(before), std::move(after)});
        if (undo.size() > 99)
            undo.erase(undo.begin());
        redo.clear();
    }
};
