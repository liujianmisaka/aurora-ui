// Shared/static facade behavior smoke: create a real widget tree, render it,
// and build a declarative UI resource through the public module only.
import aurora;
import aurora.abi;

int main() {
    if (!aurora::abi::aurora_abi_compatible(2)) {
        return 1;
    }
    aurora::Application application("Aurora consumer behavior");
    aurora::WindowOptions options{
        .title = "Consumer behavior",
        .size = {320.0f, 200.0f},
        .minimumSize = {160.0f, 120.0f},
        .resizable = false,
        .centered = false,
        .toolWindow = true,
    };
    aurora::Window window(options);
    auto& root = window.content();
    auto& panel = root.emplaceChild<aurora::Panel>();
    panel.setGeometry({0.0f, 0.0f, 320.0f, 200.0f});
    panel.setBackgroundRole(aurora::ColorRole::Window);
    auto& label = panel.emplaceChild<aurora::Label>("shared behavior");
    label.setGeometry({20.0f, 20.0f, 200.0f, 24.0f});
    auto& button = panel.emplaceChild<aurora::Button>("OK");
    button.setGeometry({20.0f, 60.0f, 80.0f, 32.0f});
    const aurora::Image image = window.renderToImage(1.0f);
    if (image.isNull()) {
        return 2;
    }

    auto resource = aurora::UiResource::parse(
        "panel name=root width=200 height=80\n"
        "  label text=Bound x=10 y=10 width=120 height=24\n");
    if (!resource.has_value()) {
        return 3;
    }
    auto built = aurora::UiBuilder::build(resource->root(), {{"title", "unused"}});
    if (!built.has_value()) {
        return 4;
    }
    if ((*built)->className() != "Panel") {
        return 5;
    }
    return 0;
}
