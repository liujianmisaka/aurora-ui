import std;
import aurora;

int main() {
    aurora::Application application("Aurora Hello");
    aurora::WindowOptions options{
        .title = "Aurora Hello",
        .size = {480.0f, 260.0f},
        .minimumSize = {320.0f, 200.0f},
        .resizable = true,
        .centered = true,
    };
    aurora::Window window(options);
    auto& label = window.content().emplaceChild<aurora::Label>("Hello from Aurora UI");
    label.setGeometry({24.0f, 24.0f, 400.0f, 32.0f});
    auto& button = window.content().emplaceChild<aurora::Button>("Close");
    button.setGeometry({24.0f, 72.0f, 120.0f, 32.0f});
    button.clicked.connect([&window] { window.close(); });
    window.show();
    return application.run();
}
