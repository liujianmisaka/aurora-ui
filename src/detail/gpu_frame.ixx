export module aurora.ui:gpu_frame;

import std;
import aurora.core;
import :paint;

export namespace aurora::detail {

class D2DFrameRenderer {
public:
    static D2DFrameRenderer& instance();
    // Releases D2D/DWrite/WIC resources; must run before GDI+/COM shutdown.
    static void shutdown();

    [[nodiscard]] bool begin(int width, int height);
    [[nodiscard]] bool setState(std::array<float, 6> transform, Rect clip);
    [[nodiscard]] bool end(void* native_dc, Rect dirty);
    [[nodiscard]] bool fillRect(Rect rect, Color color);
    [[nodiscard]] bool drawRect(Rect rect, Color color, float width);
    [[nodiscard]] bool fillRoundedRect(Rect rect, float radius, Color color);
    [[nodiscard]] bool drawRoundedRect(Rect rect, float radius, Color color, float width);
    [[nodiscard]] bool drawLine(Point from, Point to, Color color, float width);
    [[nodiscard]] bool fillEllipse(Rect rect, Color color);
    [[nodiscard]] bool drawEllipse(Rect rect, Color color, float width);
    [[nodiscard]] bool drawText(Rect bounds, std::string_view utf8_text, const Font& font,
                                Color color, TextAlignment alignment, bool wrap, bool ellipsis);
    [[nodiscard]] bool fillLinearGradient(Rect rect, Color from, Color to,
                                          Orientation orientation, float radius);
    [[nodiscard]] bool fillPath(std::span<const Point> points,
                                std::span<const std::uint8_t> types, Color color);
    [[nodiscard]] bool drawPath(std::span<const Point> points,
                                std::span<const std::uint8_t> types, Color color, float width);
    [[nodiscard]] bool drawImage(Rect bounds, int width, int height, const void* pixels,
                                 int stride, bool smooth);

private:
    D2DFrameRenderer();
    ~D2DFrameRenderer() = default;
    D2DFrameRenderer(const D2DFrameRenderer&) = delete;
    D2DFrameRenderer& operator=(const D2DFrameRenderer&) = delete;

    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace aurora::detail
