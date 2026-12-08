// Aurora UI module partition: declarative UI resources.
export module aurora:resources;

import std;
import :core;
import :widget;
import :controls;

export {
namespace aurora {

// One node in a `.aurora.ui` document. Attributes are string key/value pairs;
// `text` is a convenience alias for attribute("text").
struct UiNode {
    std::string type;
    std::unordered_map<std::string, std::string> attributes;
    std::vector<UiNode> children;

    [[nodiscard]] std::string attribute(std::string_view key,
                                        std::string_view fallback = {}) const {
        const auto found = attributes.find(std::string(key));
        return found == attributes.end() ? std::string(fallback) : found->second;
    }

    [[nodiscard]] bool has(std::string_view key) const {
        return attributes.contains(std::string(key));
    }
};

// Parsed resource document. Format:
//
//   panel name=root x=0 y=0 width=480 height=320
//     label text="Hello" x=20 y=20 width=200 height=30
//     button text="OK" x=20 y=60 width=100 height=30
//   end
//
// `#` starts a comment; values may be quoted to contain spaces.
class UiResource {
public:
    static Result<UiResource> parse(std::string_view text);
    static Result<UiResource> load(const std::filesystem::path& path);
    static Result<UiResource> loadCompiled(const std::filesystem::path& path);

    // Compiles the text file into a versioned binary resource.
    static Status compileFile(const std::filesystem::path& input,
                              const std::filesystem::path& output);

    // Serializes a node tree back to `.aurora.ui` text.
    static std::string serialize(const UiNode& node);

    [[nodiscard]] const UiNode& root() const noexcept { return root_; }

private:
    friend class UiDesigner;
    UiNode root_;
};

// Editing model used by the designer: attribute/geometry updates, node
// insertion/removal and serialization back to `.aurora.ui`.
class UiDesigner {
public:
    explicit UiDesigner(UiResource resource);

    [[nodiscard]] const UiResource& resource() const noexcept { return resource_; }
    [[nodiscard]] UiNode* nodeAt(std::span<const int> path);
    [[nodiscard]] const UiNode* nodeAt(std::span<const int> path) const;

    Status setAttribute(std::span<const int> path, std::string key, std::string value);
    Status removeAttribute(std::span<const int> path, std::string_view key);
    Status moveNode(std::span<const int> path, float dx, float dy);
    Status addChild(std::span<const int> parent_path, UiNode child);
    Status removeNode(std::span<const int> path);
    Status save(const std::filesystem::path& path) const;

private:
    UiResource resource_;
};

// Poll-based hot reload watcher for a text or compiled UI resource.
class ResourceWatcher {
public:
    explicit ResourceWatcher(std::filesystem::path path);
    ~ResourceWatcher() = default;

    void poll();

    [[nodiscard]] bool hasResource() const noexcept { return loaded_; }
    [[nodiscard]] const UiResource* resource() const noexcept {
        return loaded_ ? &resource_ : nullptr;
    }

    Signal<void()> changed;

private:
    std::filesystem::path path_;
    std::filesystem::file_time_type last_write_{};
    UiResource resource_;
    bool loaded_ = false;
};

// Instantiates a widget tree from a UiNode. Supported types: panel, label,
// button, checkbox, textbox, textarea, slider, progress, chart, colorpicker,
// richtextlabel.
class UiBuilder {
public:
    static Result<std::unique_ptr<Widget>> build(const UiNode& node);
};

}  // namespace aurora
}
