int exercise(SettingsForm& settings, ui::Window& window) {
    auto& page = settings.page;
    auto& gauge = control<device::Gauge>(window,"reading");
    auto& editor = control<ui::TextBox>(window,"editor");
    auto& error = control<ui::Label>(window,"error");
    if (gauge.percent() != 64 || editor.text() != "64") return 3;
    editor.setText("125");
    if (error.text().empty() || !error.isVisible() || gauge.percent() != 64 ||
        settings.history->canUndo() || page.router->execute("saveSettings")) return 5;
    editor.setText("80");
    if (!error.text().empty() || gauge.percent() != 80) return 6;
    page.router->setActive(nullptr);
    if (page.router->execute("undo")) return 7;
    page.router->setActive(page.target);
    window.dispatchKeyPress(ui::Key::Z,ui::Modifier::Control);
    if (editor.text() != "64" || gauge.percent() != 64) return 8;
    editor.setText("80");
    control<ui::Button>(window,"action").clicked.emit();
    if (editor.text() != "64" || gauge.percent() != 64) return 9;
    editor.setText("85");
    control<ui::Button>(window,"saveButton").clicked.emit();
    if (settings.saves != 1 || ui::Settings(settings.preferences.file).value("percent") != "85") return 10;
    editor.setText("22");
    control<ui::Button>(window,"cancelButton").clicked.emit();
    if (editor.text() != "85" || gauge.percent() != 85 || settings.history->canUndo()) return 11;
    for (auto size : {ui::Size{440,300},ui::Size{720,460}}) {
        window.setSize(size);
        if (window.renderToImage().isNull() || editor.geometry().height <= 0 ||
            gauge.geometry().y + gauge.geometry().height > editor.geometry().y) return 12;
    }
    editor.setFocus();
    window.dispatchKeyPress(ui::Key::Tab);
    if (!window.focusWidget() || window.focusWidget() == &editor) return 13;
    window.setContent(std::make_unique<ui::Panel>());
    if (page.fields->bindingCount() != 0) return 14;
    settings.open(window);
    control<ui::Button>(window,"saveButton").clicked.emit();
    if (settings.saves != 2) return 15;
    std::printf("PASS settings validation, undo, save, cancel, resize, Tab and reopen\n");
    return 0;
}
