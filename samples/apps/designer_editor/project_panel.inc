// The project window is an explicit entry point. Merely opening a form never runs a tool.
namespace ui = aurora;
namespace fs = std::filesystem;

using project::pathOf;
using project::text;
auto configName = std::string("Release");
project::Project activeProject;
File selectedSdk = projectSdk, lastLog;
std::string lastOutput;
auto showProject = [&](const File &dir) {
    auto next = project::Project::open(dir);
    auto schemaPath = next.root / "out" / configName / "schema";
    auto replacement = ui::desktopRegistry();
    if (fs::is_directory(schemaPath)) {
        if (auto ok = replacement.discoverSchemas(schemaPath); !ok)
            throw std::runtime_error(ok.error().message);
    }
    if (!activeProject.root.empty() && activeProject.root != next.root)
        selectedSdk.clear();
    activeProject = std::move(next);
    schemas = schemaPath;
    *registry = std::move(replacement);
    catalog.clearItems();
    for (auto &type : registry->nodeTypes())
        catalog.addItem(type);
    catalog.setCurrentIndex(0);
    canvas.refresh();
    diagnose();
    rebuildTree();
    refreshProperties();
    projectButton.setText("Project...");
    status.setText("Project: " + text(activeProject.root));
};
auto jumpError = [&] {
    auto targets = activeProject.fixedForms();
    for (auto &name : activeProject.entries)
        if (name.starts_with("forms/"))
            targets.push_back(activeProject.root / name);
    // Parse compiler diagnostics in log order. Compare whole paths, never filename suffixes.
    std::istringstream log(lastOutput);
    for (std::string message; std::getline(log, message);) {
        constexpr std::string_view marker = ".aurora.ui:";
        auto pos = message.find(marker);
        if (pos == std::string::npos)
            continue;
        auto start = pos + marker.size();
        auto end = message.find(':', start);
        if (end == std::string::npos)
            continue;
        int line = 0;
        auto parsed = std::from_chars(message.data() + start, message.data() + end, line);
        if (parsed.ec != std::errc{} || parsed.ptr != message.data() + end || line < 1)
            continue;
        auto source = message.substr(0, start - 1);
        std::ranges::replace(source, '\\', '/');
        auto target = std::ranges::find_if(targets, [&](const File &path) {
            auto matches = [&](const File &candidate) {
                auto normalized = text(candidate);
                std::ranges::replace(normalized, '\\', '/');
                return source == normalized;
            };
            return matches(path) || matches(path.lexically_relative(activeProject.root)) ||
                   matches(path.filename());
        });
        if (target == targets.end())
            continue;
        const auto &file = *target;
        auto bytes = diskBytes(file);
        if (!bytes)
            continue;
        auto index = files.find(file);
        if (index >= 0 && files.tabs[index].disk != bytes) {
            project::check(!files.tabs[index].dirty(files.at(index)),
                           "File changed. Resolve the draft before jumping.");
            switchTab(index);
            openTab(file, true);
        } else
            openTab(file);
        project::check(sameFile(files.tab().path, file) && files.tab().disk == bytes,
                       "Check source syntax at " + text(file.filename()) + ":" + std::to_string(line));
        int count = 0;
        std::istringstream input(*bytes);
        for (std::string s; line-- > 0 && std::getline(input, s);) {
            auto first = s.find_first_not_of(" \r\t");
            if (first != std::string::npos && s[first] != '#' && !s.substr(first).starts_with("//"))
                ++count;
        }
        auto visit = [&](auto &&self, const ui::UiNode &node, NodePath path) -> void {
            if (--count == 0)
                canvas.selectPath(path);
            for (int i = 0; i < static_cast<int>(node.children.size()); ++i) {
                path.push_back(i);
                self(self, node.children[i], path);
                path.pop_back();
            }
        };
        visit(visit, designer.resource().root(), {});
        status.setText(text(file.filename()) + message.substr(start - 1));
        return true;
    }
    return false;
};
auto executeProject = [&](ui::Window &owner, const File &rootPath, const File &sdkPath, std::string kind,
                          std::string action) {
    project::Task task(rootPath, sdkPath, action, configName, kind);
    lastLog = task.log;
    ui::Dialog wait("Aurora · " + action + " · " + configName, {680, 412});
    auto output = std::make_unique<ui::TextArea>();
    auto &console = *output;
    console.setReadOnly(true);
    wait.setBodyWidget(std::move(output));
    wait.addButton("Cancel", ui::DialogResult::Rejected);
    ui::Timer pulse;
    pulse.timeout.connect([&] {
        if (task.done()) {
            wait.accept();
            return;
        }
        auto log = task.tail();
        if (log.size() > 900)
            log.erase(0, log.find('\n', log.size() - 900) + 1);
        if (console.text() != log)
            console.setText(log);
    });
    pulse.start(std::chrono::milliseconds(160));
    auto result = wait.exec(&owner);
    pulse.stop();
    if (result != ui::DialogResult::Accepted)
        task.cancel();
    lastOutput = task.tail();
    if (result != ui::DialogResult::Accepted) {
        lastOutput = "Cancelled. " + text(lastLog) + "\n" + lastOutput;
        return false;
    }
    return task.success();
};
auto openProjectPanel = [&] {
    ui::Dialog dialog("Aurora · Project", {774, 586});
    auto body = std::make_unique<ui::Panel>();
    auto box = [&](ui::Widget &widget, float x, float y, float w, float h = 32) {
        widget.setGeometry({x, y, w, h});
    };
    auto label = [&](std::string caption, float x, float y, float w) {
        box(body->emplaceChild<ui::Label>(caption), x, y, w);
    };
    auto &notice = body->emplaceChild<ui::Label>(
        "Open a project or enter a new directory and SDK. Build only trusted projects.");
    auto makeButton = [&](std::string title, float x, float y, float w, auto action) {
        auto &b = body->emplaceChild<ui::Button>(title);
        b.setName(title);
        box(b, x, y, w);
        b.clicked.connect([&, action] {
            try {
                action();
            } catch (const std::exception &ex) {
                notice.setText(ex.what());
            }
        });
    };
    box(notice, 0, 456, 724, 38);
    auto &folder = body->emplaceChild<ui::TextBox>(text(activeProject.root));
    auto &sdkBox = body->emplaceChild<ui::TextBox>(text(selectedSdk));
    auto &recent = body->emplaceChild<ui::ComboBox>();
    auto &config = body->emplaceChild<ui::ComboBox>();
    auto &kind = body->emplaceChild<ui::ComboBox>();
    auto &tree = body->emplaceChild<ui::TreeView>();
    auto &stem = body->emplaceChild<ui::TextBox>();
    stem.setName("resourceName");
    auto &console = body->emplaceChild<ui::TextArea>();
    console.setReadOnly(true);
    auto showLog = [&] {
        auto lines = lastOutput;
        if (lines.size() > 590)
            lines.erase(0, lines.find('\n', lines.size() - 590) + 1);
        console.setText(lines);
    };
    showLog();
    folder.setPlaceholder("Project directory");
    sdkBox.setPlaceholder("Use saved SDK or select AuroraConfig.cmake");
    stem.setPlaceholder("Resource name without extension");
    recent.setPlaceholder("Recent projects");
    for (auto value : {"device-manager", "desktop", "devices", "monitor"})
        kind.addItem(value);
    kind.setCurrentIndex(0);
    config.addItem("Release");
    config.addItem("Debug");
    config.setCurrentIndex(configName == "Debug" ? 1 : 0);
    label("Folder", 0, 0, 65);
    label("SDK", 0, 40, 65);
    box(folder, 69, 0, 457);
    box(sdkBox, 69, 40, 457);
    box(recent, 0, 82, 310);
    box(kind, 320, 82, 174);
    box(config, 504, 82, 115);
    box(tree, 0, 126, 298, 235);
    box(stem, 0, 368, 298);
    box(console, 310, 208, 418, 192);
    auto settingsDir = project::env(L"AURORA_SETTINGS_DIR");
    project::Recents recents(settingsDir.empty() ? project::env(L"LOCALAPPDATA") : settingsDir);
    auto refreshRecent = [&] {
        recent.clearItems();
        for (auto &p : recents.items)
            recent.addItem(text(p));
        recent.setCurrentIndex(-1);
    };
    refreshRecent();
    auto refreshTree = [&] {
        std::vector<ui::TreeItem> nodes{{"$forms", "Forms", {}, true},
                                        {"$images", "Images", {}, true},
                                        {"$fixed", "Template / library", {}, true}};
        if (!activeProject.root.empty()) {
            for (auto &item : activeProject.entries) {
                auto exists = fs::is_regular_file(activeProject.root / item);
                nodes[item.starts_with("images/") ? 1 : 0].children.push_back(
                    {item, (exists ? "" : "Missing: ") + text(File(item).filename()), {}, false});
            }
            for (auto &f : activeProject.fixedForms())
                nodes.back().children.push_back(
                    {text(f.lexically_relative(activeProject.root)), text(f.filename()), {}, false});
            if (fs::exists(activeProject.root / "controls" / "forms" / "endpointeditor.aurora.ui"))
                nodes.back().children.push_back({"$library", "EndpointEditor (bundled)", {}, false});
        }
        tree.replaceNodes(std::move(nodes)).value();
        tree.root().setExpanded(true);
        tree.root().setText(activeProject.root.empty() ? "No project" : text(activeProject.root.filename()));
    };
    refreshTree();
    auto open = [&] {
        project::check(!folder.text().empty(), "Select an application folder");
        configName = config.currentText();
        auto selected = pathOf(folder.text());
        if (activeProject.root != selected)
            sdkBox.setText("");
        showProject(selected);
        folder.setText(text(activeProject.root));
        refreshTree();
        recents.remember(activeProject.root);
        refreshRecent();
        notice.setText(!activeProject.baseline     ? "Legacy project · read-only inventory. See Migration."
                       : fs::is_directory(schemas) ? "Opened " + text(activeProject.root)
                                                   : "Build once to load custom controls.");
    };
    recent.currentChanged.connect([&](int i) {
        if (i >= 0 && i < static_cast<int>(recents.items.size()))
            folder.setText(text(recents.items[i]));
    });
    makeButton("Browse", 536, 0, 88, [&] {
        if (auto file = ui::FileDialog::open(
                &dialog, {.title = "Choose aurora-app.json", .filters = {{"Application", "aurora-app.json"}}}))
            folder.setText(text(pathOf(*file).parent_path()));
    });
    makeButton("Open", 634, 0, 94, open);
    makeButton("SDK...", 536, 40, 88, [&] {
        if (auto file =
                ui::FileDialog::open(&dialog, {.title = "Select SDK/lib/cmake/Aurora/AuroraConfig.cmake",
                                               .filters = {{"SDK", "AuroraConfig.cmake"}}}))
            sdkBox.setText(text(pathOf(*file).parent_path().parent_path().parent_path().parent_path()));
    });
    auto requireProject = [&] {
        project::check(!activeProject.root.empty() && text(activeProject.root) == folder.text(),
                       "Open the selected folder first.");
    };
    auto runTool = [&](std::string action) {
        const bool create = action == "new";
        if (!create && action != "doctor")
            requireProject();
        if (create)
            project::check(!folder.text().empty(), "Enter an empty project directory");
        if (create || action == "doctor")
            project::check(!sdkBox.text().empty(), "Choose the SDK root");
        if (action == "publish")
            project::check(config.currentText() == "Release", "Select Release to publish");
        if (!create && action != "doctor" && files.anyDirty()) {
            for (int i = 0; i < static_cast<int>(files.tabs.size()); ++i) {
                auto &tab = files.tabs[i];
                if (tab.dirty(files.at(i)) && (tab.path.parent_path() == activeProject.root ||
                                               tab.path.parent_path() == activeProject.root / "forms"))
                    project::check(files.save(i), files.message);
            }
            updateTitle();
        }
        configName = config.currentText();
        auto sdkPath = pathOf(sdkBox.text());
        bool ok = executeProject(dialog, pathOf(folder.text()), sdkPath, kind.currentText(), action);
        showLog();
        if (ok && action != "doctor") {
            open();
            selectedSdk = sdkPath;
            sdkBox.setText(text(selectedSdk));
        }
        notice.setText(action + (ok ? " completed" : " stopped · see Log or Jump") + "  " +
                       text(lastLog.filename()));
    };
    makeButton("Doctor", 634, 40, 94, [&] { runTool("doctor"); });
    makeButton("Create", 629, 82, 99, [&] { runTool("new"); });
    makeButton("Build", 310, 126, 92, [&] { runTool("build"); });
    makeButton("Run", 410, 126, 92, [&] { runTool("run"); });
    makeButton("Self-test", 510, 126, 102, [&] { runTool("test"); });
    makeButton("Publish", 620, 126, 108, [&] { runTool("publish"); });
    makeButton("Jump", 310, 166, 92, [&] {
        requireProject();
        project::check(jumpError(), "No source location found. Open Log.");
        dialog.accept();
    });
    auto launch = [&](File path) {
        project::check(!path.empty() && fs::exists(path), "No output yet");
        project::check(reinterpret_cast<INT_PTR>(
                           ShellExecuteW(nullptr, L"open", path.c_str(), nullptr, nullptr, SW_SHOWNORMAL)) > 32,
                       "Cannot open " + text(path));
    };
    makeButton("Log", 410, 166, 92, [&] { launch(lastLog); });
    makeButton("Output", 510, 166, 102, [&] {
        requireProject();
        auto output = activeProject.root / "out" / config.currentText();
        project::check(fs::is_directory(output), "Build this configuration first");
        launch(output);
    });
    makeButton("ZIP folder", 620, 166, 108, [&] {
        requireProject();
        project::check(fs::is_directory(activeProject.root / "dist"), "Publish first");
        launch(activeProject.root / "dist");
    });
    auto selectedEntry = [&] {
        requireProject();
        auto *n = tree.currentNode();
        project::check(n && !n->key().empty() && !n->key().starts_with("$"), "Select a resource");
        return std::string(n->key());
    };
    auto editResource = [&] {
        auto key = selectedEntry();
        auto path = activeProject.root / pathOf(key);
        if (key.starts_with("images/")) {
            auto image = ui::Image::loadFromFile(path);
            project::check(bool(image), "Invalid image");
            auto picture = std::make_unique<ui::ImageView>();
            picture->setImage(std::move(*image));
            ui::Dialog viewer(key, {400, 340});
            viewer.setBodyWidget(std::move(picture));
            viewer.addButton("Close", ui::DialogResult::Accepted);
            (void)viewer.exec(&dialog);
        } else {
            openTab(path);
            project::check(sameFile(files.tab().path, path), status.text());
            dialog.accept();
        }
    };
    makeButton("Edit", 0, 414, 64, editResource);
    tree.activated.connect([&](ui::TreeNode *) {
        try {
            editResource();
        } catch (const std::exception &e) {
            notice.setText(e.what());
        }
    });
    auto createForm = [&](bool modal) {
        requireProject();
        auto key = "forms/" + stem.text() + ".aurora.ui";
        activeProject.change("", key,
                             modal
                                 ? "panel name=root title=Dialog dialog=true width=400 height=240 minWidth=432 "
                                   "minHeight=350 acceptText=OK cancelText=Cancel\n"
                                 : "panel name=root title=Window width=640 height=420\n");
        refreshTree();
        tree.selectKey(key);
        stem.setText("");
        editResource();
    };
    makeButton("Dialog +", 72, 414, 86, [&] { createForm(true); });
    makeButton("Form +", 166, 414, 78, [&] { createForm(false); });
    makeButton("Import", 252, 414, 84, [&] {
        requireProject();
        if (auto file = ui::FileDialog::open(
                &dialog, {.title = "Import a form or image",
                          .filters = {{"Forms and images", "*.aurora.ui;*.png;*.bmp;*.jpg;*.jpeg;*.ico"}}})) {
            auto path = pathOf(*file);
            auto name = text(path.filename());
            const bool form = name.ends_with(".aurora.ui");
            if (form)
                project::check(bool(ui::UiResource::load(path)), "Invalid form");
            else
                project::check(bool(ui::Image::loadFromFile(path)), "Invalid image");
            auto ext = text(path.extension());
            std::ranges::transform(ext, ext.begin(), [](unsigned char c) { return char(std::tolower(c)); });
            auto key = form ? "forms/" + (stem.text().empty() ? name : stem.text() + ".aurora.ui")
                            : "images/" + (stem.text().empty() ? text(path.stem()) : stem.text()) + ext;
            project::check(project::valid(key), "Enter an ASCII resource name, starting with a letter");
            if (sameFile(path, activeProject.root / key))
                activeProject.change("", key, {}, true);
            else
                activeProject.change("", key, diskBytes(path).value());
            stem.setText("");
            refreshTree();
            tree.selectKey(key);
            notice.setText("Imported " + key);
        }
    });
    auto mutate = [&](bool detach) {
        auto key = selectedEntry();
        const auto before = activeProject.root / pathOf(key);
        const auto i = files.find(before);
        project::check(i < 0 || !files.tabs[i].dirty(files.at(i)),
                       "Save the resource before changing membership");
        auto after = key.starts_with("forms/") ? "forms/" + stem.text() + ".aurora.ui"
                                               : "images/" + stem.text() + text(before.extension());
        if (detach && ui::MessageDialog::show(&dialog, "Remove resource",
                                              "Keep the original on disk and exclude " + key + " from builds?",
                                              ui::MessageBoxButtons::OkCancel) != ui::DialogResult::Accepted)
            return;
        activeProject.change(key, detach ? "" : after);
        if (!detach && i >= 0) {
            files.tabs[i].path = activeProject.root / after;
            files.tabs[i].title = text(files.tabs[i].path.filename());
            updateTitle();
        }
        refreshTree();
        stem.setText("");
        if (!detach)
            tree.selectKey(after);
        notice.setText(detach ? "Removed from project. Original kept on disk."
                              : "Renamed. Check any references in business code.");
    };
    makeButton("Rename", 344, 414, 92, [&] { mutate(false); });
    makeButton("Remove", 444, 414, 90, [&] { mutate(true); });
    makeButton("Migration preview", 542, 414, 186, [&] {
        requireProject();
        console.setText(activeProject.baseline ? *activeProject.baseline : activeProject.migration());
    });
    dialog.setBodyWidget(std::move(body));
    dialog.addButton("Close", ui::DialogResult::Rejected);
    (void)dialog.exec(&window);
};
projectButton.clicked.connect([&] {
    try {
        openProjectPanel();
    } catch (const std::exception &e) {
        status.setText(e.what());
    }
});
if (!projectFolder.empty()) {
    showProject(projectFolder);
    if (projectExercise.empty())
        projectButton.clicked.emit();
}
