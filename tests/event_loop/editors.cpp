#include <windows.h>
#include <cstdio>
import std;
import aurora;

#include "events.inc"

namespace events {

struct Site final : ui::ItemModel {
    int writes = 0;
    std::string name = "West";
    int rowCount() const override { return 1; }
    int columnCount() const override { return 1; }
    std::optional<std::string> rowKey(int row) const override {
        if (row == 0) return "ac-1";
        return {};
    }
    std::optional<std::string> data(const ui::ItemIndex& i, ui::ItemRole role) const override {
        if (i.row != 0 || i.column != 0 || (role != ui::ItemRole::Edit && role != ui::ItemRole::Display)) return {};
        return name;
    }
    bool setData(const ui::ItemIndex& i, ui::ItemRole role, std::string next) override {
        if (role != ui::ItemRole::Edit || !data(i, role)) return false;
        ++writes;
        name = std::move(next);
        notifyCellsChanged(i, i);
        return true;
    }
};

void editing(ui::Application& app, Trace& t, std::string_view mode) {
    int committed = 0, rejected = 0, validations = 0;
    auto a = std::make_shared<Site>();
    auto b = std::make_shared<Site>();
    auto proxy = std::make_shared<ui::SortFilterProxyModel>(a);
    ui::Window window(ui::WindowOptions{});
    auto& view = window.content().emplaceChild<ui::TableView>();
    view.setGeometry({0, 0, 300, 150});
    view.setModel(proxy);
    view.setEditable(true);
    auto confirm = [&] {
        ui::Dialog dialog("Confirm edit", {260, 140});
        ui::Timer close;
        close.setSingleShot(true);
        close.timeout.connect([&] {
            t.mark("confirmation", &dialog);
            t.check(!t.destroyed && dialog.isModal(), "editor alive during confirmation");
            if (mode == "table-switch") proxy->setSource(b);
            if (mode == "table-reject" || mode == "table-cancel") dialog.reject();
            else dialog.accept();
        });
        close.start(10ms);
        return dialog.exec(&window) == ui::DialogResult::Accepted;
    };
    view.setCellEditValidator([&](int r, int c, std::string_view value) {
        t.mark("validator.enter", &window, ++validations);
        t.check(r == 0 && c == 0 && proxy->rowKey(r) == "ac-1" && value == "North", "original target");
        const bool accepted = confirm();
        t.mark("validator.return", &window);
        return accepted;
    });
    view.cellEdited.connect([&](int r, int c, std::string value) {
        t.mark("committed", &window, ++committed);
        t.check(r == 0 && c == 0 && value == "North", "commit coordinates");
    });
    view.editRejected.connect([&](int, int) { t.mark("rejected", &window, ++rejected); });
    view.beginEdit(0, 0);
    auto* box = dynamic_cast<ui::TextBox*>(window.focusWidget());
    t.check(box != nullptr, "editor focus");
    if (!box) return;
    box->setText("North");
    box->destroyed.connect([&] { ++t.destroyed; t.mark("editor.destroy", &window); });
    if (mode == "table-cancel") {
        ui::Signal<void()> cancel;
        cancel.connect([&] {
            view.cancelEdit();
            t.check(!confirm(), "cancelled");
        });
        cancel.emit();
    } else if (mode == "table-direct") {
        view.commitEdit();
    } else {
        window.dispatchKeyPress(ui::Key::Enter);
    }
    t.mark("edit.return", &window, a->writes);
    t.check(!t.destroyed, "editor lives through callback");
    const bool accepted = mode == "table-accept" || mode == "table-direct";
    t.check(a->writes == (accepted ? 1 : 0) && b->writes == 0 && b->name == "West", "only original source written");
    t.check(a->name == (accepted ? "North" : "West"), "original value");
    t.check(validations == (mode != "table-cancel" ? 1 : 0) && committed == a->writes &&
            rejected == (mode == "table-reject" ? 1 : 0), "edit signal counts");
    (void)app.processEvents();
    t.check(t.destroyed == 1 && view.children().empty(), "editor released once");
}

void relatedEditors(ui::Application& app, Trace& t, std::string_view mode) {
    int changes = 0;
    ui::Window window(ui::WindowOptions{});
    auto& tree = window.content().emplaceChild<ui::TreeView>();
    tree.setGeometry({0, 0, 320, 180});
    tree.root().setExpanded(true);
    auto& node = tree.root().addChild("Original");
    tree.refresh();
    tree.setEditable(true);
    auto& grid = window.content().emplaceChild<ui::PropertyGrid>();
    grid.setGeometry({0, 190, 320, 160});
    grid.setProperties({{"", "Site", "Original", "id"}});
    auto& view = window.content().emplaceChild<ui::TableView>();
    view.setGeometry({330, 0, 240, 150});
    auto site = std::make_shared<Site>();
    view.setModel(site);
    view.setEditable(true);
    const bool stale = mode.starts_with("stale-");
    auto changed = [&] {
        t.mark("changed.enter", &window, ++changes);
        if (!stale) {
            ui::Dialog dialog("Edited", {260, 140});
            ui::Timer close;
            close.setSingleShot(true);
            close.timeout.connect([&] {
                t.mark("changed.modal", &dialog);
                t.check(!t.destroyed, "active editor retired in nested modal");
                dialog.accept();
            });
            close.start(10ms);
            t.check(dialog.exec(&window) == ui::DialogResult::Accepted, "editor confirmation");
        }
        t.mark("changed.return", &window);
    };
    tree.nodeRenamed.connect([&](ui::TreeNode* item, const std::string& text) {
        t.check(item == &node && text == "Changed", "tree signal");
        changed();
    });
    grid.valueChanged.connect([&](const std::string& id, const std::string& value) {
        t.check(id == "id" && value == "Changed", "property signal");
        changed();
    });
    view.cellEdited.connect([&](int, int, std::string) { changed(); });
    auto begin = [&] {
        if (mode.ends_with("tree")) tree.beginEdit(&node);
        else if (mode.ends_with("property")) grid.beginEdit(0);
        else view.beginEdit(0, 0);
        auto* editor = dynamic_cast<ui::TextBox*>(window.focusWidget());
        t.check(editor != nullptr, "editor opened");
        return editor;
    };
    auto* old = stale ? begin() : nullptr;
    auto* editor = begin();
    if (!editor) return;
    editor->destroyed.connect([&] { ++t.destroyed; t.mark("editor.destroy", &window); });
    editor->setText("Changed");
    if (old) {
        t.mark("old.submit", &window);
        old->submitted.emit();
        t.check(!changes && !site->writes && window.focusWidget() == editor, "stale submission committed replacement");
        if (changes) return;
    }
    if (mode == "direct-tree") tree.commitEdit();
    else if (mode == "direct-property") grid.commitEdit();
    else window.dispatchKeyPress(ui::Key::Enter);
    t.mark("key.return", &window, changes);
    t.check(changes == 1 && !t.destroyed, "one commit before retirement");
    if (mode.ends_with("tree")) t.check(node.text() == "Changed", "tree value");
    else if (mode.ends_with("property")) t.check(grid.value("id") == "Changed", "property value");
    else t.check(site->writes == 1 && site->name == "Changed", "table value");
    (void)app.processEvents();
    t.check(t.destroyed == 1 && tree.children().empty() && grid.children().empty() &&
            view.children().empty() && !window.focusWidget(), "editor cleanup");
}

}  // namespace events
