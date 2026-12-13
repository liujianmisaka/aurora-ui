// Aurora UI designer preview: builds a form from a declarative .aurora.ui file
// using the runtime resource parser and UiBuilder.
#include <cstdio>

import std;
import aurora;
#include "preview_data.inc"

namespace {

int run(int argc, char** argv) {
    std::filesystem::path form_path = "samples/apps/designer_preview/form.aurora.ui";
    auto registry = aurora::desktopRegistry();
    bool inspect = false;
    std::filesystem::path screenshot;
    for (int index = 1; index < argc; ++index) {
        const std::string_view argument = argv[index];
        if (argument == "--form" && index + 1 < argc) {
            form_path = argv[++index];
        } else if (argument == "--inspect") {
            inspect = true;
        } else if (argument == "--schema-dir" && index + 1 < argc) {
            if (auto ok = registry.discoverSchemas(argv[++index]); !ok) throw std::runtime_error(ok.error().message);
        } else if (argument == "--screenshot" && index + 1 < argc) {
            screenshot = argv[++index];
        }
    }

    const aurora::Result<aurora::UiResource> resource = aurora::UiResource::load(form_path);
    if (!resource) {
        std::fprintf(stderr, "cannot parse form resource '%s': %s\n", form_path.string().c_str(),
                     resource.error().message.c_str());
        return 1;
    }
    const auto data = previewData(form_path);
    PreviewSession session(registry, resource->root(), data);
    auto root = registry.buildLive(resource->root(), session.fields, session.router);
    if (!root) {
        std::fprintf(stderr, "cannot build form resource: %s\n", root.error().message.c_str());
        return 1;
    }

    aurora::Application application("Aurora UI Designer Preview");
    aurora::WindowOptions options{
        .title = resource->root().attribute("title", "Designer Preview"),
        .size = formSize(resource->root(), data),
        .minimumSize = {1, 1},
        .resizable = true,
        .centered = true,
    };
    aurora::Window window(options);
    window.setCommandRouter(session.router);
    window.setContent(std::move(*root));

    if (inspect) {
        (void)window.renderToImage();
        std::printf("%s", aurora::inspectWidgetTree(window.content()).c_str());
        if (screenshot.empty()) return 0;
    }
    if (!screenshot.empty()) {
        std::error_code error;
        std::filesystem::create_directories(screenshot.parent_path(), error);
        const aurora::Status status = window.saveScreenshot(screenshot);
        if (!status) {
            std::fprintf(stderr, "screenshot failed: %s\n", status.error().message.c_str());
            return 1;
        }
        std::printf("designer preview written to %s\n", screenshot.string().c_str());
        return 0;
    }
    window.show();
    return application.run();
}

}  // namespace

int main(int argc, char** argv) {
    try {
        return run(argc, argv);
    } catch (const std::exception& error) {
        std::fprintf(stderr, "designer_preview: %s\n", error.what());
        return 2;
    }
}
