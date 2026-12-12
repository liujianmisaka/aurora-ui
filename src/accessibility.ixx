// Platform-independent capabilities. Borrowed callbacks are valid only during
// the current query. Providers must reacquire after checking attachment.
export module aurora.ui:accessibility;

import std;

export namespace aurora {

enum class AccessibleRole {
    Pane, Group, Button, CheckBox, RadioButton, Edit, ComboBox, List, Table,
    Tree, Text, Tab, Slider, ProgressBar, MenuBar, StatusBar
};

struct AccessibleRange {
    double value = 0;
    double minimum = 0;
    double maximum = 1;
    double step = 0.01;
    // No setter means read-only, both for discovery and for writes.
    std::function<void(double)> set;
};

struct AccessibleInfo {
    AccessibleRole role = AccessibleRole::Pane;
    std::string_view default_name;
    std::function<void()> invoke;
    std::optional<bool> checked;
    std::function<void()> toggle;
    std::optional<AccessibleRange> range;
    std::optional<bool> expanded;
    std::function<void(bool)> expand;
    std::function<std::string()> text;
    bool password = false;
    bool value_pattern = false;
    std::function<void(std::string)> set_text;
    // Text ranges use UTF-16 offsets, as in the platform provider.
    std::function<std::pair<int, int>()> selection;
    std::function<void(int, int)> select;
};

}  // namespace aurora
