export module manager.workspace;
import std;
import aurora.core;
import aurora.ui;
import device.app;
export import manager.domain;
import manager.directory;

export namespace manager {
namespace ui = aurora;
using Row = ui::UiBindings;
template <class T> T& child(ui::Widget& root, std::string_view name) {
    auto* control = dynamic_cast<T*>(root.findByName(name));
    if (!control)
        throw std::runtime_error("Missing or mistyped control: " + string(name));
    return *control;
}
class MainWindow final : public ui::Window {
  public:
    using ui::Window::Window;
    std::function<void()> beforeClose;

  protected:
    void closeEvent(ui::CloseEvent& event) override {
        if (beforeClose)
            beforeClose();
        ui::Window::closeEvent(event);
    }
};
class Workspace {
    friend int exercise(Workspace&, bool, const fs::path&);
    Store store;
    bool transient;
    bool savedCatalog = false;
    Catalog catalog;
    Settings prefs;
    std::map<string, ui::UiResource> forms;
    ui::UiRegistry registry;
    std::shared_ptr<Directory> model = std::make_shared<Directory>();
    std::shared_ptr<ui::UiBindingContext> fields;
    std::shared_ptr<ui::CommandTarget> commands = std::make_shared<ui::CommandTarget>();
    std::shared_ptr<ui::CommandRouter> router = std::make_shared<ui::CommandRouter>();
    MainWindow window;
    ui::Timer clock;
    string group, selected, history;
    bool syncing = false;
    unsigned tick = 0;
    std::uint64_t revision = 0;
    std::map<string, std::uint64_t, std::less<>> versions;
    ui::ScopedConnection selectionLink;
    std::optional<std::uint64_t> version(std::string_view key) const;
    template <class T> T& get(std::string_view id) { return child<T>(window.content(), id); }
    ui::TreeView& nav() { return get<ui::TreeView>("navigation"); }
    ui::TableView& table() { return get<ui::TableView>("devices"); }
    void set(string key, string value) { fields->set(key, value).value(); }
    void message(const string&);
    void connect();
    void refresh(bool rebuild = false);
    void details();
    void configureTimer();
    void resetFilters();
    void commit(Catalog next, string focus, string scope, bool keepFilters = false);
    void dialog(string name, bool create);
    void remove(bool removeGroup);
    void restore();
    void saveLayout();

  public:
    Workspace(Store storage, bool ephemeral);
    void show();
    friend bool verifyRestart(Workspace&);
};
bool verifyRestart(Workspace&);
int exercise(Workspace&, bool save, const fs::path& screenshot);
} // namespace manager
