#include <memory>
#include <string>

import aurora;

// Aurora UI module consumer example: no textual aurora includes and no
// <windows.h>, only C++ modules.

int main() {
    aurora::Application application;
    aurora::Window window;
    window.setTitle("Aurora UI - module demo");
    window.setSize({640.0f, 400.0f});

    auto content = std::make_unique<aurora::Panel>();
    content->setPadding(aurora::Insets::all(16.0f));

    auto label = std::make_unique<aurora::Label>();
    label->setText("Hello from `import aurora;`");
    content->addChild(std::move(label));

    window.setContent(std::move(content));
    window.show();
    return application.run();
}
