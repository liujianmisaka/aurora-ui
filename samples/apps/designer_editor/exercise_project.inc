// The caller supplies a new, isolated scratch folder. Never reuse a user's project.
project::check(!projectSdk.empty() && !fs::exists(projectExercise),
               "Specify --sdk and an unused test directory");
fs::create_directories(projectExercise);
auto dest = projectExercise / "Test application";
auto requireStep = [&](bool ok, std::string reason) {
    if (!ok) {
        std::fprintf(stderr, "%s\n", lastOutput.c_str());
        throw std::runtime_error(reason + " | " + status.text());
    }
    std::printf("PASS %s\n", reason.c_str());
    std::fflush(stdout);
};
auto tool = [&](const std::string &mode) {
    auto before = std::chrono::steady_clock::now();
    auto ok = executeProject(window, dest, projectSdk, "device-manager", mode);
    std::printf("%s %lld ms\n", mode.c_str(),
                static_cast<long long>(std::chrono::duration_cast<std::chrono::milliseconds>(
                                           std::chrono::steady_clock::now() - before)
                                           .count()));
    return ok;
};
requireStep(tool("new"), "Create from tools");
showProject(dest);
auto &p = activeProject;
auto source = diskBytes(dest / "windows" / "workspace.cpp");
auto buildFile = diskBytes(dest / "CMakeLists.txt");
auto appFile = diskBytes(dest / "aurora-app.json");
auto expectReject = [&](auto work) {
    auto before = diskBytes(p.index());
    bool rejected = false;
    try {
        work();
    } catch (const std::exception &) {
        rejected = true;
    }
    requireStep(rejected && diskBytes(p.index()) == before, "Index unchanged on rejection");
};
expectReject([&] { p.change("", "forms/../evil.aurora.ui", "bad"); });
expectReject([&] { p.change("", "forms/MAIN.aurora.ui", "bad"); });
expectReject([&] { p.change("", "forms/endpointeditor.aurora.ui", "bad"); });
auto legacy = projectExercise / "old";
fs::create_directories(legacy);
project::write(legacy / "aurora-app.json", "{}");
project::write(legacy / "form.aurora.ui", "panel name=old");
project::write(legacy / "CMakeLists.txt", "message(FATAL_ERROR \"must not run\")");
auto old = project::Project::open(legacy);
requireStep(!old.baseline && old.migration().contains("form.aurora.ui") && !fs::exists(old.index()),
            "Read-only legacy preview");
const std::string trial = "forms/limits.aurora.ui";
const std::string uiText = R"(panel name=demo title=Limits dialog=true width=380 height=160
  textbox name=first text=First x=10 y=30 width=74 height=30 tabIndex=1
  textbox name=middle text=Middle x=99 y=30 width=74 height=30 tabIndex=2
  textbox name=last text=Last x=270 y=30 width=74 height=30 tabIndex=3
  button name=trigger text=Preview x=20 y=90 width=94 height=32 onClick=previewBatch
)";
// Its name is also a suffix of the renamed form. Both have a child at {0}.
p.change("", "forms/named.aurora.ui", "panel name=other\n  button name=valid text=OK\n");
p.change("", trial, uiText);
p.change("", "images/trial.png", diskBytes(dest / "images/threshold.png").value());
openTab(dest / trial);
(void)window.renderToImage();
for (int i = 0; i < 3; ++i) {
    auto point = canvas.mapToWindow(canvas.surface().at({i}).clip.center());
    auto mod = i ? ui::Modifier::Control : ui::Modifier::None;
    window.dispatchMousePress(point, ui::MouseButton::Left, mod);
    window.dispatchMouseRelease(point, ui::MouseButton::Left, mod);
}
auto beforeEdits = current_text();
requireStep(canvas.selections().size() == 3 && !sharedProperty("name"), "Multi-select");
submit("height", "35");
requireStep(designer.nodeAt(NodePath{0})->attribute("height") == "35" &&
                designer.nodeAt(NodePath{2})->attribute("height") == "35",
            "Shared properties");
requireStep(distribute(true) && canvas.surface().at({1}).local.x == 140, "Equal gaps");
requireStep(canvas.restore(false) && canvas.restore(false) && current_text() == beforeEdits,
            "Two independent undo steps");
