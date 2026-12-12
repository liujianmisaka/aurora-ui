#include <cstdio>
import std;
import aurora.core;
import aurora.ui;
import device.controls;

namespace ui = aurora;

int main(int argc, char** argv) {
    device::Page page;
    const auto mode = argc > 1 ? std::string_view(argv[1]) : "";
    if (mode == "--export-schema") return device::exportSchema(page.registry) ? 0 : 1;
    ui::Application app("Device");
    auto history = std::make_shared<ui::UndoStack>();
    page.fields->setHistory(history);
    page.target->setHistory(history);
    page.router->setShortcut(ui::Key::Z, ui::Modifier::Control, "undo");
    ui::Window window({.title = "Threshold settings", .size = {440, 260}});
    auto form = page.open("form.aurora.ui");
    if (!form) {
        std::fprintf(stderr, "%s\n", form.error().message.c_str());
        return 2;
    }
    window.setContent(std::move(*form));
    window.setCommandRouter(page.router);
    auto* gauge = dynamic_cast<device::Gauge*>(window.content().findByName("reading"));
    if (!gauge) return 3;
    auto* editor = dynamic_cast<ui::TextBox*>(window.content().findByName("editor"));
    auto* error = dynamic_cast<ui::Label*>(window.content().findByName("error"));
    if (!editor || !error) return 4;
    ui::ScopedConnection invalid = page.fields->validationFailed.connect(
        [&](const auto&, const auto& message) { error->setText(message); });
    ui::ScopedConnection valid = page.fields->changed.connect(
        [&](const auto&, const auto&) { error->setText(""); });
    if (mode == "--self-test") {
        editor->setText("125");
        if (error->text().empty() || gauge->percent() != 64 || history->canUndo()) return 5;
        editor->setText("80");
        if (!error->text().empty() || gauge->percent() != 80) return 6;
        page.router->setActive(nullptr);
        if (page.router->execute("undo")) return 7;
        page.router->setActive(page.target);
        if (!page.router->execute("undo") || editor->text() != "64" || gauge->percent() != 64) return 8;
        editor->setText("85");
        valid.disconnect();
        invalid.disconnect();
        return page.saveAndReopen(window) ? 0 : 9;
    }
    window.show();
    return app.run();
}
