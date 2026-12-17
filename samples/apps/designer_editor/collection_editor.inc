// Rows stay in a local draft until the entire form has passed validation.
bool editCollection(aurora::Window& owner, std::string key, aurora::UiRows& rows, const std::set<std::string>& commands,
                    const std::function<aurora::Status(const aurora::UiRows&)>& commit) {
    namespace ui = aurora;
    auto names = ui::uiCollectionFields(key);
    ui::Dialog dialog("Edit " + key, {690, 444});
    auto body = std::make_unique<ui::Panel>();
    auto& list = body->emplaceChild<ui::ListBox>();
    list.setGeometry({0, 0, 260, 262});
    auto& error = body->emplaceChild<ui::Label>("");
    error.setGeometry({0, 317, 650, 34});
    std::vector<ui::TextBox*> boxes;
    ui::ComboBox* ids = nullptr;
    for (size_t i = 0; i < names.size(); ++i) {
        float y = static_cast<float>(i) * 43;
        auto& label = body->emplaceChild<ui::Label>(names[i]);
        label.setGeometry({278, y, 88, 32});
        auto& box = body->emplaceChild<ui::TextBox>();
        box.setName(names[i]);
        box.setGeometry({368, y, 280, 32});
        if (names[i] == "Command") {
            ids = &body->emplaceChild<ui::ComboBox>();
            ids->setGeometry({368, 264, 280, 32});
            ids->setPlaceholder("Reuse command...");
            for (auto& cmd : commands)
                ids->addItem(cmd);
            ids->currentChanged.connect([ids, &box](int index) {
                if (index >= 0) box.setText(ids->currentText());
            });
        }
        if (names[i] == "Path") box.setPlaceholder("Workshop/PLC");
        if (names[i] == "Align") box.setPlaceholder("left / center / right");
        if (names[i] == "Label") box.setPlaceholder("Text or - for separator");
        if (names[i] == "Shortcut") box.setPlaceholder("Ctrl+S / F2 / Delete");
        boxes.push_back(&box);
    }
    int selected = -1;
    auto store = [&] {
        if (selected < 0) return;
        for (size_t i = 0; i < boxes.size(); ++i)
            rows[selected][i] = boxes[i]->text();
    };
    auto select = [&](int i) {
        selected = i;
        for (size_t j = 0; j < boxes.size(); ++j) {
            boxes[j]->setEnabled(i >= 0);
            boxes[j]->setText(i < 0 ? "" : rows[i][j]);
        }
        if (ids) ids->setEnabled(i >= 0);
    };
    bool syncing = false;
    auto show = [&](int index) {
        syncing = true;
        list.clearItems();
        for (auto& row : rows)
            list.addItem(row.size()==1 ? row[0] : row[0] + "   " + row[1]);
        list.setCurrentIndex(index);
        select(index);
        syncing = false;
    };
    list.currentChanged.connect([&](int i) {
        if (!syncing) {
            store();
            select(i);
        }
    });
    auto button = [&](int i, std::string label, std::function<void()> click) {
        auto& b = body->emplaceChild<ui::Button>(label);
        b.setGeometry({90.0f * i, 274, 84, 32});
        b.clicked.connect(std::move(click));
    };
    auto add = [&] {
        store();
        rows.emplace_back(names.size());
        if (key == "columnsSpec") rows.back() = {"", "", "120", "left", "false", "true"};
        show(static_cast<int>(rows.size()) - 1);
        boxes.front()->setFocus();
    };
    button(0, "Add", add);
    button(1, "Delete", [&] {
        if (selected < 0) return;
        rows.erase(rows.begin() + selected);
        show(std::min(selected, static_cast<int>(rows.size()) - 1));
    });
    auto move = [&](int delta) {
        int next = selected + delta;
        if (selected < 0 || next < 0 || !std::cmp_less(next, rows.size())) return;
        store();
        std::swap(rows[selected], rows[next]);
        show(next);
    };
    button(2, "Up", [&] { move(-1); });
    button(3, "Down", [&] { move(1); });
    dialog.setBodyWidget(std::move(body));
    dialog.addActionButton("Save").clicked.connect([&] {
        store();
        if (auto ok = commit(rows); !ok)
            error.setText(ok.error().message);
        else
            dialog.accept();
    });
    dialog.addButton("Cancel", ui::DialogResult::Rejected);
    if (rows.empty())
        add();
    else
        show(0);
    return dialog.exec(&owner) == ui::DialogResult::Accepted;
}
