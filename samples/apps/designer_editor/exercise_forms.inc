const auto before = current_text();
auto click = [](aurora::Window& w, aurora::Widget& item) {
    (void)w.renderToImage();
    const auto p = item.boundsInWindow().center();
    w.dispatchMousePress(p);
    w.dispatchMouseRelease(p);
};
std::vector<std::string> controlsToTest{"type","devices","menu","tools"};
if (canvas.findByName("navigation")) controlsToTest.push_back("navigation");
for (auto& name : controlsToTest) {
    auto path = std::ranges::find_if(outline_paths,
                                     [&](auto& entry) { return designer.nodeAt(entry)->attribute("name") == name; });
    if (path == outline_paths.end()) return 71;
    canvas.selectPath(*path);
    if (!collection.isEnabled()) return 72;
    for (auto action : {"Cancel", "Save"}) {
        aurora::Timer timer;
        timer.setSingleShot(true);
        bool exercised = false;
        timer.timeout.connect([&] {
            for (auto* w : application.windows()) {
                if (!w->isModal()) continue;
                aurora::Button* move = nullptr;
                aurora::Button* finish = nullptr;
                w->content().forEachPreorder([&](aurora::Widget& item) {
                    if (auto* b = dynamic_cast<aurora::Button*>(&item)) {
                        if (b->text() == "Down") move = b;
                        if (b->text() == action) finish = b;
                    }
                });
                if (move && finish) {
                    click(*w, *move);
                    click(*w, *finish);
                    exercised = true;
                } else
                    w->reject();
                break;
            }
        });
        timer.start(std::chrono::milliseconds{12});
        click(window, collection);
        if (!exercised) return 73;
        if (std::string_view(action) == "Cancel") {
            if (before != current_text()) return 74;
        } else {
            auto after = current_text();
            if (before == after) return 75;
            undo.clicked.emit();
            if (current_text() != before) return 76;
            redo.clicked.emit();
            if (current_text() != after) return 77;
            undo.clicked.emit();
        }
    }
}
click(window, run_toggle);
if (!canvas.session || !canvas.isRunMode()) return 78;
auto* control = dynamic_cast<aurora::ComboBox*>(canvas.findByName("type"));
if (!control) return 79;
control->setCurrentIndex(1);
if (canvas.session->fields->value("type") != "plc" || !canvas.session->report().contains("Event filter")) return 80;
std::weak_ptr<aurora::UiBindingContext> saved = canvas.session->fields;
click(window, run_toggle);
if (!saved.expired() || current_text() != before || bindings.at("type") != "all") return 81;
std::puts("Collections, cancel, undo/redo, live fields, command trace and detach passed");
return 0;
