module aurora.core;

import std;

namespace aurora {
namespace {

struct Transaction {
    bool& busy;
    explicit Transaction(bool& state) : busy(state) { busy = true; }
    ~Transaction() { busy = false; }
};

Modifier shortcutModifiers(Modifier flags) {
    return flags & (Modifier::Shift | Modifier::Alt | Modifier::Control | Modifier::Super);
}

}  // namespace

bool UndoStack::execute(UndoStep step) {
    if (busy_ || !step.apply || !step.revert) return false;
    {
        Transaction lock(busy_);
        if (steps_.size() == steps_.capacity() && cursor_ == steps_.size())
            steps_.reserve(steps_.size() * 2 + 1);
        if (!step.apply()) return false;
        steps_.resize(cursor_);
        steps_.push_back(std::move(step));
        if (steps_.size() > limit_) steps_.erase(steps_.begin());
        cursor_ = steps_.size();
    }
    changed.emit();
    return true;
}

bool UndoStack::undo() {
    if (!canUndo()) return false;
    {
        Transaction lock(busy_);
        if (!steps_[cursor_ - 1].revert()) return false;
        --cursor_;
    }
    changed.emit();
    return true;
}

bool UndoStack::redo() {
    if (!canRedo()) return false;
    {
        Transaction lock(busy_);
        if (!steps_[cursor_].apply()) return false;
        ++cursor_;
    }
    changed.emit();
    return true;
}

void UndoStack::clear() {
    if (busy_ || steps_.empty()) return;
    steps_.clear();
    cursor_ = 0;
    changed.emit();
}

std::string UndoStack::undoLabel() const {
    return canUndo() ? steps_[cursor_ - 1].label : std::string{};
}

std::string UndoStack::redoLabel() const {
    return canRedo() ? steps_[cursor_].label : std::string{};
}

bool CommandTarget::add(std::string id, Callback execute, Callback enabled) {
    if (id.empty() || !execute || contains(id)) return false;
    actions_.emplace(std::move(id), Action{std::move(execute), std::move(enabled)});
    invalidate();
    return true;
}

bool CommandTarget::remove(std::string_view id) {
    auto it = actions_.find(id);
    if (it == actions_.end()) return false;
    actions_.erase(it);
    invalidate();
    return true;
}

void CommandTarget::setHistory(std::shared_ptr<UndoStack> history) {
    history_change_.disconnect();
    history_ = std::move(history);
    if (history_) history_change_ = history_->changed.connect([this] { invalidate(); });
    invalidate();
}

bool CommandTarget::contains(std::string_view id) const {
    return actions_.contains(id) || (history_ && (id == "undo" || id == "redo"));
}

bool CommandTarget::canExecute(std::string_view id) const {
    if (auto it = actions_.find(id); it != actions_.end()) {
        auto check = it->second.enabled;
        return !check || check();
    }
    return history_ && ((id == "undo" && history_->canUndo()) || (id == "redo" && history_->canRedo()));
}

bool CommandTarget::execute(std::string_view id) {
    if (auto it = actions_.find(id); it != actions_.end()) {
        // The action may unregister itself or replace the active document.
        const auto action = it->second;
        if (action.enabled && !action.enabled()) return false;
        const bool ok = action.execute();
        invalidate();
        return ok;
    }
    auto history = history_;
    if (!history) return false;
    if (id == "undo") return history->undo();
    if (id == "redo") return history->redo();
    return false;
}

void CommandRouter::setApplication(std::shared_ptr<CommandTarget> app) {
    targets_[2] = std::move(app);
    observe();
}

void CommandRouter::setActive(std::shared_ptr<CommandTarget> document,
                              std::shared_ptr<CommandTarget> view) {
    targets_[0] = std::move(view);
    targets_[1] = std::move(document);
    observe();
}

void CommandRouter::observe() {
    for (std::size_t i = 0; i < targets_.size(); ++i) {
        connections_[i].disconnect();
        if (targets_[i]) connections_[i] = targets_[i]->changed.connect([this] { changed.emit(); });
    }
    changed.emit();
}

std::shared_ptr<CommandTarget> CommandRouter::resolve(std::string_view id) const {
    for (const auto& target : targets_)
        if (target && target->contains(id)) return target;
    return {};
}

bool CommandRouter::canExecute(std::string_view id) const {
    auto target = resolve(id);
    return target && target->canExecute(id);
}

bool CommandRouter::execute(std::string_view id) {
    auto target = resolve(id);
    return target && target->execute(id);
}

void CommandRouter::setShortcut(Key key, Modifier modifiers, std::string id) {
    const auto chord = std::pair{key, shortcutModifiers(modifiers)};
    if (id.empty()) shortcuts_.erase(chord);
    else shortcuts_[chord] = std::move(id);
}

bool CommandRouter::dispatch(Key key, Modifier modifiers) {
    auto it = shortcuts_.find({key, shortcutModifiers(modifiers)});
    if (it == shortcuts_.end()) return false;
    const std::string id = it->second;
    return execute(id);
}

}  // namespace aurora
