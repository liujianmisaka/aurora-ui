// Aurora UI visual designer. The form canvas and Run View share the application layout engine.
#include "../../../tools/test_windows.inc"
#include <windows.h>
#include <shellapi.h>
#include <cstdio>

import std;
import aurora;
#include "../designer_preview/preview_data.inc"

namespace {

#include "host_preview.inc"
#include "surface.inc"
#include "canvas.inc"
#include "collection_editor.inc"

class PaletteButton final : public aurora::Button {
public:
    PaletteButton(std::string text, std::string type) : Button(std::move(text)), type_(std::move(type)) {}

    std::function<void(std::string, aurora::Point)> dropped;

protected:
    void mousePressEvent(aurora::MouseEvent& event) override {
        Button::mousePressEvent(event);
        press_global_ = event.globalPosition();
        dragging_ = false;
    }

    void mouseMoveEvent(aurora::MouseEvent& event) override {
        if (!isPressed())
            return;
        if (!dragging_) {
            const aurora::Point current = event.globalPosition();
            if (std::abs(current.x - press_global_.x) > 4.0f ||
                std::abs(current.y - press_global_.y) > 4.0f) {
                dragging_ = true;
                setPressed(true);
            }
        }
        if (dragging_) {
            event.accept();
        }
    }

    void mouseReleaseEvent(aurora::MouseEvent& event) override {
        if (dragging_) {
            dragging_ = false;
            setPressed(false);
            if (dropped) {
                dropped(type_, event.globalPosition());
            }
            event.accept();
            return;
        }
        Button::mouseReleaseEvent(event);
    }
    void cancelInteraction() override {
        dragging_ = false;
        Button::cancelInteraction();
    }

private:
    std::string type_;
    aurora::Point press_global_{};
    bool dragging_ = false;
};

class DesignerWindow final : public aurora::Window {
public:
    explicit DesignerWindow(aurora::WindowOptions options) : Window(std::move(options)) {}
    std::function<bool()> confirm_close;

protected:
    void closeEvent(aurora::CloseEvent& event) override {
        if (confirm_close && !confirm_close()) {
            event.ignore();
            return;
        }
        Window::closeEvent(event);
    }
};

#include "workspace.inc"
#include "documents.inc"
#include "project.inc"
#include "project_task.inc"

bool matches(std::string text, std::string needle) {
    auto lower = [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); };
    std::ranges::transform(text, text.begin(), lower);
    std::ranges::transform(needle, needle.begin(), lower);
    return text.contains(needle);
}

int runSelfTest() {
    const auto parsed = aurora::UiResource::parse(
        "panel name=root width=400 height=200\n  label text=\"A\" x=10 y=10 width=80 height=24\n");
    if (!parsed.has_value()) {
        return 1;
    }
    aurora::UiDesigner designer(*parsed);
    const int path[] = {0};
    if (!designer.moveNode(path, 5.0f, 7.0f).has_value() || designer.nodeAt(path)->attribute("x") != "15") {
        return 1;
    }
    designer.setGridSize(8.0f);
    if (!designer.moveNode(path, 3.0f, 4.0f).has_value() || designer.nodeAt(path)->attribute("x") != "16" ||
        designer.nodeAt(path)->attribute("y") != "24") {
        return 1;
    }
    if (!designer.resizeNode(path, 200.0f, 40.0f).has_value() ||
        designer.nodeAt(path)->attribute("width") != "200") {
        return 1;
    }
    if (!designer.duplicateNode(path).has_value() || designer.resource().root().children.size() != 2) {
        return 1;
    }
    if (!designer.undo() || designer.resource().root().children.size() != 1 || !designer.redo() ||
        designer.resource().root().children.size() != 2) {
        return 1;
    }
    if (!designer.setAttribute(path, "text", "B").has_value() ||
        designer.nodeAt(path)->attribute("text") != "B") {
        return 1;
    }
    if (!designer.removeAttribute(path, "text").has_value() ||
        !designer.nodeAt(path)->attribute("text").empty()) {
        return 1;
    }
    const auto binding_resource =
        aurora::UiResource::parse("panel width=200 height=80\n  label text=@{title}\n");
    if (!binding_resource.has_value()) {
        return 1;
    }
    auto bound = aurora::UiBuilder::build(binding_resource->root(), {{"title", "Bound"}});
    if (!bound.has_value()) {
        return 1;
    }
    auto* bound_label = dynamic_cast<aurora::Label*>((*bound)->children()[0]);
    if (bound_label == nullptr || bound_label->text() != "Bound") {
        return 1;
    }
    return 0;
}

