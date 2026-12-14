auto runHost = [&](bool live) {
    try {
        HostPreview process;
        process.start(host, current_text(), bindings, live);
        process.finish(window, live, probe.empty() ? std::chrono::seconds(12) : std::chrono::seconds(3));
        auto image = aurora::Image::loadFromFile(process.dir / "preview.png");
        if (!image) throw std::runtime_error("No preview image");
        if (!probe.empty()) {
            std::filesystem::create_directories(probe);
            for (auto file : {"preview.png", "geometry.txt", "events.txt"})
                std::filesystem::copy_file(process.dir / file, probe / file,
                                           std::filesystem::copy_options::overwrite_existing);
        } else if (!live) {
            auto size = canvas.formDimensions();
            float scale = std::min({1.f, 900.f / size.width, 600.f / size.height});
            aurora::Dialog result("External preview", {size.width * scale + 32, size.height * scale + 84});
            auto view = std::make_unique<aurora::ImageView>();
            view->setImage(std::move(*image));
            result.setBodyWidget(std::move(view));
            result.addButton("Close", aurora::DialogResult::Accepted);
            (void)result.exec(&window);
        }
        std::ifstream events(process.dir / "events.txt");
        std::string last, line;
        while (std::getline(events, line))
            last = line;
        status.setText(last.empty() ? "External preview closed" : "Preview event " + last);
        return true;
    } catch (const std::exception& e) {
        status.setText(std::string(e.what()) + " · metadata preview retained");
        return false;
    }
};
if (!probe.empty()) {
    const auto before = current_text();
    if (!canvas.edit({}, [](auto& model) { return model.setAttribute({}, "name", "draftSnapshot"); })) return 93;
    const auto unsaved = current_text();
    const bool ok = runHost(false);
    std::fprintf(stderr, "%s\n", status.text().c_str());
    if (unsaved != current_text()) return 92;
    undo.clicked.emit();
    if (before != current_text()) return 94;
    return ok ? 0 : 91;
}

browse.clicked.connect([&] {
    if (canvas.isRunMode()) {
        status.setText("Return to design mode first");
        return;
    }
    namespace ui = aurora;
    ui::Dialog tools("Control library", {650, 510});
    auto body = std::make_unique<ui::Panel>();
    auto& search = body->emplaceChild<ui::TextBox>();
    search.setPlaceholder("Search type, title or category");
    search.setGeometry({0, 0, 360, 32});
    auto& category = body->emplaceChild<ui::ComboBox>();
    category.setGeometry({370, 0, 236, 32});
    auto& items = body->emplaceChild<ui::ListBox>();
    items.setGeometry({0, 42, 606, 266});
    auto& details = body->emplaceChild<ui::Label>("");
    details.setGeometry({0, 311, 608, 42});
    std::set<std::string> groups;
    auto groupOf = [&](const std::string& name) {
        if (auto* meta = registry->describe(name); meta && !meta->category.empty()) return meta->category;
        if (registry->isProxy(name)) return std::string("External");
        if (registry->isContainer(name)) return std::string("Layout");
        return std::string("Standard");
    };

    for (const auto& type : registry->nodeTypes())
        groups.insert(groupOf(type));
    category.addItem("All groups");
    for (const auto& group : groups)
        category.addItem(group);
    category.setCurrentIndex(0);
    auto filterTypes = [&] {
        items.clearItems();
        for (const auto& group : groups) {
            if (category.currentIndex() > 0 && category.currentText() != group) continue;
            for (const auto& type : registry->nodeTypes()) {
                if (groupOf(type) != group) continue;
                const auto* meta = registry->describe(type);
                auto text = group + "   /   " + (meta ? meta->title + "  (" + type + ")" : type);
                if (matches(text, search.text())) items.addChoice(type, text);
            }
        }
        items.setCurrentIndex(items.count() ? 0 : -1);
    };
    items.currentChanged.connect([&](int) {
        const auto* meta = registry->describe(items.currentValue());
        details.setText(meta ? meta->description + "   ·   metadata preview" : items.currentValue());
    });
    search.textChanged.connect(filterTypes);
    category.currentChanged.connect([&](int) { filterTypes(); });
    filterTypes();
    enum class Action { Place, Refresh, Source, Static, Live };
    Action action = Action::Place;
    int slot = 0;
    auto choose = [&](std::string label, Action choice, bool enabled) {
        auto& b = body->emplaceChild<ui::Button>(label);
        b.setGeometry({slot++ * 154.f, 362, 144, 34});
        b.setEnabled(enabled);
        b.clicked.connect([&, choice] {
            action = choice;
            tools.accept();
        });
    };
    choose("Refresh", Action::Refresh, !schemas.empty());
    choose("Source", Action::Source, !sources.empty());
    choose("Render", Action::Static, !host.empty());
    choose("Live preview", Action::Live, !host.empty());
    tools.setBodyWidget(std::move(body));
    tools.addButton("Select", ui::DialogResult::Accepted);
    tools.addButton("Cancel", ui::DialogResult::Rejected);
    if (tools.exec(&window) != ui::DialogResult::Accepted) return;
    const auto selectedType = items.currentValue();
    if (action == Action::Refresh) {
        auto next = aurora::desktopRegistry();
        if (auto ok = next.discoverSchemas(schemas); !ok) {
            status.setText(ok.error().message);
            return;
        }
        *registry = std::move(next);
        catalog.clearItems();
        for (const auto& type : registry->nodeTypes())
            catalog.addItem(type);
        catalog.setCurrentIndex(0);
        canvas.refresh();
        diagnose();
        rebuildTree();
        refreshProperties();
        status.setText("Control metadata refreshed");
    } else if (action == Action::Source) {
        if (registry->describe(selectedType))
            openTab(sources / (selectedType + ".aurora.ui"));
        else
            status.setText("Select a control with a source form");
    } else if (action == Action::Static || action == Action::Live) {
        runHost(action == Action::Live);
    } else if (!selectedType.empty()) {
        catalog.setCurrentIndex(catalog.indexOfValue(selectedType));
        status.setText("Click or drag Place to add " + selectedType);
    }
});
