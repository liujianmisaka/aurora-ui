module aurora.ui;

import std;

namespace aurora {
FormSession::FormSession(UiBindings initial)
    : baseline_(std::move(initial)), fields_(std::make_shared<UiBindingContext>(baseline_)) {}

bool FormSession::dirty() const {
    // A projection registered after construction is not a user edit.
    const auto& values = fields_->values();
    for (const auto& [key, value] : values) {
        if (fields_->isDerived(key)) continue;
        auto saved = baseline_.find(key);
        if (saved == baseline_.end() || saved->second != value) return true;
    }
    return false;
}

void FormSession::addRule(std::string control, Rule rule) {
    if (rule) rules_.emplace_back(std::move(control), std::move(rule));
}

Status FormSession::apply(const UiNode& form, const Writer& save, Widget* root) {
    if (applying_ || !save)
        return std::unexpected(Error::make(ErrorCode::InvalidArgument, "invalid or recursive submit"));
    struct Guard {
        bool& flag;
        ~Guard() { flag = false; }
    } guard{applying_};
    applying_ = true;
    invalid_.clear();
    auto declared = parseUiFields(form.attribute("fields"));
    if (!declared) return std::unexpected(declared.error());
    if (auto ok = fields_->define(*declared); !ok) return ok;
    auto snapshot = fields_->values();
    std::unordered_set<std::string> checked;
    auto validate = [&](const std::string& key, const std::string& name) -> Status {
        if (!checked.insert(key).second) return {};
        if (auto parsed = fields_->typedValue(key); !parsed) {
            invalid_ = name;
            return std::unexpected(Error::make(ErrorCode::InvalidArgument, key + ": " + parsed.error().message));
        }
        return {};
    };
    const auto check = [&](auto&& self, const UiNode& n) -> Status {
        for (const auto& [property, expression] : n.attributes) {
            if (!expression.starts_with("@{") || !expression.ends_with('}')) continue;
            auto key = expression.substr(2, expression.size() - 3);
            if (fields_->schema().contains(key))
                if (auto ok = validate(key, n.attribute("name", key)); !ok) return ok;
        }
        if (n.type == "textbox") {
            auto text = n.attribute("text");
            const auto fail = [&](std::string why) -> Status {
                invalid_ = n.attribute("name");
                return std::unexpected(Error::make(ErrorCode::InvalidArgument, invalid_ + ": " + why));
            };
            if (text.starts_with("@{") || text.starts_with("${")) {
                const auto key = text.substr(2, text.size() - 3);
                if (!snapshot.contains(key)) return fail("missing field " + key);
                text = snapshot.at(key);
            }
            if (n.attribute("required") == "true" && text.find_first_not_of(" \t\n\r") == std::string::npos)
                return fail("required");
            const auto size = utf8ToWide(text).size();
            if (std::cmp_less(size, std::stoi(n.attribute("minLength", "0")))) return fail("too short");
            const auto limit = std::stoi(n.attribute("maxLength", "0"));
            if (limit && std::cmp_greater(size, limit)) return fail("too long");
            if (n.has("integer") || n.has("unit")) {
                NumericInput spec{std::stod(n.attribute("minimum")), std::stod(n.attribute("maximum")),
                                  n.attribute("integer") == "true", n.attribute("required") == "true",
                                  n.attribute("unit")};
                if (auto result = spec.validate(text); !result) return fail(result.error().message);
            } else if (!text.empty() && (n.has("minimum") || n.has("maximum"))) {
                double value{};
                auto end = text.data() + text.size();
                auto parsed = std::from_chars(text.data(), end, value);
                if (parsed.ec != std::errc{} || parsed.ptr != end || !std::isfinite(value) ||
                    (n.has("minimum") && value < std::stod(n.attribute("minimum"))) ||
                    (n.has("maximum") && value > std::stod(n.attribute("maximum"))))
                    return fail("number outside permitted range");
            }
        }
        for (auto& child : n.children)
            if (auto ok = self(self, child); !ok) return ok;
        return {};
    };
    try {
        if (auto ok = check(check, form); !ok) return ok;
        for (const auto& [key, spec] : fields_->schema())
            if (auto ok = validate(key, key); !ok) return ok;
        if (root) {
            Status result;
            root->forEachPreorder([&](Widget& widget) {
                if (!result) return;
                if (auto* field = dynamic_cast<UiFormField*>(&widget)) {
                    result = field->validateInput();
                    if (!result) invalid_ = widget.name();
                }
            });
            if (!result) return result;
        }
        for (const auto& [control, rule] : rules_) {
            if (auto ok = rule(snapshot); !ok) {
                invalid_ = control;
                return ok;
            }
        }
        if (auto ok = save(snapshot); !ok) return ok;
        baseline_ = std::move(snapshot);
        return {};
    } catch (const std::exception& e) {
        return std::unexpected(Error::make(ErrorCode::InvalidArgument, e.what()));
    }
}

Status FormSession::reset() {
    if (applying_) return std::unexpected(Error::make(ErrorCode::InvalidArgument, "submit in progress"));
    for (const auto& [key, value] : baseline_) {
        if (fields_->isDerived(key)) continue;
        if (auto ok = fields_->set(key, value); !ok) return ok;
    }
    invalid_.clear();
    return {};
}
} // namespace aurora
