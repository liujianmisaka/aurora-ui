// Minimal facade consumer: only `import aurora;` and `Aurora::aurora`.
import aurora;

int main() {
    aurora::Application application("Aurora minimal consumer");
    aurora::WindowOptions options{
        .title = "Minimal",
        .size = {240.0f, 120.0f},
        .minimumSize = {120.0f, 80.0f},
        .resizable = false,
        .centered = false,
        .toolWindow = true,
    };
    aurora::Window window(options);
    window.content().emplaceChild<aurora::Label>("library consumer");
    return window.renderToImage(1.0f).isNull() ? 1 : 0;
}
