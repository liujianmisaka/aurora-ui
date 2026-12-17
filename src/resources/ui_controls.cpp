module aurora.ui;
import std;
import :ui_syntax;

namespace aurora {
const UiControlInfo* UiRegistry::describe(std::string_view type) const {
    const auto it = descriptions_.find(type);
    return it == descriptions_.end() ? nullptr : &it->second;
}

bool UiRegistry::isContainer(std::string_view type) const {
    const auto* info = describe(type);
    return info ? info->role == UiControlRole::Container : (type == "panel" || type == "groupbox" || type == "dockcontainer" || type == "tabview" || type == "scrollview");
}

Status UiRegistry::registerControls(std::vector<Control> controls) {
    auto candidate = *this;
    for (auto& control : controls) {
        if (auto ok = candidate.installControl(std::move(control), false); !ok) return ok;
    }
    *this = std::move(candidate);
    return {};
}

Status UiRegistry::installControl(Control control, bool proxy) {
    auto& info = control.info;
    const auto type = info.type;
    auto fail = [&](std::string detail) -> Status {
        return std::unexpected(Error::make(ErrorCode::InvalidArgument, type + ": " + detail));
    };
    auto dimension = [](float v) { return v >= 1 && v <= 16384; };
    if (!dimension(info.size.width) || !dimension(info.size.height) || info.role > UiControlRole::Container)
        return fail("invalid dimensions or role");
    Attributes attributes;
    for (auto& [key, prop] : info.properties) {
        if (prop.kind > UiAttributeKind::Dock || prop.mode > UiBindingMode::Unknown)
            return fail("invalid property " + key);
        if (prop.kind == UiAttributeKind::Command &&
            (prop.initial || prop.mode != UiBindingMode::Static || (!proxy && !control.events.contains(key))))
            return fail("invalid event " + key);
        if (prop.choices.size() > 1024) return fail("too many choices");
        if (!prop.choices.empty()) {
            std::set<std::string> options;
            for (const auto& v : prop.choices)
                if (v.empty() || !options.insert(v).second || prop.kind != UiAttributeKind::Text)
                    return fail("invalid choices " + key);
        }
        if (prop.initial && detail::isBinding(*prop.initial)) return fail("nonliteral default " + key);
        attributes.emplace(key, prop.kind);
    }
    if (proxy) {
        control.factory = [type, role = info.role](const UiNode& n) -> Result<std::unique_ptr<Widget>> {
            if (role == UiControlRole::Container) return std::make_unique<Panel>();
            return std::make_unique<Label>("[" + type + "] " + n.attribute("text", n.attribute("name")));
        };
    }
    if (auto ok = registerType(type, std::move(attributes), std::move(control.factory)); !ok) return ok;
    for (auto& [key, fn] : control.events) {
        if (!fn || !info.properties.contains(key) || info.properties.at(key).kind != UiAttributeKind::Command)
            return fail("undeclared event " + key);
        entries_.at(type).events.emplace(key, std::move(fn));
    }
    for (auto& [key, binding] : control.bindings) {
        if (!info.properties.contains(key) || info.properties.at(key).kind == UiAttributeKind::Command)
            return fail("undeclared property " + key);
        if (auto ok = registerBinding(type, key, std::move(binding)); !ok) return ok;
    }
    for (auto& [key, prop] : info.properties) {
        if (!proxy) prop.mode = bindingMode(type, key);
        if (prop.range) {
            if (auto ok = setNumberRange(type, key, *prop.range); !ok) return ok;
        }
    }
    descriptions_.emplace(type, std::move(info));
    for (const auto& [key, prop] : descriptions_.at(type).properties) {
        if (prop.initial) {
            if (auto ok = validateAttribute(type, key, *prop.initial); !ok) return ok;
        }
    }
    return {};
}
} // namespace aurora
