// Aurora UI public module partition: Theme and color roles.
export module aurora.ui:theme;

import std;
import aurora.core;
import :paint;

export {
// ===== theme/theme.hpp =====

namespace aurora {



// Colors of every visual role used by the built-in widgets. Custom controls

// should also source their colors here so that light/dark switching works.

struct Palette {

    Color window;        // top-level background

    Color surface;       // cards, popups, menus

    Color surfaceAlt;    // inputs, list rows, headers

    Color surfaceHover;  // hovered rows / ghost buttons

    Color border;

    Color borderStrong;

    Color text;

    Color textSecondary;

    Color textDisabled;

    Color accent;

    Color accentHover;

    Color accentPressed;

    Color onAccent;

    Color danger;

    Color dangerHover;

    Color success;

    Color warning;

    Color hoverOverlay;

    Color pressedOverlay;

    Color selection;      // text selection / active list row

    Color focusRing;

    Color scrollbarThumb;

    Color scrollbarThumbHover;

    Color separator;

};



struct Metrics {

    float cornerRadius = 10.0f;

    float controlRadius = 6.0f;

    float controlHeight = 36.0f;

    float inputHeight = 34.0f;

    float spacing = 8.0f;

    float padding = 16.0f;

    float borderWidth = 1.0f;

    float focusRingWidth = 2.0f;

    float scrollbarWidth = 10.0f;

    float sliderTrackHeight = 4.0f;

    float sliderThumbRadius = 8.0f;

    float titleBarHeight = 40.0f;

    float menuBarHeight = 34.0f;

    float statusBarHeight = 26.0f;

    float listItemHeight = 32.0f;

    float tabHeight = 40.0f;

};



struct Typography {

    Font body;

    Font bodyStrong;

    Font smallText;

    Font title;

    Font heading;

    Font mono;

};



// Stable names for theme colors, so controls (and applications) can store a

// role instead of a resolved color and follow light/dark switches at paint time.

enum class ColorRole : std::uint8_t {

    Window,

    Surface,

    SurfaceAlt,

    SurfaceHover,

    Border,

    BorderStrong,

    Text,

    TextSecondary,

    TextDisabled,

    Accent,

    AccentHover,

    AccentPressed,

    OnAccent,

    Danger,

    DangerHover,

    Success,

    Warning,

    HoverOverlay,

    PressedOverlay,

    Selection,

    FocusRing,

    ScrollbarThumb,

    ScrollbarThumbHover,

    Separator,

};



// Theme is a plain value type; Application::setTheme() swaps it at runtime.

struct Theme {

    std::string name = "light";

    bool dark_mode = false;

    Palette palette;

    Metrics metrics;

    Typography fonts;



    [[nodiscard]] static Theme light();

    [[nodiscard]] static Theme dark();

    // Windows high-contrast palette sourced from GetSysColor().

    [[nodiscard]] static Theme highContrast();



    [[nodiscard]] Color color(ColorRole role) const noexcept;

    [[nodiscard]] bool isDark() const noexcept { return dark_mode; }

};



// Built-in fallback theme used before an Application / Window exists.

[[nodiscard]] const Theme& defaultTheme();

// WCAG 2.x relative contrast ratio for opaque colors (1.0..21.0).
[[nodiscard]] double contrastRatio(Color foreground, Color background);

// -- Strongly typed style / state system -----------------------------------

enum class StyleState : std::uint8_t { Normal, Hover, Pressed, Focused, Disabled };

struct StyleProperties {
    std::optional<Color> background;
    std::optional<Color> text;
    std::optional<Color> border;
    std::optional<Color> accent;
    std::optional<float> radius;
    std::optional<Insets> padding;
    std::optional<Font> font;
};

// Class/state style sheet. Selectors are widget class names ("Button",
// "Label", ...) or "*" for a wildcard. Later/more specific rules win.
class StyleSheet {
public:
    void addRule(std::string selector, StyleState state, StyleProperties properties);

    // Minimal resource syntax:
    //   Button { background: #2563eb; text: #ffffff; radius: 6; }
    //   Button:hover { background: #1d4ed8; }
    Status loadFromString(std::string_view source);

    void clear() noexcept;

    [[nodiscard]] std::size_t ruleCount() const noexcept { return rules_.size(); }

    [[nodiscard]] StyleProperties resolve(std::string_view widget_class, StyleState state) const;

private:
    struct Rule {
        std::string selector;
        StyleState state = StyleState::Normal;
        StyleProperties properties;
    };
    std::vector<Rule> rules_;
};

void setGlobalStyleSheet(StyleSheet style_sheet);

[[nodiscard]] const StyleSheet& globalStyleSheet();

void clearGlobalStyleSheet();

// Loads a style resource from disk; parse errors are returned as Result.
[[nodiscard]] Result<StyleSheet> loadStyleSheetFromFile(const std::filesystem::path& file);



}  // namespace aurora



}  // export




