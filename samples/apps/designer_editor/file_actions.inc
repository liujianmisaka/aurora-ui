auto parseBindings = [&] {
    auto& tab = files.tab();
    tab.examples = bindings_edit.text();
    bindings = previewData(tab.path);
    for (auto part : tab.examples | std::views::split(';')) {
        std::string_view pair(part.begin(), part.end());
        auto eq = pair.find('=');
        if (eq != std::string::npos && eq > 0)
            bindings[std::string(pair.substr(0, eq))] = pair.substr(eq + 1);
    }
    canvas.setBindings(bindings);
    diagnose();
    refreshProperties();
};
bindings_edit.textChanged.connect([&] {
    if (!switching)
        parseBindings();
});
auto showTab = [&] {
    moving.reset();
    canvas.leaveRunMode();
    run_toggle.setText("Run View");
    outline.setEnabled(true);
    zoom.setEnabled(true);
    switching = true;
    bindings_edit.setText(files.tab().examples);
    switching = false;
    canvas.clearSelection();
    object_filter.setText("");
    property_filter.setText("");
    simulation.setCurrentIndex(0);
    canvas.simulate({});
    parseBindings();
    collapsed.clear();
    rebuildTree();
    canvas.selectPath(files.tab().selected);
    updateTitle();
    if (canvas.surface().error.empty())
        status.setText(files.tab().title);
};
auto switchTab = [&](int i) {
    if (i < 0 || i == files.current || i >= static_cast<int>(files.tabs.size()))
        return;
    files.activate(i, canvas);
    showTab();
};
documents_combo.currentChanged.connect([&](int index) {
    if (!switching)
        switchTab(index);
});
auto openTab = [&](File file, bool reloadExisting = false) {
    try {
        auto owner = files.find(file);
        if (!reloadExisting && owner >= 0) {
            switchTab(owner);
            return;
        }
        auto bytes = diskBytes(file);
        if (!file.empty() && !bytes)
            throw std::runtime_error("File missing. Draft kept.");
        auto loaded = aurora::UiResource::parse(bytes.value_or("panel name=root width=640 height=420\n"));
        if (!loaded) {
            for (const auto& diag : registry->diagnostics(*bytes))
                if (diag.severity == "error")
                    throw std::runtime_error(std::format("{}:{} {}", file.string(), diag.line, diag.message));
            throw std::runtime_error(loaded.error().message);
        }
        aurora::UiDesigner model(std::move(*loaded), registry);
        auto title =
            file.empty() ? "Untitled " + std::to_string(files.tabs.size() + 1) : file.filename().string();
        FormTab tab(file, title, std::move(bytes), model);
        if (reloadExisting) {
            designer = std::move(model);
            canvas.history = {};
            files.tab() = std::move(tab);
            showTab();
        } else {
            tab.parked.emplace(std::move(model));
            files.tabs.push_back(std::move(tab));
            switchTab(static_cast<int>(files.tabs.size()) - 1);
        }
    } catch (const std::exception& ex) {
        status.setText(ex.what());
    }
};
new_document.clicked.connect([&] { openTab({}); });
open_document.clicked.connect([&] {
    auto chosen = aurora::FileDialog::open(&window, {.title = "Open UI resource",
                                                     .filters = {{"Aurora UI", "*.aurora.ui"}},
                                                     .default_extension = "aurora.ui"});
    if (chosen)
        openTab(*chosen);
});
auto confirm = [&](const std::string& msg) {
    return aurora::MessageDialog::show(&window, "Aurora UI Designer", msg,
                                       aurora::MessageBoxButtons::OkCancel) == aurora::DialogResult::Accepted;
};
reload.clicked.connect([&] {
    if (files.tab().path.empty()) {
        status.setText("Save this form first");
        return;
    }
    if (files.tab().dirty(designer) && !confirm("Discard draft and reload from disk?"))
        return;
    openTab(files.tab().path, true);
});
files.choose = [&](int i) -> std::optional<File> {
    auto chosen = aurora::FileDialog::save(&window, {.title = "Save " + files.tabs[i].title + " as",
                                                     .filters = {{"Aurora UI", "*.aurora.ui"}},
                                                     .default_extension = "aurora.ui"});
    if (!chosen)
        return {};
    return File(*chosen);
};
files.confirmOverwrite = [&](const File& path) {
    aurora::Dialog dialog("File changed", {480, 220});
    auto body = std::make_unique<aurora::Label>(
        path.string() + " changed or already exists. Keep both versions to use Save As or Reload.");
    body->setWrap(true);
    dialog.setBodyWidget(std::move(body));
    // Dialog caches its first accepted button at insertion time. Enter and window close
    // must both preserve the draft. Only an explicit click may authorize replacement.
    bool replace = false;
    dialog.addButton("Keep both", aurora::DialogResult::Accepted);
    auto& overwrite = dialog.addButton("Overwrite", aurora::DialogResult::Rejected);
    overwrite.setVariant(aurora::ButtonVariant::Danger);
    overwrite.clicked.connect([&replace] { replace = true; });
    (void)dialog.exec(&window);
    return replace;
};
auto saveResult = [&] {
    updateTitle();
    status.setText(files.message);
};
save.clicked.connect([&] {
    files.save(files.current);
    saveResult();
});
save_as.clicked.connect([&] {
    files.save(files.current, true);
    saveResult();
});
save_all.clicked.connect([&] {
    const bool ok = files.saveAll();
    saveResult();
    if (!ok)
        (void)aurora::MessageDialog::show(&window, "Save All", files.message);
});
window.confirm_close = [&] {
    return !files.anyDirty() || confirm("Discard unsaved changes and close the designer?");
};
