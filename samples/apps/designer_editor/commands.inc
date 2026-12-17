place.clicked.connect([&] { canvas.beginPlacement(catalog.currentText()); });
duplicate.clicked.connect([&] { canvas.duplicateSelected(); });
remove.clicked.connect([&] { canvas.erase(); });
undo.clicked.connect([&] { canvas.restore(false); });
redo.clicked.connect([&] { canvas.restore(true); });
canvas.saveRequested.connect([&] { save.clicked.emit(); });
window.keyPressed.connect([&](aurora::Key k, aurora::Modifier mods) {
    if (k == aurora::Key::Escape) {
        moving.reset();
        canvas.cancelInteraction();
    }
    if (k == aurora::Key::S && (mods & aurora::Modifier::Control) != aurora::Modifier::None)
        save.clicked.emit();
});
apply_layout.clicked.connect([&] {
    if (!container(*registry, designer.nodeAt(canvas.selection()))) {
        status.setText("Select a panel or group");
        return;
    }
    submit("layout", layouts.currentText());
});
auto align = [&](aurora::DesignerAlignment mode) {
    if (!canvas.fixedSelection() || canvas.selections().size() < 2) {
        status.setText("Select siblings in an absolute layout");
        return;
    }
    const auto reference = canvas.surface().at(canvas.selection()).local;
    canvas.edit(
        canvas.selection(),
        [&](auto& draft) -> aurora::Status {
            for (const auto& path : canvas.selections()) {
                if (path == canvas.selection())
                    continue;
                auto local = canvas.surface().at(path).local;
                if (local.isEmpty() || reference.isEmpty())
                    return std::unexpected(
                        aurora::Error::make(aurora::ErrorCode::InvalidArgument, "No layout for selection"));
                bool top = mode == aurora::DesignerAlignment::Top;
                float value = top ? reference.y : reference.x;
                if (mode == aurora::DesignerAlignment::CenterX)
                    value += (reference.width - local.width) / 2;
                if (auto ok = draft.setAttribute(path, top ? "y" : "x", std::format("{}", value)); !ok)
                    return ok;
            }
            return {};
        },
        true);
};
align_left.clicked.connect([&] { align(aurora::DesignerAlignment::Left); });
align_top.clicked.connect([&] { align(aurora::DesignerAlignment::Top); });
align_center.clicked.connect([&] { align(aurora::DesignerAlignment::CenterX); });
zoom.currentChanged.connect([&](int i) {
    constexpr float levels[] = {1, 0, 0.5f, 1.5f, 2};
    if (i >= 0 && i < 5)
        canvas.setZoom(levels[i]);
});
simulation.currentChanged.connect([&](int i) {
    std::optional<Size> size;
    if (i == 1)
        size = Size{440, 300};
    if (i == 2)
        size = Size{720, 460};
    canvas.simulate(size);
    refreshProperties();
});
apply_size.clicked.connect([&] {
    const auto value = canvas.formDimensions();
    if (simulation.currentIndex() <= 0 || canvas.isRunMode())
        return;
    if (canvas.edit(canvas.selection(), [&](auto& draft) -> aurora::Status {
            if (auto ok = draft.setAttribute({}, "width", std::format("{}", value.width)); !ok)
                return ok;
            return draft.setAttribute({}, "height", std::format("{}", value.height));
        }))
        simulation.setCurrentIndex(0);
});
run_toggle.clicked.connect([&] {
    moving.reset();
    if (canvas.isRunMode())
        canvas.leaveRunMode();
    else if (!canvas.enterRunMode()) {
        if (!canvas.surface().error.empty()) status.setText(canvas.surface().error);
        return;
    }
    run_toggle.setText(canvas.isRunMode() ? "Design View" : "Run View");
    status.setText(canvas.isRunMode() ? "Run View · actual size · events traced only" : "Design view");
    outline.setEnabled(!canvas.isRunMode());
    zoom.setEnabled(!canvas.isRunMode());
    refreshProperties();
});
application.themeChanged.connect([&] {
    canvas.refresh();
    refreshProperties();
});
std::unique_ptr<PreviewSession> preview_session;
std::unique_ptr<aurora::Window> preview_window;
preview.clicked.connect([&] {
    if (!canvas.surface().error.empty()) {
        if (!canvas.surface().error.empty()) status.setText(canvas.surface().error);
        return;
    }
    preview_window.reset();
    const auto& form = designer.resource().root();
    preview_session = std::make_unique<PreviewSession>(*registry, form, bindings);
    preview_session->output = [&](auto& text) { status.setText(text); };
    if (form.attribute("dialog") == "true") {
        auto modal = aurora::Dialog::fromForm(*registry, form, preview_session->fields, preview_session->router,
            [&] { status.setText("Preview submit only"); return true; });
        if (!modal) status.setText(modal.error().message);
        else (void)(*modal)->exec(&window);
        return;
    }
    auto built = registry->buildLive(form, preview_session->fields, preview_session->router);
    if (!built) {
        status.setText(built.error().message);
        return;
    }
    preview_window = std::make_unique<aurora::Window>(
        aurora::WindowOptions{.title = designer.resource().root().attribute("title", "Designer Preview"),
                              .size = canvas.formDimensions(),
                              .minimumSize = {1, 1},
                              .resizable = true,
                              .centered = true});
    preview_window->setCommandRouter(preview_session->router);
    preview_window->setContent(std::move(*built));
    preview_window->show();
});
diagnose();
rebuildTree();
refreshProperties();
updateTitle();

