// Application commands and reversible operations, usable without a window.
export module aurora.core:commands;

import std;
import :core;

export namespace aurora {

struct UndoStep {
    std::string label;
    std::function<bool()> apply;
    std::function<bool()> revert;
};

class UndoStack {
public:
    explicit UndoStack(std::size_t limit = 256) : limit_(std::max<std::size_t>(1, limit)) {}
    bool execute(UndoStep step);
    bool undo();
    bool redo();
    void clear();
    [[nodiscard]] bool canUndo() const noexcept { return cursor_ != 0 && !busy_; }
    [[nodiscard]] bool canRedo() const noexcept { return cursor_ < steps_.size() && !busy_; }
    [[nodiscard]] std::string undoLabel() const;
    [[nodiscard]] std::string redoLabel() const;
    Signal<void()> changed;
private:
    std::vector<UndoStep> steps_;
    std::size_t limit_;
    std::size_t cursor_ = 0;
    bool busy_ = false;
};

// The first target defining a command owns both enablement and execution.
class CommandTarget {
public:
    using Callback = std::function<bool()>;
    CommandTarget() = default;
    CommandTarget(const CommandTarget&) = delete;
    CommandTarget& operator=(const CommandTarget&) = delete;
    bool add(std::string id, Callback execute, Callback enabled = {});
    bool remove(std::string_view id);
    void setHistory(std::shared_ptr<UndoStack> history);
    [[nodiscard]] bool contains(std::string_view id) const;
    [[nodiscard]] bool canExecute(std::string_view id) const;
    bool execute(std::string_view id);
    void invalidate() { changed.emit(); }
    Signal<void()> changed;
private:
    struct Action { Callback execute, enabled; };
    std::map<std::string, Action, std::less<>> actions_;
    std::shared_ptr<UndoStack> history_;
    ScopedConnection history_change_;
};

class CommandRouter {
public:
    CommandRouter() = default;
    CommandRouter(const CommandRouter&) = delete;
    CommandRouter& operator=(const CommandRouter&) = delete;
    void setApplication(std::shared_ptr<CommandTarget> app);
    void setActive(std::shared_ptr<CommandTarget> document,
                   std::shared_ptr<CommandTarget> view = {});
    void setShortcut(Key key, Modifier modifiers, std::string id);
    bool dispatch(Key key, Modifier modifiers);
    [[nodiscard]] bool canExecute(std::string_view id) const;
    bool execute(std::string_view id);
    Signal<void()> changed;
private:
    void observe();
    std::shared_ptr<CommandTarget> resolve(std::string_view id) const;
    std::array<std::shared_ptr<CommandTarget>, 3> targets_;
    std::array<ScopedConnection, 3> connections_;
    std::map<std::pair<Key, Modifier>, std::string> shortcuts_;
};

}  // namespace aurora
