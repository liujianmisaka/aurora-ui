// Aurora UI public module partition: Font/Image/Path/Painter.
export module aurora.ui:paint;

import std;
import aurora.core;

export {
// ===== paint/font.hpp =====

namespace aurora {



namespace detail {

struct FontData;

}



// A value-type font description. Sizes are in DIPs (1/96 inch). The native

// GDI+ font is created lazily on first use and shared between copies.

class Font {

public:

    Font();

    explicit Font(std::string family, float size_dip = 14.0f, FontWeight weight = FontWeight::Normal,

                  bool italic = false);



    [[nodiscard]] const std::string& family() const noexcept;

    [[nodiscard]] float size() const noexcept;

    [[nodiscard]] FontWeight weight() const noexcept;

    [[nodiscard]] bool italic() const noexcept;



    [[nodiscard]] Font withSize(float size_dip) const;

    [[nodiscard]] Font withWeight(FontWeight weight) const;

    [[nodiscard]] Font withItalic(bool italic) const;



    [[nodiscard]] bool operator==(const Font& other) const noexcept;

    [[nodiscard]] bool operator!=(const Font& other) const noexcept { return !(*this == other); }



    // Default UI font: "Segoe UI" at 14 DIP (falls back through

    // "Microsoft YaHei UI" -> "Arial" when the family is unavailable).

    [[nodiscard]] static Font systemUi(float size_dip = 14.0f);



    // Framework internal: native GDI+ font pointer. Never use from application

    // code; exposed only so the platform painter can stay header-clean.

    [[nodiscard]] void* nativeFontHandle() const;



private:

    friend class Painter;



    std::shared_ptr<detail::FontData> data_;

};



}  // namespace aurora



// ===== paint/image.hpp =====

namespace aurora {



namespace detail {

struct ImageData;

struct D2DRendererImpl;

}



// Immutable bitmap. Loading is the only fallible part; drawing never fails.

class Image {

public:

    Image() = default;



    [[nodiscard]] static Result<Image> loadFromFile(const std::filesystem::path& file);

    // Blank transparent image; useful for render targets and tests.

    [[nodiscard]] static Image create(int width, int height);



    [[nodiscard]] bool isNull() const noexcept { return !data_; }

    [[nodiscard]] Size size() const noexcept;

    // Pixel access for tests/inspection. Coordinates are in image pixels.

    [[nodiscard]] Color pixelAt(int x, int y) const;

    // Bulk RGB read (row-major, 3 bytes per pixel) for export paths. Transparent
    // pixels are composited over white so the result is always opaque.
    [[nodiscard]] Result<std::vector<std::uint8_t>> copyRgbPixels() const;



    [[nodiscard]] Status savePng(const std::filesystem::path& file) const;

    // Framework internal: native GDI+ bitmap pointer (as void*). Never use from

    // application code; exposed so the window backend can render into an Image

    // without leaking <gdiplus.h> into public modules.

    [[nodiscard]] void* nativeBitmapHandle() noexcept;



private:

    friend class Painter;

    friend class Window;

    explicit Image(std::shared_ptr<detail::ImageData> data) : data_(std::move(data)) {}



    std::shared_ptr<detail::ImageData> data_;

};



}  // namespace aurora



// ===== paint/painter.hpp =====

namespace aurora {



// Measures text in DIPs without requiring a Painter. Useful for sizeHint().

// `max_width` triggers word wrapping and returns the wrapped size.

[[nodiscard]] Size measureText(std::string_view text, const Font& font,

                               std::optional<float> max_width = std::nullopt);

// Height of a single text line for the font, in DIPs.

[[nodiscard]] float textLineHeight(const Font& font);



// Vector path used for icons and custom shapes. Coordinates are in DIPs.

struct D2DRendererImpl;

struct GpuAdapterInfo {
    std::string name;
    std::uint64_t dedicated_video_memory = 0;
    std::uint64_t shared_system_memory = 0;
    bool software = false;
};

[[nodiscard]] std::vector<GpuAdapterInfo> enumerateGpuAdapters();

// Direct2D HwndRenderTarget vector/text renderer for custom GPU-drawn
// surfaces. Coordinates are physical pixels; colors are straight alpha.
class D2DRenderer final {
public:
    D2DRenderer();
    ~D2DRenderer();

    D2DRenderer(const D2DRenderer&) = delete;
    D2DRenderer& operator=(const D2DRenderer&) = delete;

    [[nodiscard]] bool begin(void* hwnd, Size pixel_size);

    // Offscreen WIC-backed target used for compositor/widget snapshots.
    [[nodiscard]] bool beginOffscreen(Size pixel_size);
    [[nodiscard]] Image toImage();

    void end();

    [[nodiscard]] bool isValid() const noexcept;

    void clear(Color color);
    void fillRect(Rect rect, Color color);
    void drawRect(Rect rect, Color color, float width = 1.0f);
    void drawLine(Point from, Point to, Color color, float width = 1.0f);
    void drawText(Rect rect, std::string_view text, Color color, float font_size = 14.0f,
                  TextAlignment alignment = {});

    struct TextDrawRun {
        std::string_view text;
        Color color;
        bool bold = false;
        bool italic = false;
    };

    // Draws styled runs with a DirectWrite text layout (bidi/complex shaping).
    void drawRichText(Rect rect, std::span<const TextDrawRun> runs,
                      TextDirection direction = TextDirection::Auto, float font_size = 14.0f);

private:
    std::unique_ptr<D2DRendererImpl> impl_;
};

struct D2DCompositorImpl;

// D2D 1.1 device-context compositor with an effect graph (currently Gaussian
// blur). Used for hardware-accelerated window/widget effects.
class D2DCompositor final {
public:
    D2DCompositor();
    ~D2DCompositor();

    D2DCompositor(const D2DCompositor&) = delete;
    D2DCompositor& operator=(const D2DCompositor&) = delete;

    [[nodiscard]] bool begin(Size pixel_size);
    void end();
    [[nodiscard]] bool isValid() const noexcept;

    void clear(Color color);
    void fillRect(Rect rect, Color color);
    void drawRect(Rect rect, Color color, float width = 1.0f);

    // Composites an Image onto the current target (premultiplied BGRA).
    void drawImage(Rect bounds, const Image& image, float opacity = 1.0f);

    // Applies a Gaussian blur to the current target through a D2D effect graph.
    [[nodiscard]] bool applyGaussianBlur(float standard_deviation);

    [[nodiscard]] Image toImage();

private:
    std::unique_ptr<D2DCompositorImpl> impl_;
};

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



// Layout indices are UTF-16 code units, like the plain text editors.
// Selection endpoints and hits are snapped to extended grapheme boundaries.
struct TextStyleRange {
    int start = 0;
    int length = 0;
    bool bold = false;
    bool italic = false;
    std::optional<Color> color;
};

class TextLayout {
public:
    TextLayout(std::string_view text, const Font& font, float width,
               TextDirection direction = TextDirection::Auto, bool wrap = false,
               TextHAlign alignment = TextHAlign::Left, std::span<const TextStyleRange> styles = {});
    [[nodiscard]] bool valid() const noexcept;
    [[nodiscard]] Size size() const noexcept;
    [[nodiscard]] std::string family() const;
    [[nodiscard]] bool systemFallback() const noexcept;
    [[nodiscard]] int hitTest(Point local) const;
    [[nodiscard]] Rect caretRect(int offset) const;
    [[nodiscard]] int visualNeighbor(int offset, bool right) const;
    [[nodiscard]] std::vector<Rect> selectionRects(int start, int end) const;
private:
    friend class Painter;
    struct Impl;
    std::shared_ptr<Impl> impl_;
    [[nodiscard]] void* native() const;
    [[nodiscard]] std::span<const TextStyleRange> styles() const;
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



    bool drawLayout(Point origin, const TextLayout& layout, Color color);

    // Text. `ellipsis` only applies when wrapping is disabled.

    void drawText(Rect bounds, std::string_view text, const Font& font, Color color,

                  TextAlignment alignment = {}, bool wrap = false, bool ellipsis = true);

    [[nodiscard]] Size measureText(std::string_view text, const Font& font,

                                   std::optional<float> max_width = std::nullopt) const;

    [[nodiscard]] float lineHeight(const Font& font) const;



    // Images

    void drawImage(Rect bounds, const Image& image, bool smooth = true);

    void drawImage(Rect bounds, const Image& image, Rect source, bool smooth = true);

    // Draws with a uniform opacity multiplier in [0, 1].
    void drawImage(Rect bounds, const Image& image, float opacity, bool smooth = true);



private:

    friend class Window;
    friend class PaintLayer;

    struct Impl;



    Painter(void* native_graphics, float scale, bool direct2d_text = false, int target_width = 0,

            int target_height = 0, Rect dirty = {});

    std::unique_ptr<Impl> impl_;

};



// Retained drawing commands own their strings and preserve submission order.
class DisplayList {
public:
    DisplayList() = default;
    DisplayList(const DisplayList&) = delete;
    DisplayList& operator=(const DisplayList&) = delete;
    void fillRect(Rect bounds, Color color);
    void drawRect(Rect bounds, Color color, float width = 1);
    void drawLine(Point from, Point to, Color color, float width = 1);
    void drawText(Rect bounds, std::string text, Color color, float size = 14, TextAlignment align = {});
    void replay(Painter& painter) const;
    void replay(D2DRenderer& renderer) const;
    void clear() { commands_.clear(); ++revision_; }
    [[nodiscard]] std::size_t count() const noexcept { return commands_.size(); }
    [[nodiscard]] std::uint64_t revision() const noexcept { return revision_; }
private:
    struct Fill { Rect bounds; Color color; };
    struct Stroke { Rect bounds; Color color; float width; };
    struct Line { Point from, to; Color color; float width; };
    struct Text { Rect bounds; std::string text; Color color; float size; TextAlignment align; };
    template<class Target> void play(Target& target) const;
    std::vector<std::variant<Fill, Stroke, Line, Text>> commands_;
    std::uint64_t revision_ = 0;
};

struct LayerStats {
    std::uint64_t builds = 0, hits = 0, bypasses = 0, bytes = 0;
};

class PaintLayer {
public:
    [[nodiscard]] DisplayList& commands() noexcept { return commands_; }
    [[nodiscard]] LayerStats stats() const noexcept { return stats_; }
    void draw(Painter& painter, Rect bounds);
    void invalidate() noexcept;
    void setByteLimit(std::uint64_t bytes) noexcept;
private:
    DisplayList commands_;
    LayerStats stats_;
    Image cache_;
    std::uint64_t limit_ = 16ull * 1024 * 1024;
    std::uint64_t revision_ = 0;
    float scale_ = 0;
};

}  // namespace aurora

}  // export






