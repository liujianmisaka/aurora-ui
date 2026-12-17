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
    if (binding.observe && (isDerived(key) || (schema_.contains(key) && !schema_.at(key).writable)))
        return std::unexpected(Error::make(ErrorCode::InvalidArgument, "read-only field: " + key));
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

std::size_t UiBindingContext::bindingCount(std::string_view key) const {
    return std::ranges::count_if(targets_, [&](const auto& t) { return t->key == key; });
}

Status UiBindingContext::derive(std::string key, std::vector<std::string> inputs, Compute compute) {
    const auto fail = [&](std::string reason) -> Status {
        return std::unexpected(Error::make(ErrorCode::InvalidArgument, key + ": " + reason));
    };
    if (!compute || key.empty() || inputs.empty() || isDerived(key) || !updating_.empty())
        return fail("invalid or duplicate derived field");
    if (schema_.contains(key) && schema_.at(key).writable) return fail("derived field must be read-only");
    for (const auto& t : targets_)
        if (t->key == key && t->property.observe) return fail("already bound for write-back");
    for (const auto& dep : inputs) {
        if (dep == key) return fail("cyclic dependency");
        if (!values_.contains(dep)) return fail("unknown dependency " + dep);
    }
    // Order the entire graph: an existing source can become a derived field.
    std::vector<std::string> order;
    std::unordered_set<std::string> done;
    while (order.size() <= derived_.size()) {
        auto size = order.size();
        auto visit = [&](const auto& name, const auto& deps) {
            if (done.contains(name)) return;
            for (auto& dep : deps)
                if ((dep == key || isDerived(dep)) && !done.contains(dep)) return;
            done.insert(name);
            order.push_back(name);
        };
        visit(key, inputs);
        for (const auto& [name, d] : derived_) visit(name, d.inputs);
        if (order.size() == size) return fail("cyclic dependency");
    }
    std::string initial;
    try {
        initial = compute(values_);
    } catch (const std::exception& e) {
        return fail(e.what());
    }
    if (auto spec = schema_.find(key); spec != schema_.end() && !spec->second.parse(initial))
        return fail("invalid computed value");
    if (auto ok = set(key, std::move(initial)); !ok) return ok;
    derived_.emplace(key, Derived{std::move(inputs), std::move(compute)});
    order_ = std::move(order);
    return {};
}

Status UiBindingContext::set(std::string key, std::string next) {
    const auto keep = weak_from_this().lock();
    if (key.empty() || isDerived(key) || !updating_.insert(key).second)
        return std::unexpected(Error::make(ErrorCode::InvalidArgument, "empty, recursive or derived key: " + key));
    std::vector<std::string> changedKeys{key};
    struct Update {
        std::unordered_set<std::string>& busy;
        const std::vector<std::string>& keys;
        ~Update() { for (auto& k : keys) busy.erase(k); }
    } update{updating_, changedKeys};

    UiBindings pending{{key, std::move(next)}}, old;
    std::vector<std::shared_ptr<Target>> targets;
    Status result;
    bool committed = false;
    try {
        if (!order_.empty()) {
            auto snapshot = values_;
            snapshot[key] = pending.at(key);
            for (auto& name : order_) {
                const auto& d = derived_.at(name);
                if (!std::ranges::any_of(d.inputs, [&](const auto& k) { return pending.contains(k); })) continue;
                if (!updating_.insert(name).second) throw std::invalid_argument("recursive dependency: " + name);
                changedKeys.push_back(name);
                auto text = d.compute(snapshot);
                if (auto spec = schema_.find(name); spec != schema_.end() && !spec->second.parse(text))
                    throw std::invalid_argument("invalid computed value: " + name);
                snapshot[name] = pending[name] = std::move(text);
            }
        }
        for (const auto& name : changedKeys)
            if (values_.contains(name)) old[name] = values_.at(name);
        for (const auto& t : targets_) if (pending.contains(t->key)) targets.push_back(t);
        for (const auto& name : changedKeys) {
            if (auto it = validators_.find(name); it != validators_.end()) {
                auto check = it->second;
                result = check(pending.at(name));
                if (!result) break;
            }
        }
        for (const auto& t : targets) {
            if (!result) break;
            if (t->widget) result = t->property.validate(*t->widget, pending.at(t->key));
        }
        if (result) {
            committed = true;
            for (const auto& name : changedKeys) {
                values_[name] = pending.at(name);
                errors_.erase(name);
            }
            for (const auto& t : targets)
                if (t->widget && (!old.contains(t->key) || old.at(t->key) != pending.at(t->key)))
                    t->property.write(*t->widget, pending.at(t->key));
        }
    } catch (const std::exception& ex) {
        result = std::unexpected(Error::make(ErrorCode::InvalidArgument, ex.what()));
    }
    if (!result) {
        if (committed) {
            for (const auto& name : changedKeys) {
                if (old.contains(name)) values_[name] = old.at(name);
                else values_.erase(name);
            }
        }
        // Even a failed computation must restore the editor which initiated the write.
        auto peers = targets_;
        for (const auto& t : peers) {
            if (!t->widget || (t->key != key && !(committed && pending.contains(t->key)))) continue;
            try {
                t->property.write(*t->widget, value(t->key));
            } catch (const std::exception& ex) {
                result.error().message += std::string(" (rollback failed: ") + ex.what() + ")";
            }
        }
        errors_[key] = result.error().message;
        validationFailed.emit(key, result.error().message);
        return result;
    }
    for (const auto& name : changedKeys)
        if (!old.contains(name) || old.at(name) != pending.at(name)) changed.emit(name, pending.at(name));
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
