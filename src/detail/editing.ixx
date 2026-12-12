export module aurora.ui:editing;

import std;

export namespace aurora::detail {

// Limit the bypass to the current editor paint, including IME overlays.
struct EditableTextScope {
    static inline thread_local bool active = false;
    bool previous = std::exchange(active, true);
    ~EditableTextScope() { active = previous; }
};

}  // namespace aurora::detail
