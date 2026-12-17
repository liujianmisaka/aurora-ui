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

enum class UiAttributeKind { Text, Number, Boolean, NumberList, Command, Layout, Spacing, Columns, Index, Dock };
using UiBindings = std::unordered_map<std::string, std::string>;

enum class UiBindingMode { Static, Read, WriteBack, Unknown };

// Optional root fields="limit:int;ratio:float?;mode:enum(a|b);ready:bool:ro".
enum class UiFieldKind { Text, Integer, Floating, Boolean, Enumeration };
struct UiEnumValue {
    std::string name;
    bool operator==(const UiEnumValue&) const = default;
};
using UiFieldValue = std::variant<std::monostate, std::string, std::int64_t, double, bool, UiEnumValue>;
struct UiFieldSpec {
    UiFieldKind kind = UiFieldKind::Text;
    bool nullable = false, writable = true;
    std::vector<std::string> choices;
    bool operator==(const UiFieldSpec&) const = default;
    [[nodiscard]] Result<UiFieldValue> parse(std::string_view text) const;
    [[nodiscard]] Result<std::string> format(const UiFieldValue& value) const;
    [[nodiscard]] std::string description() const;
};
using UiFieldSchema = std::map<std::string, UiFieldSpec, std::less<>>;
[[nodiscard]] Result<UiFieldSchema> parseUiFields(std::string_view declaration);

// Each collection has a fixed field order shared by the tools and runtime.
using UiRows = std::vector<std::vector<std::string>>;
[[nodiscard]] std::vector<std::string> uiCollectionFields(std::string_view property);
[[nodiscard]] Result<UiRows> parseUiRows(std::string_view property, std::string_view text);
[[nodiscard]] std::string serializeUiRows(const UiRows& rows);
[[nodiscard]] Status validateForm(const UiNode& root);

// A live property supplies a setter and, for editable controls, an observer.
// Validators must be side-effect free. Setters receive only validated values.
struct UiPropertyBinding {
    using WriteBack = std::function<void(std::string)>;
    std::function<void(Widget&, const std::string&)> write;
    std::function<Connection(Widget&, WriteBack)> observe;
    std::function<Status(const Widget&, std::string_view)> validate;
};

class UiBindingContext final : public std::enable_shared_from_this<UiBindingContext> {
public:
    using Validator = std::function<Status(std::string_view)>;
    explicit UiBindingContext(UiBindings initial = {}) : values_(std::move(initial)) {}
    UiBindingContext(const UiBindingContext&) = delete;
    UiBindingContext& operator=(const UiBindingContext&) = delete;
    Status set(std::string key, std::string value);
    [[nodiscard]] const UiBindings& values() const noexcept { return values_; }
    [[nodiscard]] std::string value(std::string_view key) const;
    [[nodiscard]] std::string error(std::string_view key) const;
    // Raw strings remain editable drafts. Typed reads and submission validate them.
    Status define(const UiFieldSchema& schema);
    [[nodiscard]] const UiFieldSchema& schema() const noexcept { return schema_; }
    [[nodiscard]] Result<UiFieldValue> typedValue(std::string_view key) const;
    Status setTyped(std::string key, const UiFieldValue& value);
    using Compute = std::function<std::string(const UiBindings&)>;
    Status derive(std::string key, std::vector<std::string> dependencies, Compute compute);
    [[nodiscard]] bool isDerived(std::string_view key) const { return derived_.contains(key); }
    [[nodiscard]] std::size_t bindingCount(std::string_view key) const;
    void setValidator(std::string key, Validator validator);
    void setHistory(std::shared_ptr<UndoStack> history) { history_ = std::move(history); }
    void unbind(Widget& subtree);
    [[nodiscard]] std::size_t bindingCount() const noexcept { return targets_.size(); }
    Signal<void(const std::string&, const std::string&)> changed;
    Signal<void(const std::string&, const std::string&)> validationFailed;
private:
    friend class UiRegistry;
    struct Target;
    Status attach(Widget& widget, std::string key, UiPropertyBinding binding);
    void detach(Widget* widget);
    void edit(const std::shared_ptr<Target>& target, std::string value);
    struct Derived { std::vector<std::string> inputs; Compute compute; };
    UiFieldSchema schema_;
    std::map<std::string, Derived, std::less<>> derived_;
    std::vector<std::string> order_;
    UiBindings values_, errors_;
    std::unordered_map<std::string, Validator> validators_;
    std::vector<std::shared_ptr<Target>> targets_;
    std::shared_ptr<UndoStack> history_;
    std::unordered_set<std::string> updating_;
};

// Private editors can validate their own fields and focus the first invalid child.
struct UiFormField {
    virtual ~UiFormField() = default;
    virtual Status validateInput() = 0;
};

