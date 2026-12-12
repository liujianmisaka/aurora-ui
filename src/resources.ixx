// Aurora UI module partition: declarative UI resources.
export module aurora.ui:resources;

import std;
import aurora.core;
import :widget;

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

struct UiDiagnostic {
    int line = 0;
    int column = 0;
    std::string severity = "error";
    std::string message;
};

enum class UiAttributeKind { Text, Number, Boolean, NumberList };
using UiBindings = std::unordered_map<std::string, std::string>;

// Local to an application or designer. The built-in registry is immutable.
// A factory receives resolved attributes for one node. The builder owns
// common properties, geometry and the recursive construction of children.
class UiRegistry {
public:
    using Factory = std::function<Result<std::unique_ptr<Widget>>(const UiNode&)>;
    using Attributes = std::map<std::string, UiAttributeKind, std::less<>>;

    UiRegistry();
    [[nodiscard]] static const UiRegistry& defaults();
    Status registerType(std::string name, Attributes attributes, Factory factory);
    template<class T>
    Status registerType(std::string name) {
        return registerType(std::move(name), {}, [](const UiNode&) -> Result<std::unique_ptr<Widget>> {
            return std::make_unique<T>();
        });
    }

    [[nodiscard]] std::vector<std::string> nodeTypes() const;
    [[nodiscard]] Attributes attributes(std::string_view type) const;
    [[nodiscard]] Status validateAttribute(std::string_view type, std::string_view key,
                                            std::string_view value) const;
    [[nodiscard]] Result<std::unique_ptr<Widget>> build(const UiNode& node,
                                                        const UiBindings& bindings = {}) const;
    [[nodiscard]] std::vector<UiDiagnostic> diagnostics(std::string_view source) const;
    [[nodiscard]] std::vector<std::string> completions(std::string_view prefix = {}) const;

private:
    struct Entry {
        Attributes attributes;
        Factory factory;
    };
    std::map<std::string, Entry, std::less<>> entries_;
};

// Editing model used by the designer: attribute/geometry updates, node
// insertion/removal and serialization back to `.aurora.ui`.
enum class DesignerAlignment : std::uint8_t { Left, CenterX, Right, Top, CenterY, Bottom };

class UiDesigner {
public:
    explicit UiDesigner(UiResource resource);
    UiDesigner(UiResource resource, std::shared_ptr<const UiRegistry> registry);
    [[nodiscard]] const UiRegistry& registry() const;

    [[nodiscard]] const UiResource& resource() const noexcept { return resource_; }
    [[nodiscard]] UiNode* nodeAt(std::span<const int> path);
    [[nodiscard]] const UiNode* nodeAt(std::span<const int> path) const;

    Status setAttribute(std::span<const int> path, std::string key, std::string value);
    Status removeAttribute(std::span<const int> path, std::string_view key);
    Status moveNode(std::span<const int> path, float dx, float dy);
    Status resizeNode(std::span<const int> path, float width, float height);
    Status duplicateNode(std::span<const int> path);
    Status reorderNode(std::span<const int> path, int new_index);
    Status addChild(std::span<const int> parent_path, UiNode child);
    Status removeNode(std::span<const int> path);

    // Designer grid snapping for moveNode; 0 disables snapping.
    void setGridSize(float size) noexcept;
    [[nodiscard]] float gridSize() const noexcept { return grid_size_; }

    // Aligns selected nodes; the first node is the reference.
    Status align(const std::vector<std::vector<int>>& paths, DesignerAlignment alignment);

    bool undo();
    bool redo();
    // Groups subsequent mutations into one undo step. Nested calls are counted;
    // endTransaction() returns true when at least one mutation was recorded.
    void beginTransaction();
    bool endTransaction();
    [[nodiscard]] bool canUndo() const noexcept { return history_index_ > 0; }
    [[nodiscard]] bool canRedo() const noexcept {
        return history_index_ + 1 < static_cast<int>(history_.size());
    }
    [[nodiscard]] std::size_t undoDepth() const noexcept { return history_.size(); }

    Status save(const std::filesystem::path& path) const;

private:
    void record();
    [[nodiscard]] static float nodeX(const UiNode& node);
    [[nodiscard]] static float nodeY(const UiNode& node);
    [[nodiscard]] static float nodeWidth(const UiNode& node);
    [[nodiscard]] static float nodeHeight(const UiNode& node);

    std::shared_ptr<const UiRegistry> registry_;
    UiResource resource_;
    std::vector<UiNode> history_;
    int history_index_ = 0;
    int transaction_depth_ = 0;
    bool transaction_changed_ = false;
    float grid_size_ = 0.0f;
};

// Multi-document host for the visual designer. Each document owns a UiDesigner
// and its saved serialization for dirty tracking.
class DesignerWorkspace {
public:
    DesignerWorkspace() = default;

    UiDesigner& create(std::string title = "Untitled",
                       std::filesystem::path path = {});
    Result<UiDesigner*> open(const std::filesystem::path& path);
    Status save(int index);
    Status saveCurrent();
    void close(int index);
    void closeAll();

    [[nodiscard]] int count() const noexcept {
        return static_cast<int>(documents_.size());
    }
    [[nodiscard]] int currentIndex() const noexcept { return current_; }
    void setCurrentIndex(int index);
    [[nodiscard]] UiDesigner* documentAt(int index) const;
    [[nodiscard]] std::string titleAt(int index) const;
    [[nodiscard]] std::filesystem::path pathAt(int index) const;
    [[nodiscard]] bool isDirty(int index) const;
    [[nodiscard]] bool hasUnsavedChanges() const;

    Signal<void()> documentsChanged;
    Signal<void(int)> currentChanged;

private:
    struct Entry {
        std::unique_ptr<UiDesigner> designer;
        std::string title;
        std::filesystem::path path;
        std::string saved_text;
    };
    [[nodiscard]] static std::unique_ptr<UiDesigner> makeEmpty();
    [[nodiscard]] static std::string serialize(const UiDesigner& designer);

    std::vector<Entry> documents_;
    int current_ = -1;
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

// Convenience interface using UiRegistry::defaults().
class UiBuilder {
public:
    using Bindings = UiBindings;

    static Result<std::unique_ptr<Widget>> build(const UiNode& node);
    // Resolves attribute values of the form @{key} or ${key} from bindings.
    static Result<std::unique_ptr<Widget>> build(const UiNode& node, const Bindings& bindings);
};

// Lightweight language service used by the VS Code extension / designer.
class UiLanguageService {
public:
    static std::vector<UiDiagnostic> diagnostics(std::string_view source);
    static std::vector<std::string> completions(std::string_view prefix = {});
    static std::vector<std::string> nodeTypes();
};

}  // namespace aurora
}

