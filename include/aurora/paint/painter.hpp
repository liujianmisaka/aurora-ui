#pragma once

#include <memory>
#include <optional>
#include <string_view>

#include "aurora/core/types.hpp"
#include "aurora/paint/font.hpp"
#include "aurora/paint/image.hpp"

namespace aurora {

// Measures text in DIPs without requiring a Painter. Useful for sizeHint().
// `max_width` triggers word wrapping and returns the wrapped size.
[[nodiscard]] Size measureText(std::string_view text, const Font& font,
                               std::optional<float> max_width = std::nullopt);
// Height of a single text line for the font, in DIPs.
[[nodiscard]] float textLineHeight(const Font& font);

// Vector path used for icons and custom shapes. Coordinates are in DIPs.
class Path {
public:
    struct Impl;

    Path();
    ~Path();
    Path(Path&&) noexcept;
    Path& operator=(Path&&) noexcept;
    Path(const Path&) = delete;
    Path& operator=(const Path&) = delete;

    Path& moveTo(Point point);
    Path& lineTo(Point point);
    Path& quadraticTo(Point control, Point end);
    Path& cubicTo(Point control1, Point control2, Point end);
    Path& addRoundedRect(Rect rect, float radius);
    Path& addCircle(Point center, float radius);
    Path& addEllipse(Rect rect);
    Path& close();

private:
    friend class Painter;
    std::unique_ptr<Impl> impl_;
};

// Immediate-mode drawing surface handed to Widget::paintEvent(). Coordinates
// are in DIPs and relative to the receiving widget. The clip stack is managed
// by the framework; save()/restore() must be balanced.
class Painter {
public:
    Painter(const Painter&) = delete;
    Painter& operator=(const Painter&) = delete;
    Painter(Painter&&) = delete;
    Painter& operator=(Painter&&) = delete;
    ~Painter();

    // State
    void save();
    void restore();
    void translate(Point offset);
    void translate(float dx, float dy);
    void clipRect(Rect rect);
    [[nodiscard]] Rect clipBounds() const;
    [[nodiscard]] float scale() const noexcept;

    // Fills and strokes
    void fillRect(Rect rect, Color color);
    void fillRoundedRect(Rect rect, float radius, Color color);
    void fillLinearGradient(Rect rect, Color from, Color to, Orientation orientation = Orientation::Vertical,
                            float radius = 0.0f);
    void drawRect(Rect rect, Color color, float width = 1.0f);
    void drawRoundedRect(Rect rect, float radius, Color color, float width = 1.0f);
    void drawLine(Point from, Point to, Color color, float width = 1.0f);
    void fillCircle(Point center, float radius, Color color);
    void fillEllipse(Rect rect, Color color);
    void drawEllipse(Rect rect, Color color, float width = 1.0f);
    void fillPath(const Path& path, Color color);
    void drawPath(const Path& path, Color color, float width = 1.0f);

    // Text. `ellipsis` only applies when wrapping is disabled.
    void drawText(Rect bounds, std::string_view text, const Font& font, Color color,
                  TextAlignment alignment = {}, bool wrap = false, bool ellipsis = true);
    [[nodiscard]] Size measureText(std::string_view text, const Font& font,
                                   std::optional<float> max_width = std::nullopt) const;
    [[nodiscard]] float lineHeight(const Font& font) const;

    // Images
    void drawImage(Rect bounds, const Image& image, bool smooth = true);
    void drawImage(Rect bounds, const Image& image, Rect source, bool smooth = true);

private:
    friend class Window;
    struct Impl;

    Painter(void* native_graphics, float scale);
    std::unique_ptr<Impl> impl_;
};

}  // namespace aurora

