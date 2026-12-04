#include <windows.h>
#include <cstdio>
#include <memory>
#include <string>

import aurora;

// Aurora UI "hello" example: minimal window with a custom painted widget.



namespace {

class HelloContent : public aurora::Widget {
public:
    HelloContent() : Widget("HelloContent") {}

    aurora::Size sizeHint() const override { return {960.0f, 640.0f}; }

    void paintEvent(aurora::PaintEvent& event) override {
        aurora::Painter& painter = event.painter();
        const aurora::Theme& theme = this->theme();
        const aurora::Rect area = rect();

        painter.fillLinearGradient(area, theme.palette.window, theme.palette.surfaceAlt,
                                   aurora::Orientation::Vertical);

        const aurora::Rect card = area.deflated(aurora::Insets::all(80.0f));
        painter.fillRoundedRect(card, 18.0f, theme.palette.surface);
        painter.drawRoundedRect(card, 18.0f, theme.palette.border, 1.0f);

        aurora::Path logo;
        logo.addCircle({card.center().x, card.center().y - 70.0f}, 40.0f);
        painter.fillPath(logo, theme.palette.accent);

        aurora::TextAlignment centered{aurora::TextHAlign::Center, aurora::TextVAlign::Middle};
        aurora::Rect title_rect{card.x, card.center().y - 10.0f, card.width, 64.0f};
        painter.drawText(title_rect, "Aurora UI", theme.fonts.heading, theme.palette.text, centered);
        aurora::Rect subtitle_rect{card.x, card.center().y + 40.0f, card.width, 48.0f};
        painter.drawText(subtitle_rect, "C++23 Windows UI toolkit — hello, world!", theme.fonts.body,
                         theme.palette.textSecondary, centered);
    }
};

}  // namespace

int WINAPI wWinMain(HINSTANCE /*instance*/, HINSTANCE /*previous*/, PWSTR /*command_line*/, int /*show*/) {
    try {
        aurora::Application application("Aurora Hello");
        aurora::Window window(aurora::WindowOptions{
            .title = "Aurora UI — Hello",
            .size = {960.0f, 640.0f},
            .minimumSize = {640.0f, 480.0f},
            .resizable = true,
            .centered = true,
        });
        window.setContent(std::make_unique<HelloContent>());
        window.show();
        return application.run();
    } catch (const std::exception& error) {
        std::fprintf(stderr, "hello failed: %s\n", error.what());
        MessageBoxA(nullptr, error.what(), "Aurora UI — error", MB_OK | MB_ICONERROR);
        return 1;
    }
}