// A form owns a private draft. Only a successful writer advances the baseline.
class FormSession {
public:
    using Writer = std::function<Status(const UiBindings&)>;
    using Rule = std::function<Status(const UiBindings&)>;
    explicit FormSession(UiBindings initial);
    [[nodiscard]] const std::shared_ptr<UiBindingContext>& fields() const noexcept { return fields_; }
    [[nodiscard]] bool dirty() const;
    [[nodiscard]] const std::string& invalidControl() const noexcept { return invalid_; }
    void addRule(std::string control, Rule rule);
    Status apply(const UiNode& form, const Writer& save, Widget* root = nullptr);
    Status reset();
private:
    UiBindings baseline_;
    std::shared_ptr<UiBindingContext> fields_;
    std::vector<std::pair<std::string, Rule>> rules_;
    std::string invalid_;
    bool applying_ = false;
};

// Inclusive finite limits for a custom numeric attribute.
struct UiNumberRange {
    double minimum, maximum;
    [[nodiscard]] Status validate(std::string_view key, std::string_view value) const;
};

// V3 descriptors contain data only. Execution stays in the application registry.
enum class UiControlRole { Leaf, Composite, Container };
struct UiPropertyInfo {
    UiAttributeKind kind = UiAttributeKind::Text;
    std::optional<std::string> initial;
    std::vector<std::string> choices;
    std::optional<UiNumberRange> range;
    std::string category, description;
    UiBindingMode mode = UiBindingMode::Static;
};
struct UiControlInfo {
    std::string type, title, category, description;
    Size size{140, 32};
    UiControlRole role = UiControlRole::Leaf;
    std::map<std::string, UiPropertyInfo, std::less<>> properties;
};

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

    using EventBinder = std::function<void(Widget&, std::shared_ptr<CommandRouter>, std::string)>;
    struct Control {
        UiControlInfo info;
        Factory factory;
        std::map<std::string, UiPropertyBinding, std::less<>> bindings;
        std::map<std::string, EventBinder, std::less<>> events;
    };
    Status registerControls(std::vector<Control> controls);
    [[nodiscard]] const UiControlInfo* describe(std::string_view type) const;
    [[nodiscard]] bool isContainer(std::string_view type) const;
    [[nodiscard]] bool isProxy(std::string_view type) const { return proxies_.contains(type); }
    Status registerEvent(std::string_view type, std::string name, EventBinder binder);
    [[nodiscard]] Result<std::string> exportSchema(std::string_view type) const;
    [[nodiscard]] Result<std::string> exportSchema(std::string_view type, int version) const;
    Status setNumberRange(std::string_view type, std::string property, UiNumberRange range);
    // Tooling proxies only. No plugin DLLs or scripts are executed.
    Status discoverSchemas(const std::filesystem::path& directory);
    [[nodiscard]] Result<std::unique_ptr<Widget>> build(
        const UiNode& node, const UiBindings& bindings, std::shared_ptr<CommandRouter> commands) const;
    [[nodiscard]] Result<std::unique_ptr<Widget>> buildLive(
        const UiNode& node, const std::shared_ptr<UiBindingContext>& context,
        std::shared_ptr<CommandRouter> commands) const;
    Status registerBinding(std::string_view type, std::string property, UiPropertyBinding binding);
    [[nodiscard]] Result<std::unique_ptr<Widget>> buildLive(
        const UiNode& node, const std::shared_ptr<UiBindingContext>& context) const;
    [[nodiscard]] std::vector<std::string> nodeTypes() const;
    [[nodiscard]] Status checkField(const UiFieldSchema& schema, std::string_view type,
                                    std::string_view key, std::string_view expression) const;
    [[nodiscard]] Status checkFields(const UiNode& root) const;
    [[nodiscard]] UiBindingMode bindingMode(std::string_view type, std::string_view key) const;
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
        std::map<std::string, UiNumberRange, std::less<>> ranges;
        std::map<std::string, UiPropertyBinding, std::less<>> bindings;
        std::map<std::string, EventBinder, std::less<>> events;
    };
    std::map<std::string, UiControlInfo, std::less<>> descriptions_;
    Status installControl(Control control, bool proxy);
    void installControls();
    static Status configureCollection(Widget& widget, const UiNode& node,
                                      const std::shared_ptr<CommandRouter>& commands);
    std::set<std::string, std::less<>> proxies_;
    void installBindings();
    Result<std::unique_ptr<Widget>> buildNode(const UiNode& node, const UiBindings& values,
                                              UiBindingContext* context, const std::shared_ptr<CommandRouter>& commands) const;
    std::map<std::string, Entry, std::less<>> entries_;
};

[[nodiscard]] std::string inspectWidgetTree(const Widget& root);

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

    Status setLayout(std::span<const int> path, std::string layout, float spacing = 8, int columns = 2);
    Status bindEvent(std::span<const int> path, std::string event, std::string command);
    Status setAttribute(std::span<const int> path, std::string key, std::string value);
    Status removeAttribute(std::span<const int> path, std::string_view key);
    Status moveNode(std::span<const int> path, float dx, float dy);
    Status resizeNode(std::span<const int> path, float width, float height);
    // Append to a panel and return the path after removal of the old sibling.
    Result<std::vector<int>> reparent(std::span<const int> path, std::span<const int> parent);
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

