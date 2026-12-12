module aurora.ui;

import std;

namespace aurora {

std::string DockContainer::saveLayout() const {
    std::ostringstream stream;
    stream.imbue(std::locale::classic());
    stream << "AuroraDock/1 " << std::count_if(entries_.begin(), entries_.end(),
        [](const Entry& pane) { return !pane.id.empty(); });
    stream << std::setprecision(std::numeric_limits<float>::max_digits10);
    for (const auto& pane : entries_) {
        if (pane.id.empty()) continue;
        const Rect b = pane.mode == DockMode::Floating
            ? Rect{pane.floating->position(), pane.floating->size()} : pane.bounds;
        stream << ' ' << std::quoted(pane.id) << ' ' << static_cast<int>(pane.side)
               << ' ' << static_cast<int>(pane.mode) << ' ' << pane.extent
               << ' ' << b.x << ' ' << b.y << ' ' << b.width << ' ' << b.height;
    }
    return stream.str();
}

Status DockContainer::restoreLayout(std::string_view layout) {
    const auto invalid = [] { return std::unexpected(Error::make(
        ErrorCode::InvalidFormat, "invalid or incompatible dock layout")); };
    if (layout.size() > 1024 * 1024) return invalid();
    std::istringstream input{std::string(layout)};
    input.imbue(std::locale::classic());
    std::string version;
    std::size_t count = 0;
    std::vector<std::size_t> slots;
    for (std::size_t i = 0; i < entries_.size(); ++i)
        if (!entries_[i].id.empty()) slots.push_back(i);
    if (!(input >> version >> count) || version != "AuroraDock/1" || count != slots.size())
        return invalid();

    struct Placement { std::string id; int side, mode; float extent; Rect bounds; };
    std::vector<Placement> panes(count);
    std::set<std::string> seen;
    for (auto& p : panes) {
        auto& b = p.bounds;
        if (!(input >> std::quoted(p.id) >> p.side >> p.mode >> p.extent
                    >> b.x >> b.y >> b.width >> b.height) ||
            !findDock(p.id) || !seen.insert(p.id).second ||
            p.side < 0 || p.side >= static_cast<int>(DockSide::Fill) ||
            p.mode < 0 || p.mode > static_cast<int>(DockMode::Hidden) ||
            !(p.extent >= 40 && p.extent <= 1200) ||
            !(std::abs(b.x) <= 100000 && std::abs(b.y) <= 100000 &&
              b.width >= 96 && b.width <= 32768 && b.height >= 72 && b.height <= 32768))
            return invalid();
    }
    if (!(input >> std::ws).eof()) return invalid();

    // Validate the whole snapshot before moving any child or native window.
    for (std::size_t i = 0; i < count; ++i) {
        const auto& p = panes[i];
        auto* matching = findDock(p.id);
        if (&entries_[slots[i]] != matching) std::swap(entries_[slots[i]], *matching);
        auto& entry = entries_[slots[i]];
        entry.side = static_cast<DockSide>(p.side);
        entry.extent = p.extent;
        entry.bounds = p.bounds;
        if (!setDockMode(p.id, static_cast<DockMode>(p.mode))) return invalid();
        entry.bounds = p.bounds;
    }
    return {};
}

}  // namespace aurora
