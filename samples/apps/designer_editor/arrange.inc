// Reuse the canvas transaction so a rejected batch has no partial effects.
auto distribute = [&](bool horizontal) {
    auto paths = canvas.selections();
    if (!canvas.fixedSelection() || paths.size() < 3) {
        status.setText("Ctrl-click at least three siblings in an absolute layout");
        return false;
    }
    auto coord = [&](const NodePath &p) {
        auto r = canvas.surface().at(p).local;
        return horizontal ? r.x : r.y;
    };
    auto extent = [&](const NodePath &p) {
        auto r = canvas.surface().at(p).local;
        return horizontal ? r.width : r.height;
    };
    std::ranges::stable_sort(paths, {}, coord);
    float gap = coord(paths.back()) + extent(paths.back()) - coord(paths.front());
    for (auto &p : paths)
        gap -= extent(p);
    if (gap < 0) {
        status.setText("Not enough room. Move the outer items apart.");
        return false;
    }
    gap /= static_cast<float>(paths.size() - 1);
    return canvas.edit(
        canvas.selection(),
        [&](auto &draft) -> ui::Status {
            float target = coord(paths.front());
            for (size_t i = 1; i + 1 < paths.size(); ++i) {
                target += gap + extent(paths[i - 1]);
                if (auto ok =
                        draft.setAttribute(paths[i], horizontal ? "x" : "y", std::format("{:.3f}", target));
                    !ok)
                    return ok;
            }
            return {};
        },
        true);
};
struct FocusItem {
    NodePath path;
    std::string title;
    int order;
};
struct Reference {
    File file;
    NodePath path;
    std::string title, key, command;
};
auto focusList = [&] {
    std::vector<FocusItem> focus;
    auto scan = [&](auto &&self, const ui::UiNode &n, NodePath path) -> void {
        static const std::set<std::string> inputs{
            "textbox", "textarea",     "combobox",       "listbox",          "checkbox",  "radiobutton",
            "button",  "slider",       "datepicker",     "daterangepicker",  "tableview", "treeview",
            "tabview", "propertygrid", "richtexteditor", "colorpickerbutton"};
        if (!path.empty() && (n.has("tabIndex") || inputs.contains(n.type))) {
            auto idx = n.attribute("tabIndex");
            int order = INT_MAX;
            if (!idx.empty())
                std::from_chars(idx.data(), idx.data() + idx.size(), order);
            focus.push_back({path, n.attribute("name", n.attribute("text", n.type)) + "  ·  " + n.type, order});
        }
        for (int i = 0; i < static_cast<int>(n.children.size()); ++i) {
            path.push_back(i);
            self(self, n.children[i], path);
            path.pop_back();
        }
    };
    scan(scan, designer.resource().root(), {});
    std::ranges::stable_sort(focus, {}, &FocusItem::order);
    return focus;
};
auto applyTabOrder = [&](const std::vector<FocusItem> &focus) {
    return canvas.edit(canvas.selection(), [&](auto &draft) -> ui::Status {
        int order = 0;
        for (auto &item : focus)
            if (auto ok = draft.setAttribute(item.path, "tabIndex", std::to_string(++order)); !ok)
                return ok;
        return {};
    });
};
auto commandReferences = [&] {
    std::vector<Reference> refs;
    auto scan = [&](const File &file, const ui::UiNode &node) {
        auto walk = [&](auto &&self, const ui::UiNode &n, NodePath path) -> void {
            auto schema = registry->attributes(n.type);
            for (const auto &[key, value] : n.attributes) {
                auto add = [&](const std::string &cmd) {
                    if (!cmd.empty())
                        refs.push_back(
                            {file, path,
                             text(file.filename()) + " / " + n.attribute("name", n.type) + " / " + key, key,
                             cmd});
                };
                if (schema.contains(key) && schema.at(key) == Kind::Command)
                    add(value);
                if (key == "actions" || key == "menus")
                    if (auto rows = ui::parseUiRows(key, value))
                        for (auto &r : *rows)
                            add(r.at(key == "menus" ? 2 : 1));
            }
            for (int i = 0; i < static_cast<int>(n.children.size()); ++i) {
                path.push_back(i);
                self(self, n.children[i], path);
                path.pop_back();
            }
        };
        walk(walk, node, {});
    };
    scan(files.tab().path, designer.resource().root());
    if (!activeProject.root.empty()) {
        auto others = activeProject.fixedForms();
        for (auto &name : activeProject.entries)
            if (name.starts_with("forms/"))
                others.push_back(activeProject.root / name);
        for (auto &f : others) {
            if (sameFile(f, files.tab().path))
                continue;
            auto i = files.find(f);
            if (i >= 0)
                scan(f, files.at(i).resource().root());
            else if (auto parsed = ui::UiResource::load(f))
                scan(f, parsed->root());
        }
    }
    std::ranges::sort(refs, {}, &Reference::command);
    return refs;
};
arrangeButton.clicked.connect([&] {
    try {
        ui::Dialog panel("Arrange · focus order · command references", {766, 520});
        auto box = std::make_unique<ui::Panel>();
        auto &focusBox = box->emplaceChild<ui::ListBox>();
        auto &references = box->emplaceChild<ui::ListBox>();
        auto &search = box->emplaceChild<ui::TextBox>();
        auto &label = box->emplaceChild<ui::Label>("Tab order · move then Apply");
        label.setGeometry({0, 54, 290, 32});
        focusBox.setGeometry({0, 92, 276, 266});
        search.setPlaceholder("Filter commands and references");
        search.setGeometry({290, 54, 426, 32});
        references.setGeometry({290, 92, 426, 266});
        auto focus = focusList();
        auto rebuild = [&](int idx) {
            focusBox.clearItems();
            int order = 0;
            for (auto &item : focus)
                focusBox.addItem(std::to_string(++order) + "   " + item.title);
            if (!focus.empty())
                focusBox.setCurrentIndex(idx);
        };
        rebuild(0);
        auto swap = [&](int offset) {
            int a = focusBox.currentIndex(), b = a + offset;
            if (a < 0 || b < 0 || b >= static_cast<int>(focus.size()))
                return;
            std::swap(focus[a], focus[b]);
            rebuild(b);
        };
        auto refs = commandReferences();
        std::vector<Reference> visible;
        auto filter = [&] {
            references.clearItems();
            visible.clear();
            for (auto &r : refs) {
                auto line = r.command + "   ·   " + r.title;
                if (matches(line, search.text())) {
                    references.addItem(line);
                    visible.push_back(r);
                }
            }
            if (!visible.empty())
                references.setCurrentIndex(0);
        };
        filter();
        search.textChanged.connect(filter);
        auto selectedRef = [&]() -> Reference * {
            int i = references.currentIndex();
            return i >= 0 && i < static_cast<int>(visible.size()) ? &visible[i] : nullptr;
        };
        auto control = [&](std::string caption, float x, float y, float w, auto click) {
            auto &b = box->emplaceChild<ui::Button>(caption);
            b.setGeometry({x, y, w, 34});
            b.clicked.connect(click);
        };
        control("Space horizontally", 0, 4, 190, [&] {
            distribute(true);
            panel.accept();
        });
        control("Space vertically", 198, 4, 180, [&] {
            distribute(false);
            panel.accept();
        });
        control(canvas.snapEnabled ? "Snap: on" : "Snap: off", 386, 4, 118, [&] {
            canvas.snapEnabled = !canvas.snapEnabled;
            panel.accept();
        });
        control("Match size", 512, 4, 134, [&] {
            if (canvas.fixedSelection() && canvas.selections().size() > 1) {
                auto r = canvas.surface().at(canvas.selection()).local;
                canvas.edit(
                    canvas.selection(),
                    [&](auto &draft) -> ui::Status {
                        for (auto &p : canvas.selections())
                            if (auto ok = draft.resizeNode(p, r.width, r.height); !ok)
                                return ok;
                        return {};
                    },
                    true);
            } else
                status.setText("Select at least two siblings in an absolute layout");
            panel.accept();
        });
        control("Up", 0, 370, 74, [&] { swap(-1); });
        control("Down", 82, 370, 78, [&] { swap(1); });
        control("Apply", 168, 370, 108, [&] {
            applyTabOrder(focus);
            panel.accept();
        });
        control("Go to source", 290, 370, 146, [&] {
            if (auto *r = selectedRef()) {
                if (!r->file.empty())
                    openTab(r->file);
                if ((r->file.empty() || sameFile(files.tab().path, r->file)) && designer.nodeAt(r->path)) {
                    canvas.selectPath(r->path);
                    property_filter.setText(r->key);
                }
                panel.accept();
            }
        });
        control("Use for selected event", 444, 370, 252, [&] {
            if (auto *r = selectedRef()) {
                auto attrs = registry->attributes(designer.nodeAt(canvas.selection())->type);
                auto k = key_edit.text();
                if (attrs.contains(k) && attrs.at(k) == Kind::Command)
                    submit(k, r->command);
                else
                    status.setText("Select an event property first");
                panel.accept();
            }
        });
        panel.setBodyWidget(std::move(box));
        panel.addButton("Close", ui::DialogResult::Rejected);
        (void)panel.exec(&window);
    } catch (const std::exception &e) {
        status.setText(e.what());
    }
});
