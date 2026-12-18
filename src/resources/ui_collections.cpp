module aurora.ui;

import std;

namespace aurora {
Date parseUiDate(std::string_view text);

std::vector<std::string> uiCollectionFields(std::string_view property) {
    if (property == "nodes") return {"Path"};
    if (property == "choices") return {"Value", "Label"};
    if (property == "columnsSpec") return {"Field", "Title", "Width", "Align", "Editable", "Sortable"};
    if (property == "menus") return {"Menu", "Label", "Command", "Shortcut"};
    if (property == "actions") return {"Label", "Command", "Shortcut", "Glyph", "Hint"};
    return {};
}

std::string serializeUiRows(const UiRows& rows) {
    std::string text;
    for (size_t i = 0; i < rows.size(); ++i) {
        if (i) text += '|';
        for (size_t j = 0; j < rows[i].size(); ++j) {
            if (j) text += ';';
            for (char ch : rows[i][j]) {
                if (ch == ';')
                    text += "%3B";
                else if (ch == '|')
                    text += "%7C";
                else if (ch == '%')
                    text += "%25";
                else
                    text += ch;
            }
        }
    }
    return text;
}

Result<UiRows> parseUiRows(std::string_view property, std::string_view text) {
    const auto fields = uiCollectionFields(property);
    auto invalid = [&](std::string message) {
        return std::unexpected(Error::make(ErrorCode::InvalidFormat, std::string(property) + ": " + message));
    };
    if (fields.empty() && property != "sampleRows") return invalid("unknown collection");
    UiRows rows;
    if (text.empty()) return rows;
    if (property == "nodes") {
        for (auto part : text | std::views::split('|')) {
            std::string path(part.begin(),part.end());
            if (path.empty() || path.front()=='/' || path.back()=='/' || path.contains("//"))
                return invalid("expected Parent/Child paths");
            rows.push_back({path});
        }
        return rows;
    }
    rows.push_back({""});
    for (size_t i = 0; i < text.size(); ++i) {
        const char ch = text[i];
        if (ch == '|')
            rows.push_back({""});
        else if (ch == ';')
            rows.back().emplace_back();
        else if (ch == '%') {
            const auto escape = text.substr(i, 3);
            if (escape == "%25")
                rows.back().back() += '%';
            else if (escape == "%7C")
                rows.back().back() += '|';
            else if (escape == "%3B")
                rows.back().back() += ';';
            else
                return invalid("invalid escape");
            i += 2;
        } else
            rows.back().back() += ch;
    }
    std::set<std::string> keys;
    for (const auto& row : rows) {
        if (fields.empty()) continue;
        if (row.size() != fields.size() || row[0].empty())
            return invalid("expected " + std::to_string(fields.size()) + " fields");
        if (property == "choices" || property == "columnsSpec") {
            if (!keys.insert(row[0]).second) return invalid("duplicate key " + row[0]);
            if (row[1].empty()) return invalid("missing label for " + row[0]);
        }
        if (property == "columnsSpec") {
            float width{};
            auto end = row[2].data() + row[2].size();
            auto result = std::from_chars(row[2].data(), end, width);
            if (result.ec != std::errc{} || result.ptr != end || !std::isfinite(width) || width <= 0 ||
                (row[3] != "left" && row[3] != "center" && row[3] != "right") ||
                (row[4] != "true" && row[4] != "false") || (row[5] != "true" && row[5] != "false"))
                return invalid("invalid width, alignment or flags for " + row[0]);
        }
    }
    return rows;
}

namespace {
using Chord = std::pair<Key, Modifier>;

std::optional<Chord> shortcut(std::string_view text) {
    Modifier mods{};
    while (text.contains('+')) {
        auto token = text.substr(0, text.find('+'));
        auto flag = token == "Ctrl"    ? Modifier::Control
                    : token == "Alt"   ? Modifier::Alt
                    : token == "Shift" ? Modifier::Shift
                                       : Modifier::None;
        if (flag == Modifier::None || hasModifier(mods, flag)) return {};
        mods = mods | flag;
        text.remove_prefix(token.size() + 1);
    }
    if (text == "Delete") return Chord(Key::Delete, mods);
    if (text.size() == 1 && text.front() >= 'A' && text.front() <= 'Z' && mods != Modifier::None)
        return Chord(static_cast<Key>(text.front()), mods);
    for (int i = 1; i <= 12; ++i)
        if (text == "F" + std::to_string(i)) return Chord(static_cast<Key>(static_cast<int>(Key::F1) + i - 1), mods);
    return {};
}

Status inspectForm(const UiNode& node, std::map<Chord, std::string>& shortcuts) {
    const auto fail = [&](std::string message) {
        return std::unexpected(
            Error::make(ErrorCode::InvalidFormat, node.attribute("name", node.type) + ": " + message));
    };
    const auto check = [&](std::string_view key) { return node.has(key) && !node.attribute(key).contains('{'); };
    const auto number = [&](std::string_view key) -> std::optional<double> {
        if (!check(key)) return {};
        const auto s = node.attribute(key);
        double v{};
        auto r = std::from_chars(s.data(), s.data() + s.size(), v);
        if (r.ec != std::errc{} || r.ptr != s.data() + s.size() || !std::isfinite(v)) return {};
        return v;
    };
    if (node.type == "datepicker" || node.type == "daterangepicker") {
        for (auto attr : {"date", "start", "end"}) {
            if (!check(attr)) continue;
            try {
                (void)parseUiDate(node.attribute(attr));
            } catch (const std::invalid_argument& err) {
                return fail(err.what());
            }
        }
    }
    if (auto n = number("dockSize"); n && (*n < 40 || *n > 1200))
        return fail("dockSize requires 40 to 1200");
    if (node.type == "treeview" && check("nodes")) {
        if (auto nodes=parseUiRows("nodes",node.attribute("nodes")); !nodes) return fail(nodes.error().message);
    }
    if (node.type == "treeview") {
        auto paths = node.attribute("nodes");
        for (auto key : {"checkedNodes", "disabledNodes"}) {
            if (!check(key) || node.attribute(key).empty()) continue;
            if (node.attribute("checkable") != "true") return fail("enable checkable for node state");
            auto entries = parseUiRows("nodes", node.attribute(key));
            if (!entries) return fail(entries.error().message);
            for (const auto& row : *entries) {
                bool found = false;
                for (auto path : paths | std::views::split('|')) {
                    std::string_view part(path.begin(), path.end());
                    if (part == row.front() || part.starts_with(row.front() + "/")) found = true;
                }
                if (!found) return fail("unknown tree path " + row.front());
            }
        }
    }
    if (node.type == "tabview") {
        if (auto index = number("current"); index && *index >= node.children.size())
            return fail("tab index out of range");
    }
    if (node.type == "slider") {
        auto lo = number("min"), hi = number("max");
        if (!node.has("min")) lo = 0;
        if (!node.has("max")) hi = 100;
        const auto step = number("step"), value = number("value");
        if (step && *step < 0) return fail("step must be nonnegative");
        if (lo && hi && *lo > *hi) return fail("min exceeds max");
        if (value && ((lo && *value < *lo) || (hi && *value > *hi))) return fail("value outside slider range");
    }
    if (node.type == "scrollbar") {
        const auto maximum = number("max").value_or(100);
        if (maximum < 0 || number("page").value_or(0) < 0) return fail("negative scroll extent");
        if (auto v = number("value"); v && (*v < 0 || *v > maximum)) return fail("scroll value outside range");
    }
    if (node.type == "textbox") {
        auto lo = number("minimum"), hi = number("maximum"), minLength = number("minLength"),
             maxLength = number("maxLength");
        if ((node.has("integer") || node.has("unit")) && (!lo || !hi))
            return fail("numeric input requires minimum and maximum");
        if (lo && hi && *lo > *hi) return fail("minimum exceeds maximum");
        if (minLength && maxLength && *maxLength > 0 && *minLength > *maxLength) return fail("invalid length limits");
    }
    if (node.type == "panel" && node.attribute("dialog") == "true") {
        for (auto key : {"width", "height", "minWidth", "minHeight"})
            if (auto n = number(key); n && (*n <= 0 || *n > 16384)) return fail("invalid dialog size");
    }
    if (node.type == "combobox" || node.type == "listbox") {
        if (node.has("current") && node.has("value")) return fail("choose current or value");
        if (node.has("items") && node.has("choices")) return fail("choose items or choices");
        if (auto index = number("current"); index && (!node.has("items") || check("items"))) {
            const auto items = node.attribute("items");
            auto count = items.empty() ? 0 : 1 + static_cast<int>(std::ranges::count(items, '|'));
            if (node.has("choices")) {
                auto options = parseUiRows("choices", node.attribute("choices"));
                if (!options) return fail(options.error().message);
                count = static_cast<int>(options->size());
            }
            if (*index < -1 || *index >= count) return fail("current outside option range");
        }
        if (node.has("choices")) {
            auto rows = parseUiRows("choices", node.attribute("choices"));
            if (!rows) return fail(rows.error().message);
            if (check("value") && !node.attribute("value").empty() &&
                std::ranges::none_of(*rows, [&](auto& row) { return row.front() == node.attribute("value"); }))
                return fail("unknown choice value");
        }
    }
    if (node.type == "tableview" && (node.has("columnsSpec") || node.has("sampleRows"))) {
        auto cols = parseUiRows("columnsSpec", node.attribute("columnsSpec"));
        if (!cols) return fail(cols.error().message);
        auto rows = parseUiRows("sampleRows", node.attribute("sampleRows"));
        if (!rows) return fail(rows.error().message);
        for (auto& row : *rows)
            if (row.size() != cols->size()) return fail("sample row width differs from columns");
    }
    if (node.type == "menubar" || node.type == "toolbar") {
        const bool menu = node.type == "menubar";
        const auto prop = menu ? "menus" : "actions";
        auto items = parseUiRows(prop, node.attribute(prop));
        if (!items) return fail(items.error().message);
        for (const auto& row : *items) {
            const auto& label = row[menu ? 1 : 0];
            const auto& id = row[menu ? 2 : 1];
            const auto& key = row[menu ? 3 : 2];
            if (label == "-") {
                if (!id.empty() || !key.empty() || (!menu && (!row[3].empty() || !row[4].empty())))
                    return fail("separator cannot invoke a command or carry metadata");
                continue;
            }
            if (label.empty() || id.empty() || !std::ranges::all_of(id, [](unsigned char c) {
                    return std::isalnum(c) || c == '.' || c == '-' || c == '_';
                }))
                return fail("invalid command " + id);
            if (key.empty()) continue;
            auto chord = shortcut(key);
            if (!chord) return fail("invalid shortcut " + key);
            auto [it, added] = shortcuts.emplace(*chord, id);
            if (!added && it->second != id) return fail("shortcut conflict " + key);
        }
    }
    for (const auto& child : node.children)
        if (auto ok = inspectForm(child, shortcuts); !ok) return ok;
    return {};
}
} // namespace

Status validateForm(const UiNode& root) {
    std::map<Chord, std::string> shortcuts;
    return inspectForm(root, shortcuts);
}

void installFormShortcuts(const UiNode& root, CommandRouter& router) {
    std::map<Chord, std::string> shortcuts;
    if (inspectForm(root, shortcuts))
        for (const auto& [keys, id] : shortcuts)
            router.setShortcut(keys.first, keys.second, id);
}
} // namespace aurora