requireStep(canvas.restore(true) && canvas.restore(true), "Redo");
auto order = focusList();
std::swap(order.at(0), order.at(2));
requireStep(applyTabOrder(order) && files.save(files.current), "Apply tab order and save");
openTab(dest / trial, true);
requireStep(focusList().at(0).title.starts_with("last"), "Focus order after reload");
{
    ui::Window test({.title = "Tab traversal", .size = {380, 160}});
    test.setContent(registry->build(designer.resource().root(), ui::UiBindings{}).value());
    (void)test.renderToImage();
    test.content().findByName("last")->setFocus();
    test.dispatchKeyPress(ui::Key::Tab);
    requireStep(test.focusWidget() == test.content().findByName("middle"), "Runtime tab order");
}
requireStep(std::ranges::count(commandReferences(), "previewBatch", &Reference::command) == 2,
            "Cross-form command lookup");
{
    project::Task stopped(dest, projectSdk, "build", "Release", "device-manager");
    stopped.cancel();
    requireStep(stopped.done() && !stopped.success(), "Cancel supervised task");
}
{
    // Project builds save managed edits, but must leave unrelated drafts alone.
    canvas.selectPath({});
    submit("title", "BeforeCancel");
    auto managed = current_text();
    requireStep(files.tab().dirty(designer), "Pending project edit");
    new_document.clicked.emit();
    submit("title", "IndependentDraft");
    auto draft = current_text();
    auto index = files.current;
    ui::Timer startBuild, cancelBuild;
    startBuild.setSingleShot(true);
    cancelBuild.setSingleShot(true);
    cancelBuild.timeout.connect([&] {
        for (auto *w : application.windows())
            if (w->isModal() && !w->content().findByName("Build")) {
                w->reject();
                return;
            }
    });
    startBuild.timeout.connect([&] {
        for (auto *w : application.windows())
            if (w->isModal()) {
                if (auto *button = dynamic_cast<ui::Button *>(w->content().findByName("Build"))) {
                    cancelBuild.start(std::chrono::milliseconds(150));
                    button->clicked.emit();
                }
                w->reject();
                return;
            }
    });
    startBuild.start(std::chrono::milliseconds(100));
    projectButton.clicked.emit();
    requireStep(lastOutput.starts_with("Cancelled.") && files.current == index && files.tab().path.empty() &&
                    files.tab().dirty(designer) && current_text() == draft &&
                    diskBytes(dest / trial) == managed,
                "Cancel panel build keeps independent draft and saves managed edit");
    openTab(dest / trial);
}
requireStep(tool("build"), "Initial build");
showProject(dest);
auto out = dest / "out" / "Release" / "resources";
requireStep(diskBytes(dest / trial) == diskBytes(out / "limits.aurora.ui") && fs::exists(out / "trial.png"),
            "Deploy form and image");
auto inspectPanel = [&](ui::Button &control, const char *name) {
    ui::Timer timer;
    bool captured = false;
    timer.setSingleShot(true);
    timer.timeout.connect([&] {
        for (auto *w : application.windows())
            if (w->isModal()) {
                captured = bool(w->saveScreenshot(projectExercise / name));
                if (&control == &projectButton) {
                    auto *stem = dynamic_cast<ui::TextBox *>(w->content().findByName("resourceName"));
                    auto *add = dynamic_cast<ui::Button *>(w->content().findByName("Dialog +"));
                    if (stem && add) {
                        stem->setText("sampleDialog");
                        add->clicked.emit();
                    }
                }
                w->reject();
                return;
            }
    });
    timer.start(std::chrono::milliseconds(150));
    control.clicked.emit();
    requireStep(captured, name);
};
inspectPanel(arrangeButton, "arrange.png");
inspectPanel(projectButton, "project.png");
requireStep(files.tab().path.filename() == "sampleDialog.aurora.ui" &&
                designer.resource().root().attribute("dialog") == "true",
            "Create dialog through project controls");
p.change("forms/sampleDialog.aurora.ui", "");
p.change(trial, "forms/renamed.aurora.ui");
p.change("images/trial.png", "images/saved.png");
requireStep(tool("test"), "Self-test after rename");
requireStep(!fs::exists(out / "limits.aurora.ui") && !fs::exists(out / "trial.png") &&
                fs::exists(out / "renamed.aurora.ui") && fs::exists(out / "saved.png"),
            "Stale outputs removed");
requireStep(tool("publish"), "Publish from designer");
auto package = dest / "dist" / "DeviceManager-win64.zip";
auto zip = diskBytes(package);
auto broken = dest / "forms/renamed.aurora.ui";
auto good = diskBytes(broken).value();
project::write(broken, "panel name=parent\n  textbox name=broken width=bad\n", true);
requireStep(!tool("publish") && zip && diskBytes(package) == zip, "Bad release retains last ZIP");
requireStep(jumpError() && sameFile(files.tab().path, broken) && canvas.selection() == NodePath{0} &&
                designer.nodeAt(NodePath{0})->attribute("name") == "broken",
            "Jump to exact form and invalid control despite matching suffix");
p.change("forms/named.aurora.ui", "");
project::write(broken, good, true);
p.change("forms/renamed.aurora.ui", "");
p.change("images/saved.png", "");
requireStep(tool("build") && fs::exists(broken) && !fs::exists(out / "renamed.aurora.ui") &&
                !fs::exists(out / "saved.png"),
            "Detach without deleting originals");
p.change("", "forms/renamed.aurora.ui", {}, true);
requireStep(fs::exists(broken) && p.entries.back() == "forms/renamed.aurora.ui", "Re-attach existing form");
p.change("forms/renamed.aurora.ui", "");
requireStep(source == diskBytes(dest / "windows/workspace.cpp") &&
                buildFile == diskBytes(dest / "CMakeLists.txt") &&
                appFile == diskBytes(dest / "aurora-app.json"),
            "No handwritten source or secondary lists modified");
return 0;