int run(int argc, char** argv) {
    auto registry = std::make_shared<aurora::UiRegistry>(aurora::desktopRegistry());
    std::filesystem::path host, schemas, sources, probe, managerOutput;
    File projectFolder, projectExercise, projectSdk;
    bool check = false, verify = false, verifyForms = false;
    std::filesystem::path roundtrip, exercise, inspect, fileExercise;
    Size workspace{1040, 760};
    std::filesystem::path form_path = "designer-form.aurora.ui";
    for (int index = 1; index < argc; ++index) {
        const std::string_view argument = argv[index];
        if (argument == "--sdk" && index + 1 < argc) {
            projectSdk = argv[++index];
        } else if (argument == "--project" && index + 1 < argc) {
            projectFolder = argv[++index];
        } else if (argument == "--exercise-project" && index + 1 < argc) {
            projectExercise = argv[++index];
        } else if (argument == "--form" && index + 1 < argc) {
            form_path = argv[++index];
        } else if (argument == "--schema-dir" && index + 1 < argc) {
            schemas = argv[++index];
            if (auto ok = registry->discoverSchemas(schemas); !ok)
                throw std::runtime_error(ok.error().message);
        } else if (argument == "--preview-host" && index + 1 < argc) {
            host = std::filesystem::absolute(argv[++index]);
        } else if (argument == "--controls-source" && index + 1 < argc) {
            sources = argv[++index];
        } else if (argument == "--probe-host" && index + 1 < argc) {
            probe = argv[++index];
        } else if (argument == "--inspect-layout" && index + 1 < argc) {
            inspect = argv[++index];
        } else if (argument == "--workspace" && index + 1 < argc) {
            std::string size = argv[++index];
            workspace = {std::stof(size), std::stof(size.substr(size.find('x') + 1))};
        } else if (argument == "--exercise-documents" && index + 1 < argc) {
            fileExercise = argv[++index];
        } else if (argument == "--exercise-forms") {
            verifyForms = true;
        } else if (argument=="--exercise-manager" && index+1<argc) {
            managerOutput=argv[++index];
        } else if (argument == "--verify-interactions") {
            verify = true;
        } else if (argument == "--check") {
            check = true;
        } else if (argument == "--exercise-settings" && index + 1 < argc) {
            exercise = argv[++index];
        } else if (argument == "--smoke-design" && index + 1 < argc) {
            roundtrip = argv[++index];
        } else if (argument == "--self-test") {
            return runSelfTest();
        }
    }

    if (!projectExercise.empty() || !managerOutput.empty() || !probe.empty() || verifyForms || check || !roundtrip.empty() || !exercise.empty() || !inspect.empty() || !fileExercise.empty()) {
        aurora_test::backgroundWindows();
    }
    if (check && !std::filesystem::is_regular_file(form_path))
        return 1;
    auto original = diskBytes(form_path);
    auto parsed =
        aurora::UiResource::parse(original.value_or("panel name=root title=Designer width=640 height=420\n"
                                                    "  label text=Label x=24 y=24 width=120 height=24\n"
                                                    "  button text=Button x=24 y=64 width=120 height=32\n"));
    if (!parsed) {
        for (const auto& diag : registry->diagnostics(original.value_or("")))
            std::fprintf(stderr, "%s:%d: %s\n", form_path.string().c_str(), diag.line, diag.message.c_str());
        throw std::runtime_error(parsed.error().message);
    }
    auto resource = std::move(*parsed);
    if (check) {
        const auto& source = *original;
        for (const auto& diag : registry->diagnostics(source)) {
            std::fprintf(stderr, "%s:%d: %s\n", form_path.string().c_str(), diag.line, diag.message.c_str());
            if (diag.severity == "error")
                return 1;
        }
        auto checked = registry->build(resource.root(), previewData(form_path));
        if (!checked)
            std::fprintf(stderr, "%s: %s\n", form_path.string().c_str(), checked.error().message.c_str());
        return checked ? 0 : 1;
    }
#include "workspace_controls.inc"
#include "properties.inc"
#include "outline.inc"
#include "file_actions.inc"
#include "commands.inc"
#include "toolbox.inc"
#include "project_panel.inc"
#include "arrange.inc"
    if (!projectExercise.empty()) {
#include "exercise_project.inc"
    }
    if (!managerOutput.empty()) {
#include "exercise_manager.inc"
    }
    if (verifyForms) {
#include "exercise_forms.inc"
    }

    if (!fileExercise.empty()) {
#include "exercise_documents.inc"
    }
    if (!inspect.empty()) {
        if (!canvas.surface().error.empty())
            throw std::runtime_error(canvas.surface().error);
        if (!window.saveScreenshot(inspect))
            return 50;
        if (verify) {
#include "exercise_layout.inc"
        }
        std::printf("%sRun View\n", canvas.surface().inspection.c_str());
        if (!canvas.enterRunMode())
            return 51;
        (void)window.renderToImage();
        std::printf("%s", aurora::inspectWidgetTree(*canvas.children().back()).c_str());
        return 0;
    }
    if (!exercise.empty()) {
#include "exercise_settings.inc"
    }
    if (!roundtrip.empty()) {
        // Drive the same controls used interactively. The fixture includes an extension.
        if (!registry->attributes("gauge").contains("percent"))
            return 3;
        if (!properties.setValue("spacing", "8.000000") || !properties.setValue("columns", "2"))
            return 11;
        layouts.setCurrentIndex(4);
        apply_layout.clicked.emit();
        canvas.selectPath({0});
        if (!properties.setValue("percent", "73"))
            return 4;
        canvas.selectPath({1});
        if (!properties.setValue("onClick", "device.save"))
            return 5;
        if (!designer.save(roundtrip))
            return 6;
        auto restored = aurora::UiResource::load(roundtrip);
        if (!restored || !registry->diagnostics(aurora::UiResource::serialize(restored->root())).empty() ||
            restored->root().attribute("layout") != "grid" ||
            restored->root().children.at(0).attribute("percent") != "73" ||
            restored->root().children.at(1).attribute("onClick") != "device.save")
            return 7;
        if (!canvas.enterRunMode())
            return 8;
        (void)window.renderToImage();
        if (canvas.children().empty())
            return 9;
        auto& panel = *canvas.children().back();
        auto& saveButton = dynamic_cast<aurora::Button&>(*panel.children()[1]);
        saveButton.clicked.emit();
        if (status.text() != "Event device.save" || saveButton.geometry().x <= 0)
            return 10;
        std::printf("%s", aurora::inspectWidgetTree(panel).c_str());
        return 0;
    }
    window.show();
    return application.run();
}

} // namespace

int main(int argc, char** argv) {
    try {
        return run(argc, argv);
    } catch (const std::exception& error) {
        std::fprintf(stderr, "designer_editor: %s\n", error.what());
        return 2;
    }
}
