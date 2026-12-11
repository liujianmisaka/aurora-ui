// Component consumer: core + ui only, no facade, no optional modules.
import aurora.core;
import aurora.ui;

int main() {
    aurora::Application application("Aurora component consumer");
    aurora::WindowOptions options{
        .title = "Components",
        .size = {200.0f, 100.0f},
        .minimumSize = {120.0f, 80.0f},
        .resizable = false,
        .centered = false,
        .toolWindow = true,
    };
    aurora::Window window(options);
    window.content().emplaceChild<aurora::Label>("core + ui");
    const aurora::Rect bounds{0.0f, 0.0f, 10.0f, 10.0f};
    return bounds.isEmpty() || window.renderToImage(1.0f).isNull() ? 1 : 0;
}
