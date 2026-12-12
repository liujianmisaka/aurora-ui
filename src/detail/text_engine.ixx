export module aurora.ui:text_engine;

import std;
import aurora.core;
import :paint;

export namespace aurora::detail {

// Windows-native text layout/rendering engine used by Painter. It owns the
// DirectWrite factory and uses a Direct2D DC render target to composite text
// onto the painter's HDC. Returns nullopt from measure() when DirectWrite is
// unavailable so Painter can fall back to GDI+.
class TextEngine {
public:
    static TextEngine& instance();

    [[nodiscard]] bool available() const noexcept;
    [[nodiscard]] std::optional<Size> measure(std::string_view utf8_text, const Font& font,
                                              std::optional<float> max_width);
    [[nodiscard]] std::optional<float> lineHeight(const Font& font);
    [[nodiscard]] bool draw(void* native_dc, std::array<float, 6> transform, Rect clip,
                            Rect bounds, std::string_view utf8_text, const Font& font,
                            Color color, TextAlignment alignment, bool wrap, bool ellipsis);
    bool drawLayout(void* native_dc, std::array<float, 6> transform, Rect clip, Point origin,
                    void* layout, Color color, std::span<const TextStyleRange> styles);
    [[nodiscard]] bool fillRect(void* native_dc, std::array<float, 6> transform, Rect clip,
                                Rect rect, Color color);
    [[nodiscard]] bool drawRect(void* native_dc, std::array<float, 6> transform, Rect clip,
                                Rect rect, Color color, float width);
    [[nodiscard]] bool fillRoundedRect(void* native_dc, std::array<float, 6> transform, Rect clip,
                                       Rect rect, float radius, Color color);
    [[nodiscard]] bool drawRoundedRect(void* native_dc, std::array<float, 6> transform, Rect clip,
                                       Rect rect, float radius, Color color, float width);
    [[nodiscard]] bool drawLine(void* native_dc, std::array<float, 6> transform, Rect clip,
                                Point from, Point to, Color color, float width);
    [[nodiscard]] bool fillEllipse(void* native_dc, std::array<float, 6> transform, Rect clip,
                                   Rect rect, Color color);
    [[nodiscard]] bool drawEllipse(void* native_dc, std::array<float, 6> transform, Rect clip,
                                   Rect rect, Color color, float width);

private:
    TextEngine();
    ~TextEngine() = default;
    TextEngine(const TextEngine&) = delete;
    TextEngine& operator=(const TextEngine&) = delete;

    [[nodiscard]] std::wstring familyFor(const std::string& requested);
    [[nodiscard]] void* formatFor(const Font& font);
    [[nodiscard]] bool beginD2D(void* native_dc, std::array<float, 6> transform, Rect clip);
    [[nodiscard]] bool endD2D();

    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace aurora::detail
