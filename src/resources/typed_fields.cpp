module aurora.ui;

import std;
import :ui_syntax;

namespace aurora {
namespace {
auto fieldError(std::string message) {
    return std::unexpected(Error::make(ErrorCode::InvalidArgument, std::move(message)));
}

bool fieldName(std::string_view s) {
    return !s.empty() && s.front() != '.' && std::ranges::all_of(s, [](unsigned char c) {
        return std::isalnum(c) || c == '_' || c == '.' || c == '-';
    });
}
} // namespace

std::string UiFieldSpec::description() const {
    std::string result;
    switch (kind) {
    case UiFieldKind::Text:
        result = "text";
        break;
    case UiFieldKind::Integer:
        result = "int";
        break;
    case UiFieldKind::Floating:
        result = "float";
        break;
    case UiFieldKind::Boolean:
        result = "bool";
        break;
    case UiFieldKind::Enumeration:
        result = "enum(";
        for (const auto& item : choices) {
            if (result.back() != '(')
                result += '|';
            result += item;
        }
        result += ')';
        break;
    }
    if (nullable)
        result += '?';
    if (!writable)
        result += ":ro";
    return result;
}

Result<UiFieldValue> UiFieldSpec::parse(std::string_view text) const {
    if (nullable && text.empty())
        return UiFieldValue{std::monostate{}};
    if (kind == UiFieldKind::Text)
        return UiFieldValue{std::string(text)};
    if (!text.empty()) {
        const auto number = [&](auto& value) {
            const auto end = text.data() + text.size();
            auto r = std::from_chars(text.data(), end, value);
            return r.ec == std::errc{} && r.ptr == end;
        };
        if (kind == UiFieldKind::Integer) {
            std::int64_t i{};
            if (number(i))
                return UiFieldValue{i};
        } else if (kind == UiFieldKind::Floating) {
            double d{};
            if (number(d) && std::isfinite(d))
                return UiFieldValue{d};
        } else if (kind == UiFieldKind::Boolean) {
            if (text == "true" || text == "false")
                return UiFieldValue{text == "true"};
        } else if (kind == UiFieldKind::Enumeration && std::ranges::find(choices, text) != choices.end()) {
            return UiFieldValue{UiEnumValue{std::string(text)}};
        }
    }
    return fieldError("expected " + description());
}

Result<std::string> UiFieldSpec::format(const UiFieldValue& value) const {
    if (nullable && std::holds_alternative<std::monostate>(value))
        return std::string{};
    std::string text = std::visit(
        [](const auto& v) -> std::string {
            using T = std::decay_t<decltype(v)>;
            if constexpr (std::is_same_v<T, std::monostate>)
                return {};
            else if constexpr (std::is_same_v<T, UiEnumValue>)
                return v.name;
            else
                return std::format("{}", v);
        },
        value);
    auto roundTrip = parse(text);
    if (!roundTrip || *roundTrip != value)
        return fieldError("incompatible value for " + description());
    return text;
}

Result<UiFieldSchema> parseUiFields(std::string_view declaration) {
    UiFieldSchema result;
    if (declaration.empty())
        return result;
    for (auto pair : declaration | std::views::split(';')) {
        std::string_view item(pair.begin(), pair.end());
        auto colon = item.find(':');
        auto name = item.substr(0, colon);
        if (colon == item.npos || !fieldName(name) || result.contains(name))
            return fieldError("invalid or duplicate field: " + std::string(item));
        auto type = item.substr(colon + 1);
        UiFieldSpec spec;
        if (type.ends_with(":ro")) {
            spec.writable = false;
            type.remove_suffix(3);
        }
        if (type.ends_with('?')) {
            spec.nullable = true;
            type.remove_suffix(1);
        }
        if (type == "int")
            spec.kind = UiFieldKind::Integer;
        else if (type == "float")
            spec.kind = UiFieldKind::Floating;
        else if (type == "bool")
            spec.kind = UiFieldKind::Boolean;
        else if (type.starts_with("enum(") && type.ends_with(')') && type.size() > 6) {
            spec.kind = UiFieldKind::Enumeration;
            for (auto part : type.substr(5, type.size() - 6) | std::views::split('|')) {
                std::string choice(part.begin(), part.end());
                if (!fieldName(choice) || std::ranges::find(spec.choices, choice) != spec.choices.end())
                    return fieldError("invalid enum: " + std::string(name));
                spec.choices.push_back(std::move(choice));
            }
        } else if (type != "text")
            return fieldError("unknown field type: " + std::string(item));
        result.emplace(name, std::move(spec));
    }
    return result;
}

Status UiRegistry::checkField(const UiFieldSchema& schema, std::string_view type, std::string_view key,
                              std::string_view expression) const {
    if (schema.empty() || !detail::isBinding(expression))
        return {};
    auto name = expression.substr(2, expression.size() - 3);
    auto found = schema.find(name);
    const auto fail = [&](std::string_view why) -> Status {
        return fieldError(std::format("{}.{} -> {}: {}", type, key, name, why));
    };
    if (found == schema.end())
        return fail("undeclared field");
    const auto& spec = found->second;
    auto mode = bindingMode(type, key);
    if (mode == UiBindingMode::Static || mode == UiBindingMode::Unknown)
        return fail("no live binding");
    if (expression.front() == '@' && (!spec.writable || mode != UiBindingMode::WriteBack))
        return fail("write-back requires writable field and property");
    auto kind = attributes(type).at(std::string(key));
    if (kind == UiAttributeKind::Text) {
        if (auto* info = describe(type); info && info->properties.contains(key)) {
            const auto& options = info->properties.find(key)->second.choices;
            if (!options.empty() && spec.kind == UiFieldKind::Enumeration) {
                if (spec.nullable)
                    return fail("enum property does not accept an empty value");
                for (const auto& choice : spec.choices)
                    if (std::ranges::find(options, choice) == options.end())
                        return fail("unsupported choice " + choice);
                if (expression.front() == '@' && options.size() != spec.choices.size())
                    return fail("field cannot represent all choices");
            }
        }
        return {};
    }
    if (spec.nullable)
        return fail("nullable field requires a text property");
    if (kind == UiAttributeKind::Boolean && spec.kind == UiFieldKind::Boolean)
        return {};
    if (kind == UiAttributeKind::Index && spec.kind == UiFieldKind::Integer)
        return {};
    if (kind == UiAttributeKind::Number &&
        (spec.kind == UiFieldKind::Integer || spec.kind == UiFieldKind::Floating))
        return {};
    return fail("incompatible field type " + spec.description());
}

Status UiRegistry::checkFields(const UiNode& root) const {
    auto schema = parseUiFields(root.attribute("fields"));
    if (!schema)
        return std::unexpected(schema.error());
    const auto walk = [&](auto&& self, const UiNode& n) -> Status {
        if (&n != &root && n.has("fields"))
            return fieldError("declare fields on the form root");
        for (const auto& [key, expr] : n.attributes)
            if (auto ok = checkField(*schema, n.type, key, expr); !ok)
                return ok;
        for (const auto& child : n.children)
            if (auto ok = self(self, child); !ok)
                return ok;
        return {};
    };
    return walk(walk, root);
}

Status UiBindingContext::define(const UiFieldSchema& schema) {
    for (const auto& [key, spec] : schema) {
        if (auto old = schema_.find(key); old != schema_.end() && old->second != spec)
            return fieldError("conflicting field: " + key);
        if (spec.writable && isDerived(key))
            return fieldError("derived field must be read-only: " + key);
    }
    schema_.insert(schema.begin(), schema.end());
    return {};
}

Result<UiFieldValue> UiBindingContext::typedValue(std::string_view key) const {
    auto spec = schema_.find(key);
    if (spec == schema_.end() || !values_.contains(std::string(key)))
        return fieldError("missing field or declaration: " + std::string(key));
    return spec->second.parse(value(key));
}

Status UiBindingContext::setTyped(std::string key, const UiFieldValue& value) {
    auto spec = schema_.find(key);
    if (spec == schema_.end())
        return fieldError("unknown field: " + key);
    auto text = spec->second.format(value);
    if (!text)
        return std::unexpected(text.error());
    return set(std::move(key), std::move(*text));
}
} // namespace aurora
