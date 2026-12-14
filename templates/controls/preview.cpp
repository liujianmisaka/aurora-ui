#include <cstdio>
#include <cstdlib>
import std;
import aurora.core;
import aurora.ui;
import device.controls;

namespace ui = aurora;
namespace fs = std::filesystem;

namespace {
int check(ui::UiRegistry& registry) {
    auto form = ui::UiResource::parse(R"(panel
  endpointeditor name=one address=@{a} port=@{p} protocol=@{proto} onTest=test
  endpointeditor name=two address=@{b} port=@{q})")
                    .value();
    ui::FormSession session({{"a", "A"}, {"b", "B"}, {"p", "80"}, {"q", "443"}, {"proto", "tcp"}});
    auto fields = session.fields();
    auto target = std::make_shared<ui::CommandTarget>();
    auto router = std::make_shared<ui::CommandRouter>();
    router->setApplication(target);
    int tests = 0;
    target->add("test", [&] {
        ++tests;
        return true;
    });
    for (int i = 0; i < 8; ++i) {
        auto root = registry.buildLive(form.root(), fields, router).value();
        if (root->findByName("port") || fields->bindingCount() != 5) return 10;
        auto& a = dynamic_cast<device::EndpointEditor&>(*root->findByName("one"));
        auto& b = dynamic_cast<device::EndpointEditor&>(*root->findByName("two"));
        a.port().setText("70000");
        a.address().setText("edited");
        b.protocol().setCurrentIndex(1);
        a.protocol().setCurrentIndex(1);
        int writes = 0;
        auto writer = [&](const auto&) -> ui::Status {
            ++writes;
            return {};
        };
        if (session.apply(form.root(), writer, root.get()) || session.invalidControl() != "one" || writes ||
            fields->value("a") != "edited" || fields->value("proto") != "udp" || fields->set("proto", "unknown") ||
            b.address().text() != "B" || b.port().text() != "443")
            return 11;
        dynamic_cast<ui::Button&>(*a.findByName("test")).clicked.emit();
        if (tests != i + 1 || !session.reset() || a.port().text() != "80" || a.address().text() != "A") return 12;
        if (!session.apply(form.root(), writer, root.get()) || writes != 1) return 13;
        root.reset();
        if (fields->bindingCount()) return 14;
    }
    std::puts("PASS two endpoints, validation, private names, events, reset and detach");
    return 0;
}

int run(int argc, wchar_t** argv) {
    const auto dir = fs::absolute(argv[0]).parent_path();
    ui::UiRegistry registry;
    device::registerLibrary(registry, dir / "resources").value();
    if (argc < 2) return 2;
    const std::wstring_view mode(argv[1]);
    if (mode == L"--export-schema") return device::exportSchema(registry) ? 0 : 1;
    const bool live = mode == L"--live";
    if (!live) ::_putenv_s("AURORA_TEST_WINDOW_MODE", "background");
    ui::Application app("Control preview");
    if (mode == L"--self-test") return check(registry);
    if (argc != 3 || (!live && mode != L"--render")) return 2;
    const auto folder = fs::path(argv[2]);
    const auto form = ui::UiResource::load(folder / "draft.aurora.ui").value();
    std::ifstream data(folder / "fields.txt", std::ios::binary);
    ui::UiBindings bindings;
    std::string key, value;
    while (data >> std::quoted(key) >> std::quoted(value))
        bindings[key] = value;
    auto fields = std::make_shared<ui::UiBindingContext>(std::move(bindings));

    auto router = std::make_shared<ui::CommandRouter>();
    auto target = std::make_shared<ui::CommandTarget>();
    router->setApplication(target);
    std::ofstream trace(folder / "events.txt");
    auto scan = [&](auto&& self, const ui::UiNode& node) -> void {
        auto bind = [&](const std::string& id) {
            if (!id.empty() && !target->contains(id))
                target->add(id, [&, id] {
                    trace << id << std::endl;
                    return true;
                });
        };
        for (auto& [name, kind] : registry.attributes(node.type)) {
            if (kind == ui::UiAttributeKind::Command) bind(node.attribute(name));
            if ((name == "menus" || name == "actions") && node.has(name)) {
                auto rows = ui::parseUiRows(name, node.attribute(name)).value();
                for (auto& row : rows)
                    bind(row[name == "menus" ? 2 : 1]);
            }
        }
        for (const auto& child : node.children)
            self(self, child);
    };
    scan(scan, form.root());
    auto tree = registry.buildLive(form.root(), fields, router);
    if (!tree) throw std::runtime_error(tree.error().message);
    const auto width = std::stof(form.root().attribute("width", "640"));
    const auto height = std::stof(form.root().attribute("height", "420"));
    if (!(width >= 1 && width <= 8192 && height >= 1 && height <= 8192 && width * height <= 16000000))
        throw std::runtime_error("Invalid preview dimensions");
    ui::Window window({.title = "Control preview", .size = {width, height}, .minimumSize = {1, 1}});
    window.setCommandRouter(router);
    window.setContent(std::move(*tree));
    window.saveScreenshot(folder / "preview.png").value();
    std::ofstream(folder / "geometry.txt") << ui::inspectWidgetTree(window.content());
    if (!live) return 0;
    window.show();
    return app.run();
}
} // namespace

int wmain(int argc, wchar_t** argv) {
    try {
        return run(argc, argv);
    } catch (const std::exception& ex) {
        if (argc == 3 && (std::wstring_view(argv[1]) == L"--render" || std::wstring_view(argv[1]) == L"--live"))
            std::ofstream(fs::path(argv[2]) / "error.txt") << ex.what();
        std::fprintf(stderr, "%s\n", ex.what());
        return 1;
    }
}
