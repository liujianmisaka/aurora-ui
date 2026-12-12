import std;
import aurora;

int main(int argc, char** argv) {
    aurora::Application app("MyApp");
    aurora::Window window({.title = "MyApp", .size = {900.0f, 640.0f}});
    auto& label = window.content().emplaceChild<aurora::Label>("Hello");
    label.setGeometry({20, 20, 200, 32});
    if (argc == 2 && std::string_view(argv[1]) == "--self-test")
        return window.renderToImage().isNull() ? 1 : 0;
    window.show();
    return app.run();
}
