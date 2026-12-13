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
    if (!container(designer.nodeAt(canvas.selection()))) {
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
        status.setText(canvas.surface().error);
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
std::unique_ptr<aurora::Window> preview_window;
preview.clicked.connect([&] {
    if (!canvas.surface().error.empty()) {
        status.setText(canvas.surface().error);
        return;
    }
    auto built = registry->build(designer.resource().root(), bindings);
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
    preview_window->setContent(std::move(*built));
    preview_window->show();
});
diagnose();
rebuildTree();
refreshProperties();
updateTitle();
