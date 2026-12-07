// Aurora UI designer preview: builds a form from a small text resource.
//
// Resource format (one control per line):
//   window "Title" width height
//   label "Text" x y width height
//   textbox "Text" x y width height
//   button "Text" x y width height
#include <cstdio>

import std;
import aurora;

namespace {

struct ControlSpec {
    std::string type;
    std::string text;
    float x = 0.0f;
    float y = 0.0f;
    float width = 0.0f;
    float height = 0.0f;
};

std::string unquote(std::string_view text) {
    const std::size_t first = text.find('"');
    if (first == std::string_view::npos) {
        return std::string(text);
    }
    const std::size_t last = text.find('"', first + 1);
    return std::string(text.substr(first + 1, last == std::string_view::npos ? text.size() - first - 1
                                                                            : last - first - 1));
}

std::vector<ControlSpec> parse(std::string_view source) {
    std::vector<ControlSpec> result;
    std::size_t position = 0;
    while (position <= source.size()) {
        const std::size_t end = source.find('\n', position);
        const std::string_view line =
            source.substr(position, end == std::string_view::npos ? source.size() - position
                                                                 : end - position);
        std::istringstream stream{std::string(line)};
        std::string type;
        if (!(stream >> type) || type.empty() || type[0] == '#') {
            if (end == std::string_view::npos) {
                break;
            }
            position = end + 1;
            continue;
        }
        const std::size_t quote_start = line.find('"');
        const std::size_t quote_end = quote_start == std::string_view::npos
                                          ? std::string_view::npos
                                          : line.find('"', quote_start + 1);
        ControlSpec spec;
        spec.type = type;
        spec.text = quote_start == std::string_view::npos
                        ? std::string()
                        : unquote(line.substr(quote_start, quote_end - quote_start + 1));
        std::istringstream numbers{std::string(
            quote_end == std::string_view::npos ? std::string_view() : line.substr(quote_end + 1))};
        numbers >> spec.x >> spec.y >> spec.width >> spec.height;
        result.push_back(std::move(spec));
        if (end == std::string_view::npos) {
            break;
        }
        position = end + 1;
    }
    return result;
}

int run(int argc, char** argv) {
    std::filesystem::path form_path = "examples/designer_preview/form.aurora.ui";
    std::filesystem::path screenshot;
    for (int index = 1; index < argc; ++index) {
        const std::string_view argument = argv[index];
        if (argument == "--form" && index + 1 < argc) {
            form_path = argv[++index];
        } else if (argument == "--screenshot" && index + 1 < argc) {
            screenshot = argv[++index];
        }
    }
    std::ifstream stream(form_path, std::ios::binary);
    if (!stream) {
        std::fprintf(stderr, "cannot open form resource '%s'\n", form_path.string().c_str());
        return 1;
    }
    const std::string source((std::istreambuf_iterator<char>(stream)),
                             std::istreambuf_iterator<char>());
    const std::vector<ControlSpec> controls = parse(source);
    if (controls.empty()) {
        std::fprintf(stderr, "empty form resource '%s'\n", form_path.string().c_str());
        return 1;
    }

    aurora::Application application("Aurora UI Designer Preview");
    aurora::Window window(aurora::WindowOptions{
        .title = controls.front().type == "window" ? controls.front().text : "Designer Preview",
        .size = {controls.front().type == "window" ? controls.front().width : 640.0f,
                 controls.front().type == "window" ? controls.front().height : 420.0f},
        .minimumSize = {320.0f, 240.0f},
        .resizable = true,
        .centered = true,
    });
    auto& root = window.content();
    for (std::size_t index = 0; index < controls.size(); ++index) {
        const ControlSpec& control = controls[index];
        if (control.type == "window") {
            continue;
        }
        aurora::Widget* widget = nullptr;
        if (control.type == "label") {
            auto& label = root.emplaceChild<aurora::Label>(control.text);
            widget = &label;
        } else if (control.type == "textbox") {
            auto& box = root.emplaceChild<aurora::TextBox>(control.text);
            widget = &box;
        } else if (control.type == "button") {
            auto& button = root.emplaceChild<aurora::Button>(control.text);
            widget = &button;
        }
        if (widget != nullptr) {
            widget->setGeometry({control.x, control.y, control.width, control.height});
        }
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
    return run(argc, argv);
}
