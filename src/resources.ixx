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

    [[nodiscard]] const UiNode& root() const noexcept { return root_; }

private:
    UiNode root_;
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