collection.clicked.connect([&] {
    if (canvas.session) {
        aurora::Dialog data("Preview data and events", {580,390});
        auto log = std::make_unique<aurora::TextArea>(canvas.session->report());
        log->setReadOnly(true);
        data.setBodyWidget(std::move(log));
        data.addButton("Reset preview",aurora::DialogResult::Accepted);
        data.addButton("Close",aurora::DialogResult::Rejected);
        if (data.exec(&window)==aurora::DialogResult::Accepted) canvas.refresh();
        return;
    }
    const auto path = canvas.selection();
    auto* node = designer.nodeAt(path);
    if (!node) return;
    std::string key = node->type == "tableview" ? "columnsSpec" : node->type == "menubar" ? "menus" :
                      node->type == "toolbar" ? "actions" : node->type=="treeview" ? "nodes" : "choices";
    auto rows = aurora::parseUiRows(key,node->attribute(key));
    if (!rows) {status.setText(rows.error().message); return;}
    const auto legacy = node->attribute("items");
    if (key=="choices" && !legacy.empty()) {
        for (auto part : legacy | std::views::split('|')) {
            std::string item(part.begin(),part.end());
            rows->push_back({item,item});
        }
    }
    const auto original = *rows;
    editCollection(window,key,*rows,commands,[&](const aurora::UiRows& next)->aurora::Status {
        if (next==original) return {};
        aurora::Status result;
        auto change = [&](aurora::UiDesigner& draft)->aurora::Status {
            auto* n=draft.nodeAt(path);
            if (key=="choices" && n->has("items"))
                if (auto ok=draft.removeAttribute(path,"items"); !ok) return ok;
            if (key=="columnsSpec" && n->has("sampleRows")) {
                auto samples = aurora::parseUiRows("sampleRows",n->attribute("sampleRows"));
                if (!samples) return std::unexpected(samples.error());
                for (auto& row : *samples) {
                    std::vector<std::string> cells;
                    for (auto& col : next) {
                        auto it=std::ranges::find_if(original,[&](auto& r){return col[0]==r[0];});
                        const auto i=it-original.begin();
                        cells.push_back(it!=original.end() && std::cmp_less(i,row.size()) ? row[i] : "");
                    }
                    row=std::move(cells);
                }
                if (auto ok=draft.setAttribute(path,"sampleRows",aurora::serializeUiRows(*samples)); !ok) return ok;
            }
            auto encoded=aurora::serializeUiRows(next);
            if(key=="nodes") {
                encoded.clear();
                for(const auto& row:next) {
                    if(row[0].empty() || row[0].contains('|'))
                        return std::unexpected(aurora::Error::make(aurora::ErrorCode::InvalidArgument,"Enter one Parent/Child path per row"));
                    if(!encoded.empty()) encoded+='|';
                    encoded+=row[0];
                }
            }
            if (auto ok=draft.setAttribute(path,key,encoded); !ok) return ok;
            return aurora::validateForm(draft.resource().root());
        };
        canvas.edit(path,[&](auto& draft){result=change(draft); return result;});
        return result;
    });
});
