module aurora.ui;

import std;

namespace aurora {

struct UiBindingContext::Target {
    Widget* widget = nullptr;
    std::string key;
    UiPropertyBinding property;
    ScopedConnection input, destruction;
};

std::string UiBindingContext::value(std::string_view key) const {
    auto it = values_.find(std::string(key));
    return it == values_.end() ? std::string{} : it->second;
}

std::string UiBindingContext::error(std::string_view key) const {
    auto it = errors_.find(std::string(key));
    return it == errors_.end() ? std::string{} : it->second;
}

void UiBindingContext::setValidator(std::string key, Validator validator) {
    if (validator) validators_[std::move(key)] = std::move(validator);
    else validators_.erase(key);
}

Status UiBindingContext::attach(Widget& widget, std::string key, UiPropertyBinding binding) {
    const std::string initial = value(key);
    try {
        if (auto it = validators_.find(key); it != validators_.end()) {
            if (auto ok = it->second(initial); !ok) return ok;
        }
        if (auto ok = binding.validate(widget, initial); !ok) return ok;
        binding.write(widget, initial);
        auto target = std::make_shared<Target>();
        target->key = std::move(key);
        target->widget = &widget;
        target->property = std::move(binding);
        const auto weak = weak_from_this();
        if (target->property.observe) {
            target->input = target->property.observe(widget,
                [weak, entry = std::weak_ptr(target)](std::string input) {
                    auto self = weak.lock();
                    auto ref = entry.lock();
                    if (self && ref && ref->widget) self->edit(ref, std::move(input));
                });
        }
        target->destruction = widget.destroyed.connect([weak, ptr = &widget] {
            if (auto self = weak.lock()) self->detach(ptr);
        });
        targets_.push_back(std::move(target));
        return {};
    } catch (const std::exception& ex) {
        return std::unexpected(Error::make(ErrorCode::InvalidFormat, ex.what()));
    }
}

void UiBindingContext::detach(Widget* widget) {
    std::erase_if(targets_, [widget](const auto& entry) {
        if (entry->widget != widget) return false;
        entry->widget = nullptr;
        entry->input.disconnect();
        entry->destruction.disconnect();
        return true;
    });
}

void UiBindingContext::unbind(Widget& subtree) {
    subtree.forEachPreorder([this](Widget& widget) { detach(&widget); });
}

Status UiBindingContext::set(std::string key, std::string next) {
    const auto keep = weak_from_this().lock();
    if (key.empty() || !updating_.insert(key).second)
        return std::unexpected(Error::make(ErrorCode::InvalidArgument, "empty or recursive binding key"));
    struct Update {
        std::unordered_set<std::string>& keys;
        const std::string& key;
        ~Update() { keys.erase(key); }
    } update{updating_, key};

    const bool existed = values_.contains(key);
    const std::string old = value(key);
    std::vector<std::shared_ptr<Target>> targets;
    for (const auto& t : targets_) if (t->key == key) targets.push_back(t);
    const auto write = [&](const std::string& text) {
        for (const auto& t : targets)
            if (t->widget) t->property.write(*t->widget, text);
    };
    Status result;
    try {
        if (auto it = validators_.find(key); it != validators_.end()) {
            auto check = it->second;
            result = check(next);
        }
        for (const auto& t : targets) {
            if (!result) break;
            if (t->widget) result = t->property.validate(*t->widget, next);
        }
        if (result) {
            errors_.erase(key);
            if (existed && old == next) return {};
            values_[key] = next;
            write(next);
        }
    } catch (const std::exception& ex) {
        result = std::unexpected(Error::make(ErrorCode::InvalidArgument, ex.what()));
    }
    if (!result) {
        if (existed) values_[key] = old;
        else values_.erase(key);
        // Roll back each live peer independently, including the editing control.
        for (const auto& t : targets) {
            if (!t->widget) continue;
            try {
                t->property.write(*t->widget, old);
            } catch (const std::exception& ex) {
                result.error().message += std::string(" (rollback failed: ") + ex.what() + ")";
            }
        }
        errors_[key] = result.error().message;
        validationFailed.emit(key, result.error().message);
        return result;
    }
    changed.emit(key, next);
    return {};
}

void UiBindingContext::edit(const std::shared_ptr<Target>& target, std::string next) {
    const auto key = target->key;
    if (updating_.contains(key)) return;
    const auto old = value(key);
    if (old == next) return;
    auto stack = history_;
    if (!stack) {
        (void)set(key, std::move(next));
        return;
    }
    auto write = [weak = weak_from_this(), key](const std::string& expected, const std::string& after) {
        auto owner = weak.lock();
        return owner && owner->value(key) == expected && owner->set(key, after).has_value();
    };
    if (!stack->execute({key, [=] { return write(old, next); }, [=] { return write(next, old); }}) &&
        target->widget && updating_.insert(key).second) {
        // A busy stack can reject a nested edit before the setter runs.
        target->property.write(*target->widget, value(key));
        updating_.erase(key);
    }
}

}  // namespace aurora
