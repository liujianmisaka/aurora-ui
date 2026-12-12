// Aurora module implementation unit: defines exported entities of module aurora.
module;

#include <windows.h>
#include <objidl.h>
#include <gdiplus.h>
#include <dwmapi.h>
#include <windowsx.h>
#include <shellapi.h>
#include <uxtheme.h>
#include <imm.h>
#include <objbase.h>

module aurora.ui;

import std;
import :internal;


namespace aurora {

namespace {

constexpr float kClipInfinity = 1.0e7f;

void appendRoundedRect(Gdiplus::GraphicsPath& path, Rect rect, float radius) {
    const float max_radius = std::max(0.0f, std::min(rect.width, rect.height) * 0.5f);
    radius = std::max(0.0f, std::min(radius, max_radius));
    if (radius <= 0.0f) {
        path.AddRectangle(detail::toRectF(rect));
        return;
    }
    const float diameter = radius * 2.0f;
    path.AddArc(rect.x, rect.y, diameter, diameter, 180.0f, 90.0f);
    path.AddArc(rect.x + rect.width - diameter, rect.y, diameter, diameter, 270.0f, 90.0f);
    path.AddArc(rect.x + rect.width - diameter, rect.y + rect.height - diameter, diameter, diameter, 0.0f, 90.0f);
    path.AddArc(rect.x, rect.y + rect.height - diameter, diameter, diameter, 90.0f, 90.0f);
    path.CloseFigure();
}

[[nodiscard]] Gdiplus::Font* nativeFontOf(const Font& font) {
    return static_cast<Gdiplus::Font*>(font.nativeFontHandle());
}

void extractPathData(const Gdiplus::GraphicsPath& gdi_path, std::vector<Point>& points,
                     std::vector<std::uint8_t>& types) {
    const int count = gdi_path.GetPointCount();
    if (count <= 0) {
        return;
    }
    std::vector<Gdiplus::PointF> gdi_points(static_cast<std::size_t>(count));
    std::vector<BYTE> gdi_types(static_cast<std::size_t>(count));
    if (gdi_path.GetPathPoints(gdi_points.data(), count) != Gdiplus::Ok ||
        gdi_path.GetPathTypes(gdi_types.data(), count) != Gdiplus::Ok) {
        return;
    }
    points.reserve(gdi_points.size());
    types.reserve(gdi_types.size());
    for (std::size_t index = 0; index < gdi_points.size(); ++index) {
        points.push_back(Point{gdi_points[index].X, gdi_points[index].Y});
        types.push_back(static_cast<std::uint8_t>(gdi_types[index]));
    }
}

[[nodiscard]] Gdiplus::StringAlignment horizontalAlignment(TextHAlign alignment) {
    switch (alignment) {
        case TextHAlign::Left:
            return Gdiplus::StringAlignmentNear;
        case TextHAlign::Center:
            return Gdiplus::StringAlignmentCenter;
        case TextHAlign::Right:
            return Gdiplus::StringAlignmentFar;
    }
    return Gdiplus::StringAlignmentNear;
}

[[nodiscard]] Gdiplus::StringAlignment verticalAlignment(TextVAlign alignment) {
    switch (alignment) {
        case TextVAlign::Top:
            return Gdiplus::StringAlignmentNear;
        case TextVAlign::Middle:
            return Gdiplus::StringAlignmentCenter;
        case TextVAlign::Bottom:
            return Gdiplus::StringAlignmentFar;
    }
    return Gdiplus::StringAlignmentCenter;
}

// ---------------------------------------------------------------------------
// Process/thread caches. They are heap allocated and intentionally never
// destroyed by static/thread-local destructors: GDI+ objects must be released
// before GdiplusShutdown, otherwise process teardown is undefined. Application
// calls detail::clearPainterCaches() before shutting GDI+ down.
// ---------------------------------------------------------------------------

struct MeasurementSurface {
    std::unique_ptr<Gdiplus::Bitmap> bitmap;
    std::unique_ptr<Gdiplus::Graphics> graphics;
};

MeasurementSurface*& measurementSurfaceSlot() {
    static MeasurementSurface* surface = nullptr;
    return surface;
}

[[nodiscard]] Gdiplus::Graphics* measurementGraphics() {
    MeasurementSurface*& surface = measurementSurfaceSlot();
    if (surface == nullptr) {
        surface = new MeasurementSurface();
        surface->bitmap = std::make_unique<Gdiplus::Bitmap>(2, 2, PixelFormat32bppPARGB);
        surface->graphics = std::make_unique<Gdiplus::Graphics>(surface->bitmap.get());
        surface->graphics->SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAliasGridFit);
    }
    return surface->graphics.get();
}

void rawMeasureText(Gdiplus::Graphics& graphics, std::wstring_view wide, Gdiplus::Font& native,
                    std::optional<float> max_width, Gdiplus::RectF& box) {
    Gdiplus::StringFormat format;
    format.SetHotkeyPrefix(Gdiplus::HotkeyPrefixNone);
    if (max_width.has_value()) {
        format.SetTrimming(Gdiplus::StringTrimmingNone);
        const Gdiplus::RectF layout(0.0f, 0.0f, std::max(*max_width, 1.0f), 1.0e7f);
        graphics.MeasureString(wide.data(), static_cast<INT>(wide.size()), &native, layout, &format, &box);
    } else {
        format.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap | Gdiplus::StringFormatFlagsNoClip);
        graphics.MeasureString(wide.data(), static_cast<INT>(wide.size()), &native, Gdiplus::PointF(0.0f, 0.0f),
                               &format, &box);
    }
}

struct TextMeasureKey {
    std::string family;
    float size = 0.0f;
    int weight = 0;
    bool italic = false;
    std::string text;
    bool constrained = false;
    float max_width = 0.0f;

    [[nodiscard]] bool operator==(const TextMeasureKey& other) const noexcept {
        return size == other.size && weight == other.weight && italic == other.italic &&
               constrained == other.constrained && max_width == other.max_width && family == other.family &&
               text == other.text;
    }
};

struct TextMeasureHash {
    [[nodiscard]] std::size_t operator()(const TextMeasureKey& key) const noexcept {
        std::size_t seed = std::hash<std::string>{}(key.family);
        auto combine = [&seed](std::size_t value) {
            seed ^= value + 0x9e3779b97f4a7c15ULL + (seed << 6U) + (seed >> 2U);
        };
        combine(std::hash<float>{}(key.size));
        combine(std::hash<int>{}(key.weight));
        combine(std::hash<bool>{}(key.italic));
        combine(std::hash<std::string>{}(key.text));
        combine(std::hash<bool>{}(key.constrained));
        combine(std::hash<float>{}(key.max_width));
        return seed;
    }
};

struct MeasureCache {
    std::unordered_map<TextMeasureKey, Size, TextMeasureHash> entries;
    // Cheap admission filter: a text must be measured at least twice before a
    // full key is stored. One-shot strings (the common case for layout passes)
    // therefore pay no key construction/copy cost.
    std::unordered_set<std::size_t> seen;
};

// Hash without constructing the full key (no string copies).
[[nodiscard]] std::size_t quickMeasureHash(const Font& font, std::string_view text,
                                           std::optional<float> max_width) noexcept {
    std::size_t seed = std::hash<std::string_view>{}(font.family());
    auto combine = [&seed](std::size_t value) {
        seed ^= value + 0x9e3779b97f4a7c15ULL + (seed << 6U) + (seed >> 2U);
    };
    combine(std::hash<float>{}(font.size()));
    combine(std::hash<int>{}(static_cast<int>(font.weight())));
    combine(std::hash<bool>{}(font.italic()));
    combine(std::hash<std::string_view>{}(text));
    combine(std::hash<bool>{}(max_width.has_value()));
    combine(std::hash<float>{}(max_width.value_or(0.0f)));
    return seed;
}

MeasureCache*& measureCacheSlot() {
    static thread_local MeasureCache* cache = nullptr;
    return cache;
}

[[nodiscard]] MeasureCache& measureCache() {
    MeasureCache*& cache = measureCacheSlot();
    if (cache == nullptr) {
        cache = new MeasureCache();
    }
    return *cache;
}

[[nodiscard]] std::optional<TextMeasureKey> makeMeasureKey(const Font& font, std::string_view text,
                                                          std::optional<float> max_width) {
    if (text.size() > 128) {
        return std::nullopt;
    }
    TextMeasureKey key;
    key.family = font.family();
    key.size = font.size();
    key.weight = static_cast<int>(font.weight());
    key.italic = font.italic();
    key.text.assign(text);
    key.constrained = max_width.has_value();
    key.max_width = max_width.value_or(0.0f);
    return key;
}

[[nodiscard]] std::optional<Size> findMeasureCache(const TextMeasureKey& key) {
    const auto& entries = measureCache().entries;
    const auto iterator = entries.find(key);
    if (iterator == entries.end()) {
        return std::nullopt;
    }
    return iterator->second;
}

void insertMeasureCache(TextMeasureKey key, Size size) {
    MeasureCache& cache = measureCache();
    if (cache.entries.size() > 2048) {
        cache.entries.clear();
    }
    cache.entries.emplace(std::move(key), size);
}

struct RoundedRectKey {
    std::int32_t x = 0;
    std::int32_t y = 0;
    std::int32_t width = 0;
    std::int32_t height = 0;
    std::int32_t radius = 0;

    [[nodiscard]] bool operator==(const RoundedRectKey&) const noexcept = default;
};

struct RoundedRectHash {
    [[nodiscard]] std::size_t operator()(const RoundedRectKey& key) const noexcept {
        std::size_t seed = static_cast<std::size_t>(key.x);
        auto combine = [&seed](std::size_t value) {
            seed ^= value + 0x9e3779b97f4a7c15ULL + (seed << 6U) + (seed >> 2U);
        };
        combine(static_cast<std::size_t>(key.y));
        combine(static_cast<std::size_t>(key.width));
        combine(static_cast<std::size_t>(key.height));
        combine(static_cast<std::size_t>(key.radius));
        return seed;
    }
};

struct RoundedPathCache {
    std::unordered_map<RoundedRectKey, Gdiplus::GraphicsPath, RoundedRectHash> paths;
};

RoundedPathCache*& roundedPathCacheSlot() {
    static thread_local RoundedPathCache* cache = nullptr;
    return cache;
}

// Reused scratch buffer for UTF-8 -> UTF-16 conversion on the paint hot path.
// The returned view is valid until the next call on the same thread.
[[nodiscard]] const std::wstring& toWideScratch(std::string_view text) {
    static thread_local std::wstring buffer;
    if (text.empty()) {
        buffer.clear();
        return buffer;
    }
    const int length = ::MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0);
    buffer.resize(static_cast<std::size_t>(std::max(length, 0)));
    if (length > 0) {
        ::MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), buffer.data(), length);
    }
    return buffer;
}

// drawText() is called for every label/button each frame; caching the small
// set of StringFormat configurations avoids a GDI+ object creation per call.
struct TextFormatCache {
    std::array<std::unique_ptr<Gdiplus::StringFormat>, 3 * 3 * 2 * 2 * 3> formats;
};

TextFormatCache*& textFormatCacheSlot() {
    static TextFormatCache* cache = nullptr;
    return cache;
}

// Benchmark/debug escape hatch: set AURORA_NO_PAINT_CACHES=1 to measure the
// uncached code paths with the same binary.
[[nodiscard]] bool paintCachesEnabled() {
    static const bool enabled = [] {
        char* value = nullptr;
        size_t length = 0;
        const bool present =
            _dupenv_s(&value, &length, "AURORA_NO_PAINT_CACHES") == 0 && value != nullptr;
        std::free(value);
        return !present;
    }();
    return enabled;
}

// ---------------------------------------------------------------------------
// Static text raster cache. GDI+ DrawString is the dominant cost for mostly
// static UI text; cache the rendered glyph bitmap keyed by text, font, colour,
// pixel box, alignment and DPI. Entries are bounded (LRU, 32 MiB) and the cache
// is cleared before GdiplusShutdown by clearPainterCaches().
// ---------------------------------------------------------------------------

struct TextRasterEntry {
    std::shared_ptr<Gdiplus::Bitmap> bitmap;
    std::size_t bytes = 0;
};

struct TextRasterCache {
    std::unordered_map<std::string, TextRasterEntry> entries;
    std::list<std::string> order;  // most recently used front
    std::size_t bytes = 0;
    static constexpr std::size_t kByteLimit = 32U * 1024U * 1024U;
};

TextRasterCache*& textRasterCacheSlot() {
    static TextRasterCache* cache = nullptr;
    return cache;
}

void appendTextKeyPart(std::string& key, std::string_view part) {
    key.append(part.data(), part.size());
    key.push_back('\x1f');
}

[[nodiscard]] std::string textRasterKey(std::string_view text, const Font& font, Color color,
                                        Gdiplus::RectF bounds, int pixel_width, int pixel_height,
                                        float scale, TextAlignment alignment, bool wrap,
                                        bool ellipsis) {
    std::string key;
    key.reserve(text.size() + 96);
    appendTextKeyPart(key, text);
    appendTextKeyPart(key, font.family());
    appendTextKeyPart(key, std::to_string(font.size()));
    appendTextKeyPart(key, std::to_string(static_cast<int>(font.weight())));
    appendTextKeyPart(key, font.italic() ? "1" : "0");
    appendTextKeyPart(key, std::format("{},{},{},{}", color.r, color.g, color.b, color.a));
    appendTextKeyPart(key, std::format("{:.3f},{:.3f}", bounds.Width, bounds.Height));
    appendTextKeyPart(key, std::to_string(pixel_width));
    appendTextKeyPart(key, std::to_string(pixel_height));
    appendTextKeyPart(key, std::format("{:.3f}", scale));
    appendTextKeyPart(key, std::to_string(static_cast<int>(alignment.horizontal)));
    appendTextKeyPart(key, std::to_string(static_cast<int>(alignment.vertical)));
    appendTextKeyPart(key, std::to_string(static_cast<int>(alignment.direction)));
    appendTextKeyPart(key, wrap ? "w1" : "w0");
    appendTextKeyPart(key, ellipsis ? "e1" : "e0");
    return key;
}

void touchTextCacheEntry(TextRasterCache& cache, const std::string& key) {
    const auto found = std::find(cache.order.begin(), cache.order.end(), key);
    if (found != cache.order.end()) {
        cache.order.erase(found);
    }
    cache.order.push_front(key);
}

[[nodiscard]] std::shared_ptr<Gdiplus::Bitmap> lookupTextRaster(const std::string& key) {
    TextRasterCache*& slot = textRasterCacheSlot();
    if (slot == nullptr) {
        return {};
    }
    const auto found = slot->entries.find(key);
    if (found == slot->entries.end()) {
        return {};
    }
    touchTextCacheEntry(*slot, key);
    return found->second.bitmap;
}

void storeTextRaster(const std::string& key, std::shared_ptr<Gdiplus::Bitmap> bitmap,
                     std::size_t bytes) {
    TextRasterCache*& slot = textRasterCacheSlot();
    if (slot == nullptr) {
        slot = new TextRasterCache();
    }
    TextRasterCache& cache = *slot;
    const auto existing = cache.entries.find(key);
    if (existing != cache.entries.end()) {
        cache.bytes -= existing->second.bytes;
        cache.entries.erase(existing);
    }
    cache.entries.emplace(key, TextRasterEntry{std::move(bitmap), bytes});
    cache.bytes += bytes;
    touchTextCacheEntry(cache, key);
    while (cache.bytes > TextRasterCache::kByteLimit && !cache.order.empty()) {
        const std::string victim = cache.order.back();
        cache.order.pop_back();
        const auto found = cache.entries.find(victim);
        if (found != cache.entries.end()) {
            cache.bytes -= found->second.bytes;
            cache.entries.erase(found);
        }
    }
}

void clearTextRasterCache() {
    TextRasterCache*& slot = textRasterCacheSlot();
    if (slot == nullptr) {
        return;
    }
    slot->entries.clear();
    slot->order.clear();
    slot->bytes = 0;
    delete slot;
    slot = nullptr;
}

void configureTextFormat(Gdiplus::StringFormat& format, TextAlignment alignment, bool wrap, bool ellipsis) {
    format.SetAlignment(horizontalAlignment(alignment.horizontal));
    format.SetLineAlignment(verticalAlignment(alignment.vertical));
    format.SetHotkeyPrefix(Gdiplus::HotkeyPrefixNone);
    if (alignment.direction == TextDirection::RightToLeft) {
        format.SetFormatFlags(Gdiplus::StringFormatFlagsDirectionRightToLeft);
    }
    if (!wrap) {
        format.SetFormatFlags(format.GetFormatFlags() | Gdiplus::StringFormatFlagsNoWrap);
        format.SetTrimming(ellipsis ? Gdiplus::StringTrimmingEllipsisCharacter : Gdiplus::StringTrimmingNone);
    } else {
        format.SetTrimming(Gdiplus::StringTrimmingNone);
    }
}

[[nodiscard]] const Gdiplus::StringFormat& cachedTextFormat(TextAlignment alignment, bool wrap, bool ellipsis) {
    const auto h = static_cast<std::size_t>(alignment.horizontal);
    const auto v = static_cast<std::size_t>(alignment.vertical);
    const auto d = static_cast<std::size_t>(alignment.direction);
    const std::size_t index =
        ((((h * 3U) + v) * 2U + (wrap ? 1U : 0U)) * 2U + (ellipsis ? 1U : 0U)) * 3U + d;
    TextFormatCache*& slot = textFormatCacheSlot();
    if (slot == nullptr) {
        slot = new TextFormatCache();
    }
    std::unique_ptr<Gdiplus::StringFormat>& format = slot->formats[index];
    if (!format) {
        format = std::make_unique<Gdiplus::StringFormat>();
        configureTextFormat(*format, alignment, wrap, ellipsis);
    }
    return *format;
}

[[nodiscard]] const Gdiplus::GraphicsPath& cachedRoundedRect(Rect rect, float radius) {
    const auto snap = [](float value) { return static_cast<std::int32_t>(std::lround(value * 16.0f)); };
    RoundedRectKey key;
    key.x = snap(rect.x);
    key.y = snap(rect.y);
    key.width = snap(rect.width);
    key.height = snap(rect.height);
    key.radius = snap(radius);

    RoundedPathCache*& slot = roundedPathCacheSlot();
    if (slot == nullptr) {
        slot = new RoundedPathCache();
    }
    RoundedPathCache& cache = *slot;
    if (cache.paths.size() > 2048) {
        cache.paths.clear();
    }
    const auto [iterator, inserted] = cache.paths.try_emplace(key);
    if (inserted) {
        const Rect snapped{static_cast<float>(key.x) / 16.0f, static_cast<float>(key.y) / 16.0f,
                           static_cast<float>(key.width) / 16.0f, static_cast<float>(key.height) / 16.0f};
        appendRoundedRect(iterator->second, snapped, static_cast<float>(key.radius) / 16.0f);
    }
    return iterator->second;
}

}  // namespace

Size measureText(std::string_view text, const Font& font, std::optional<float> max_width) {
    if (text.empty()) {
        return {0.0f, textLineHeight(font)};
    }
    if (const auto direct_write = detail::TextEngine::instance().measure(text, font, max_width);
        direct_write.has_value()) {
        return *direct_write;
    }
    Gdiplus::Font* native = static_cast<Gdiplus::Font*>(font.nativeFontHandle());
    if (native == nullptr) {
        return {};
    }
    std::optional<TextMeasureKey> key;
    if (paintCachesEnabled() && text.size() <= 128) {
        MeasureCache& cache = measureCache();
        const std::size_t probe = quickMeasureHash(font, text, max_width);
        if (!cache.seen.contains(probe)) {
            if (cache.seen.size() > 4096) {
                cache.seen.clear();
            }
            cache.seen.insert(probe);
            const std::wstring& wide = toWideScratch(text);
            Gdiplus::RectF box;
            rawMeasureText(*measurementGraphics(), wide, *native, max_width, box);
            return {box.Width, box.Height};
        }
        key = makeMeasureKey(font, text, max_width);
        if (key.has_value()) {
            if (const std::optional<Size> cached = findMeasureCache(*key); cached.has_value()) {
                return *cached;
            }
        }
    }
    const std::wstring& wide = toWideScratch(text);
    Gdiplus::RectF box;
    rawMeasureText(*measurementGraphics(), wide, *native, max_width, box);
    const Size measured{box.Width, box.Height};
    if (key.has_value()) {
        insertMeasureCache(std::move(*key), measured);
    }
    return measured;
}

struct LineHeightKey {
    std::string family;
    float size = 0.0f;
    int weight = 0;
    bool italic = false;

    [[nodiscard]] bool operator==(const LineHeightKey& other) const noexcept {
        return size == other.size && weight == other.weight && italic == other.italic && family == other.family;
    }
};

struct LineHeightHash {
    [[nodiscard]] std::size_t operator()(const LineHeightKey& key) const noexcept {
        std::size_t seed = std::hash<std::string>{}(key.family);
        seed ^= std::hash<float>{}(key.size) + 0x9e3779b97f4a7c15ULL + (seed << 6U) + (seed >> 2U);
        seed ^= std::hash<int>{}(key.weight) + 0x9e3779b97f4a7c15ULL + (seed << 6U) + (seed >> 2U);
        seed ^= std::hash<bool>{}(key.italic) + 0x9e3779b97f4a7c15ULL + (seed << 6U) + (seed >> 2U);
        return seed;
    }
};

thread_local std::unordered_map<LineHeightKey, float, LineHeightHash>* line_height_cache = nullptr;

float textLineHeight(const Font& font) {
    if (line_height_cache == nullptr) {
        line_height_cache = new std::unordered_map<LineHeightKey, float, LineHeightHash>();
    }
    LineHeightKey key{font.family(), font.size(), static_cast<int>(font.weight()), font.italic()};
    const auto iterator = line_height_cache->find(key);
    if (iterator != line_height_cache->end()) {
        return iterator->second;
    }
    const Size measured = measureText("Ag", font);
    line_height_cache->emplace(std::move(key), measured.height);
    return measured.height;
}

struct Path::Impl {
    Gdiplus::GraphicsPath path;
};

Path::Path() : impl_(std::make_unique<Impl>()) {}

Path::~Path() = default;

Path::Path(Path&&) noexcept = default;

Path& Path::operator=(Path&&) noexcept = default;

Path& Path::moveTo(Point point) {
    impl_->path.StartFigure();
    impl_->path.AddLine(detail::toPointF(point), detail::toPointF(point));
    return *this;
}

Path& Path::lineTo(Point point) {
    impl_->path.AddLine(detail::toPointF(point), detail::toPointF(point));
    return *this;
}

Path& Path::quadraticTo(Point control, Point end) {
    const Gdiplus::PointF start = [&] {
        Gdiplus::PointF last{};
        int count = impl_->path.GetPointCount();
        if (count > 0) {
            impl_->path.GetLastPoint(&last);
        }
        return last;
    }();
    const Gdiplus::PointF control_f = detail::toPointF(control);
    const Gdiplus::PointF end_f = detail::toPointF(end);
    // Convert quadratic (start, control, end) to cubic control points.
    const Gdiplus::PointF cubic1{start.X + (control_f.X - start.X) * 2.0f / 3.0f,
                                 start.Y + (control_f.Y - start.Y) * 2.0f / 3.0f};
    const Gdiplus::PointF cubic2{end_f.X + (control_f.X - end_f.X) * 2.0f / 3.0f,
                                 end_f.Y + (control_f.Y - end_f.Y) * 2.0f / 3.0f};
    impl_->path.AddBezier(start, cubic1, cubic2, end_f);
    return *this;
}

Path& Path::cubicTo(Point control1, Point control2, Point end) {
    Gdiplus::PointF start{};
    if (impl_->path.GetPointCount() > 0) {
        impl_->path.GetLastPoint(&start);
    }
    impl_->path.AddBezier(start, detail::toPointF(control1), detail::toPointF(control2), detail::toPointF(end));
    return *this;
}

Path& Path::addRoundedRect(Rect rect, float radius) {
    appendRoundedRect(impl_->path, rect, radius);
    return *this;
}

Path& Path::addCircle(Point center, float radius) {
    impl_->path.StartFigure();
    impl_->path.AddEllipse(Gdiplus::RectF(center.x - radius, center.y - radius, radius * 2.0f, radius * 2.0f));
    return *this;
}

Path& Path::addEllipse(Rect rect) {
    impl_->path.StartFigure();
    impl_->path.AddEllipse(detail::toRectF(rect));
    return *this;
}

Path& Path::close() {
    impl_->path.CloseFigure();
    return *this;
}

struct Painter::Impl {
    struct SavedState {
        Gdiplus::GraphicsState native_state = 0;
        Rect clip;
    };

    Impl() { pen.SetLineJoin(Gdiplus::LineJoinRound); }

    Gdiplus::Graphics* graphics = nullptr;
    float scale = 1.0f;
    bool direct2d_text = false;
    Rect clip{-kClipInfinity, -kClipInfinity, kClipInfinity * 2.0f, kClipInfinity * 2.0f};
    std::vector<SavedState> stack;
    // Reused by every primitive draw; avoids a GDI+ object allocation per call.
    Gdiplus::SolidBrush brush{Gdiplus::Color(0, 0, 0, 0)};
    Gdiplus::Pen pen{Gdiplus::Color(0, 0, 0, 0), 1.0f};
    int target_width = 0;
    int target_height = 0;
    Rect frame_dirty{};
    bool d2d_frame_open = false;

    [[nodiscard]] bool ensureD2DFrame() {
        if (!direct2d_text || graphics == nullptr || target_width <= 0 || target_height <= 0) {
            return false;
        }
        if (d2d_frame_open) {
            return true;
        }
        if (!detail::D2DFrameRenderer::instance().begin(target_width, target_height)) {
            return false;
        }
        d2d_frame_open = true;
        return true;
    }

    [[nodiscard]] bool updateD2DFrameState() {
        if (!d2d_frame_open) {
            return false;
        }
        Gdiplus::Matrix matrix;
        if (graphics->GetTransform(&matrix) != Gdiplus::Ok) {
            return false;
        }
        float elements[6]{};
        matrix.GetElements(elements);
        return detail::D2DFrameRenderer::instance().setState(
            std::array<float, 6>{elements[0], elements[1], elements[2], elements[3], elements[4],
                                 elements[5]},
            clip);
    }

    void flushD2DFrame() {
        if (!d2d_frame_open) {
            return;
        }
        HDC dc = graphics->GetHDC();
        (void)detail::D2DFrameRenderer::instance().end(dc, frame_dirty);
        graphics->ReleaseHDC(dc);
        d2d_frame_open = false;
    }
};

Painter::Painter(void* native_graphics, float scale, bool direct2d_text, int target_width,
                 int target_height, Rect dirty)
    : impl_(std::make_unique<Impl>()) {
    impl_->graphics = static_cast<Gdiplus::Graphics*>(native_graphics);
    impl_->scale = scale;
    impl_->direct2d_text = direct2d_text;
    impl_->target_width = target_width;
    impl_->target_height = target_height;
    if (!dirty.isEmpty() && target_width > 0 && target_height > 0) {
        const int left = std::clamp(static_cast<int>(std::floor(dirty.x * scale)), 0, target_width);
        const int top = std::clamp(static_cast<int>(std::floor(dirty.y * scale)), 0, target_height);
        const int right =
            std::clamp(static_cast<int>(std::ceil(dirty.right() * scale)), left, target_width);
        const int bottom =
            std::clamp(static_cast<int>(std::ceil(dirty.bottom() * scale)), top, target_height);
        impl_->frame_dirty = Rect{static_cast<float>(left), static_cast<float>(top),
                                  static_cast<float>(right - left),
                                  static_cast<float>(bottom - top)};
    } else {
        impl_->frame_dirty = Rect{0.0f, 0.0f, static_cast<float>(target_width),
                                  static_cast<float>(target_height)};
    }
}

Painter::~Painter() {
    if (impl_ != nullptr) {
        impl_->flushD2DFrame();
    }
}

void Painter::save() {
    impl_->stack.push_back(Impl::SavedState{impl_->graphics->Save(), impl_->clip});
}

void Painter::restore() {
    if (impl_->stack.empty()) {
        return;
    }
    const Impl::SavedState saved = impl_->stack.back();
    impl_->stack.pop_back();
    impl_->graphics->Restore(saved.native_state);
    impl_->clip = saved.clip;
}

void Painter::translate(Point offset) {
    translate(offset.x, offset.y);
}

void Painter::translate(float dx, float dy) {
    // Prepend so translation happens in DIP space *before* the DPI scale:
    // GDI+ uses row vectors, so appending would translate in device pixels and
    // child widget positions would not scale on high-DPI monitors.
    impl_->graphics->TranslateTransform(dx, dy, Gdiplus::MatrixOrderPrepend);
}

void Painter::clipRect(Rect rect) {
    impl_->graphics->SetClip(detail::toRectF(rect), Gdiplus::CombineModeIntersect);
    impl_->clip = impl_->clip.intersected(rect);
}

Rect Painter::clipBounds() const {
    return impl_->clip;
}

float Painter::scale() const noexcept {
    return impl_->scale;
}

void Painter::fillRect(Rect rect, Color color) {
    if (rect.isEmpty() || color.a == 0) {
        return;
    }
    if (impl_->ensureD2DFrame() && impl_->updateD2DFrameState()) { (void)detail::D2DFrameRenderer::instance().fillRect(rect, color); return; }
    impl_->brush.SetColor(detail::toGdiColor(color));
    impl_->graphics->FillRectangle(&impl_->brush, detail::toRectF(rect));
}

void Painter::fillRoundedRect(Rect rect, float radius, Color color) {
    if (rect.isEmpty() || color.a == 0) {
        return;
    }
    if (impl_->ensureD2DFrame() && impl_->updateD2DFrameState()) { (void)detail::D2DFrameRenderer::instance().fillRoundedRect(rect,
                                                                           radius, color); return; }
    if (radius <= 0.0f) {
        fillRect(rect, color);
        return;
    }
    impl_->brush.SetColor(detail::toGdiColor(color));
    if (paintCachesEnabled()) {
        impl_->graphics->FillPath(&impl_->brush, &cachedRoundedRect(rect, radius));
    } else {
        Gdiplus::GraphicsPath path;
        appendRoundedRect(path, rect, radius);
        impl_->graphics->FillPath(&impl_->brush, &path);
    }
}

void Painter::fillLinearGradient(Rect rect, Color from, Color to, Orientation orientation, float radius) {
    if (rect.isEmpty()) {
        return;
    }
    if (impl_->ensureD2DFrame() && impl_->updateD2DFrameState() &&
        detail::D2DFrameRenderer::instance().fillLinearGradient(rect, from, to, orientation, radius)) {
        return;
    }
    impl_->flushD2DFrame();
    const auto mode = orientation == Orientation::Vertical ? Gdiplus::LinearGradientModeVertical
                                                           : Gdiplus::LinearGradientModeHorizontal;
    Gdiplus::LinearGradientBrush brush(detail::toRectF(rect), detail::toGdiColor(from), detail::toGdiColor(to), mode);
    if (radius <= 0.0f) {
        impl_->graphics->FillRectangle(&brush, detail::toRectF(rect));
        return;
    }
    if (paintCachesEnabled()) {
        impl_->graphics->FillPath(&brush, &cachedRoundedRect(rect, radius));
    } else {
        Gdiplus::GraphicsPath path;
        appendRoundedRect(path, rect, radius);
        impl_->graphics->FillPath(&brush, &path);
    }
}

void Painter::drawRect(Rect rect, Color color, float width) {
    if (rect.isEmpty() || color.a == 0) {
        return;
    }
    if (impl_->ensureD2DFrame() && impl_->updateD2DFrameState()) { (void)detail::D2DFrameRenderer::instance().drawRect(rect, color,
                                                                    width); return; }
    impl_->pen.SetColor(detail::toGdiColor(color));
    impl_->pen.SetWidth(std::max(width, 0.01f));
    impl_->graphics->DrawRectangle(&impl_->pen, detail::toRectF(rect));
}

void Painter::drawRoundedRect(Rect rect, float radius, Color color, float width) {
    if (rect.isEmpty() || color.a == 0) {
        return;
    }
    if (impl_->ensureD2DFrame() && impl_->updateD2DFrameState()) { (void)detail::D2DFrameRenderer::instance().drawRoundedRect(rect,
                                                                           radius, color, width); return; }
    impl_->pen.SetColor(detail::toGdiColor(color));
    impl_->pen.SetWidth(std::max(width, 0.01f));
    if (paintCachesEnabled()) {
        impl_->graphics->DrawPath(&impl_->pen, &cachedRoundedRect(rect, radius));
    } else {
        Gdiplus::GraphicsPath path;
        appendRoundedRect(path, rect, radius);
        impl_->graphics->DrawPath(&impl_->pen, &path);
    }
}

void Painter::drawLine(Point from, Point to, Color color, float width) {
    if (color.a == 0) {
        return;
    }
    if (impl_->ensureD2DFrame() && impl_->updateD2DFrameState()) { (void)detail::D2DFrameRenderer::instance().drawLine(from, to,
                                                                    color, width); return; }
    impl_->pen.SetColor(detail::toGdiColor(color));
    impl_->pen.SetWidth(std::max(width, 0.01f));
    impl_->graphics->DrawLine(&impl_->pen, detail::toPointF(from), detail::toPointF(to));
}

void Painter::fillCircle(Point center, float radius, Color color) {
    if (radius <= 0.0f || color.a == 0) {
        return;
    }
    if (impl_->ensureD2DFrame() && impl_->updateD2DFrameState()) {
        const Rect rect{center.x - radius, center.y - radius, radius * 2.0f, radius * 2.0f};
        (void)detail::D2DFrameRenderer::instance().fillEllipse(rect, color);
        return;
    }
    impl_->brush.SetColor(detail::toGdiColor(color));
    impl_->graphics->FillEllipse(&impl_->brush, center.x - radius, center.y - radius, radius * 2.0f, radius * 2.0f);
}

void Painter::fillEllipse(Rect rect, Color color) {
    if (rect.isEmpty() || color.a == 0) {
        return;
    }
    if (impl_->ensureD2DFrame() && impl_->updateD2DFrameState()) { (void)detail::D2DFrameRenderer::instance().fillEllipse(rect, color); return; }
    impl_->brush.SetColor(detail::toGdiColor(color));
    impl_->graphics->FillEllipse(&impl_->brush, detail::toRectF(rect));
}

void Painter::drawEllipse(Rect rect, Color color, float width) {
    if (rect.isEmpty() || color.a == 0) {
        return;
    }
    if (impl_->ensureD2DFrame() && impl_->updateD2DFrameState()) { (void)detail::D2DFrameRenderer::instance().drawEllipse(rect, color,
                                                                       width); return; }
    impl_->pen.SetColor(detail::toGdiColor(color));
    impl_->pen.SetWidth(std::max(width, 0.01f));
    impl_->graphics->DrawEllipse(&impl_->pen, detail::toRectF(rect));
}

void Painter::fillPath(const Path& path, Color color) {
    if (color.a == 0) {
        return;
    }
    if (impl_->ensureD2DFrame() && impl_->updateD2DFrameState()) {
        std::vector<Point> points;
        std::vector<std::uint8_t> types;
        extractPathData(path.impl_->path, points, types);
        if (!points.empty() && detail::D2DFrameRenderer::instance().fillPath(points, types, color)) {
            return;
        }
        impl_->flushD2DFrame();
    }
    impl_->brush.SetColor(detail::toGdiColor(color));
    impl_->graphics->FillPath(&impl_->brush, &path.impl_->path);
}

void Painter::drawPath(const Path& path, Color color, float width) {
    if (color.a == 0) {
        return;
    }
    if (impl_->ensureD2DFrame() && impl_->updateD2DFrameState()) {
        std::vector<Point> points;
        std::vector<std::uint8_t> types;
        extractPathData(path.impl_->path, points, types);
        if (!points.empty() &&
            detail::D2DFrameRenderer::instance().drawPath(points, types, color, width)) {
            return;
        }
        impl_->flushD2DFrame();
    }
    impl_->pen.SetColor(detail::toGdiColor(color));
    impl_->pen.SetWidth(std::max(width, 0.01f));
    impl_->graphics->DrawPath(&impl_->pen, &path.impl_->path);
}

void Painter::drawText(Rect bounds, std::string_view text, const Font& font, Color color, TextAlignment alignment,
                       bool wrap, bool ellipsis) {
    if (bounds.isEmpty() || text.empty() || color.a == 0) {
        return;
    }
    const bool right_to_left = alignment.direction == TextDirection::RightToLeft;
    if (right_to_left) {
        // RTL text uses the GDI+ fallback below; flush any pending D2D frame so
        // it cannot be composited over the text afterwards.
        impl_->flushD2DFrame();
    }
    if (!right_to_left && impl_->ensureD2DFrame() && impl_->updateD2DFrameState()) {
        if (detail::D2DFrameRenderer::instance().drawText(bounds, text, font, color, alignment, wrap,
                                                           ellipsis)) {
            return;
        }
        impl_->flushD2DFrame();
    }
    if (!right_to_left && impl_->direct2d_text && detail::TextEngine::instance().available()) {
        Gdiplus::Matrix matrix;
        if (impl_->graphics->GetTransform(&matrix) == Gdiplus::Ok) {
            float elements[6]{};
            matrix.GetElements(elements);
            HDC dc = impl_->graphics->GetHDC();
            const bool drawn = detail::TextEngine::instance().draw(
                dc, std::array<float, 6>{elements[0], elements[1], elements[2], elements[3],
                                        elements[4], elements[5]},
                impl_->clip, bounds, text, font, color, alignment, wrap, ellipsis);
            impl_->graphics->ReleaseHDC(dc);
            if (drawn) {
                return;
            }
        }
    }
    Gdiplus::Font* native = nativeFontOf(font);
    if (native == nullptr) {
        return;
    }
    const std::wstring& wide = toWideScratch(text);
    Gdiplus::StringFormat local_format;
    const Gdiplus::StringFormat* format = nullptr;
    if (paintCachesEnabled()) {
        format = &cachedTextFormat(alignment, wrap, ellipsis);
    } else {
        configureTextFormat(local_format, alignment, wrap, ellipsis);
        format = &local_format;
    }

    // Cached raster path: only for translation/scale transforms, which is what
    // the widget paint walk produces. Rotation/skew falls back to DrawString.
    const int pixel_width = std::clamp(static_cast<int>(std::ceil(bounds.width * impl_->scale)), 1, 4096);
    const int pixel_height = std::clamp(static_cast<int>(std::ceil(bounds.height * impl_->scale)), 1, 4096);
    Gdiplus::Matrix transform;
    Gdiplus::PointF corner(bounds.x, bounds.y);
    bool cacheable = paintCachesEnabled() && text.size() <= 1024 &&
                     static_cast<std::size_t>(pixel_width) * static_cast<std::size_t>(pixel_height) <=
                         8U * 1024U * 1024U &&
                     impl_->graphics->GetTransform(&transform) == Gdiplus::Ok;
    if (cacheable) {
        float elements[6]{};
        transform.GetElements(elements);
        cacheable = std::abs(elements[1]) < 0.001f && std::abs(elements[2]) < 0.001f &&
                    std::abs(elements[0] - impl_->scale) < 0.001f &&
                    std::abs(elements[3] - impl_->scale) < 0.001f;
        if (cacheable) {
            transform.TransformPoints(&corner, 1);
        }
    }
    if (cacheable) {
        const std::string key = textRasterKey(text, font, color,
                                              Gdiplus::RectF(0.0f, 0.0f, bounds.width, bounds.height),
                                              pixel_width, pixel_height, impl_->scale, alignment,
                                              wrap, ellipsis);
        if (std::shared_ptr<Gdiplus::Bitmap> cached = lookupTextRaster(key); cached) {
            const Gdiplus::GraphicsState state = impl_->graphics->Save();
            impl_->graphics->ResetTransform();
            impl_->graphics->SetInterpolationMode(Gdiplus::InterpolationModeNearestNeighbor);
            impl_->graphics->SetPixelOffsetMode(Gdiplus::PixelOffsetModeHighQuality);
            impl_->graphics->DrawImage(
                cached.get(),
                Gdiplus::RectF(static_cast<float>(std::lround(corner.X)),
                               static_cast<float>(std::lround(corner.Y)),
                               static_cast<float>(pixel_width), static_cast<float>(pixel_height)));
            impl_->graphics->Restore(state);
            return;
        }
        auto bitmap = std::make_shared<Gdiplus::Bitmap>(pixel_width, pixel_height, PixelFormat32bppARGB);
        if (bitmap->GetLastStatus() == Gdiplus::Ok) {
            Gdiplus::Graphics cache_graphics(bitmap.get());
            cache_graphics.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
            cache_graphics.SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAliasGridFit);
            cache_graphics.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHighQuality);
            cache_graphics.SetCompositingMode(Gdiplus::CompositingModeSourceOver);
            cache_graphics.ScaleTransform(impl_->scale, impl_->scale);
            Gdiplus::SolidBrush brush(detail::toGdiColor(color));
            cache_graphics.DrawString(wide.c_str(), static_cast<INT>(wide.size()), native,
                                      Gdiplus::RectF(0.0f, 0.0f, bounds.width, bounds.height),
                                      format, &brush);
            storeTextRaster(key, bitmap,
                            static_cast<std::size_t>(pixel_width) *
                                static_cast<std::size_t>(pixel_height) * 4U);
            const Gdiplus::GraphicsState state = impl_->graphics->Save();
            impl_->graphics->ResetTransform();
            impl_->graphics->SetInterpolationMode(Gdiplus::InterpolationModeNearestNeighbor);
            impl_->graphics->SetPixelOffsetMode(Gdiplus::PixelOffsetModeHighQuality);
            impl_->graphics->DrawImage(
                bitmap.get(),
                Gdiplus::RectF(static_cast<float>(std::lround(corner.X)),
                               static_cast<float>(std::lround(corner.Y)),
                               static_cast<float>(pixel_width), static_cast<float>(pixel_height)));
            impl_->graphics->Restore(state);
            return;
        }
    }

    impl_->brush.SetColor(detail::toGdiColor(color));
    impl_->graphics->DrawString(wide.c_str(), static_cast<INT>(wide.size()), native, detail::toRectF(bounds), format,
                                &impl_->brush);
}

Size Painter::measureText(std::string_view text, const Font& font, std::optional<float> max_width) const {
    return aurora::measureText(text, font, max_width);
}

float Painter::lineHeight(const Font& font) const {
    return aurora::textLineHeight(font);
}

void Painter::drawImage(Rect bounds, const Image& image, bool smooth) {
    if (bounds.isEmpty() || image.isNull()) {
        return;
    }
    Gdiplus::Bitmap* bitmap = image.data_->bitmap.get();
    if (impl_->ensureD2DFrame() && impl_->updateD2DFrameState()) {
        Gdiplus::Rect lock_rect(0, 0, bitmap->GetWidth(), bitmap->GetHeight());
        Gdiplus::BitmapData data{};
        if (bitmap->LockBits(&lock_rect, Gdiplus::ImageLockModeRead, PixelFormat32bppPARGB,
                             &data) == Gdiplus::Ok) {
            const bool drawn = detail::D2DFrameRenderer::instance().drawImage(
                bounds, static_cast<int>(data.Width), static_cast<int>(data.Height), data.Scan0,
                static_cast<int>(data.Stride), smooth);
            bitmap->UnlockBits(&data);
            if (drawn) {
                return;
            }
        }
        impl_->flushD2DFrame();
    }
    impl_->graphics->SetInterpolationMode(smooth ? Gdiplus::InterpolationModeHighQualityBicubic
                                                 : Gdiplus::InterpolationModeNearestNeighbor);
    impl_->graphics->DrawImage(bitmap, detail::toRectF(bounds));
}

void Painter::drawImage(Rect bounds, const Image& image, float opacity, bool smooth) {
    if (bounds.isEmpty() || image.isNull() || opacity <= 0.0f) {
        return;
    }
    if (opacity >= 1.0f) {
        drawImage(bounds, image, smooth);
        return;
    }
    Gdiplus::Bitmap* bitmap = image.data_->bitmap.get();
    Gdiplus::ImageAttributes attributes;
    Gdiplus::ColorMatrix matrix{};
    matrix.m[0][0] = 1.0f;
    matrix.m[1][1] = 1.0f;
    matrix.m[2][2] = 1.0f;
    matrix.m[3][3] = std::clamp(opacity, 0.0f, 1.0f);
    matrix.m[4][4] = 1.0f;
    attributes.SetColorMatrix(&matrix, Gdiplus::ColorMatrixFlagsDefault,
                              Gdiplus::ColorAdjustTypeBitmap);
    impl_->graphics->SetInterpolationMode(smooth ? Gdiplus::InterpolationModeHighQualityBicubic
                                                 : Gdiplus::InterpolationModeNearestNeighbor);
    impl_->graphics->DrawImage(bitmap, detail::toRectF(bounds), 0.0f, 0.0f,
                               static_cast<float>(bitmap->GetWidth()),
                               static_cast<float>(bitmap->GetHeight()), Gdiplus::UnitPixel,
                               &attributes);
}

void Painter::drawImage(Rect bounds, const Image& image, Rect source, bool smooth) {
    if (bounds.isEmpty() || source.isEmpty() || image.isNull()) {
        return;
    }
    Gdiplus::Bitmap* bitmap = image.data_->bitmap.get();
    if (impl_->ensureD2DFrame() && impl_->updateD2DFrameState()) {
        Gdiplus::Rect lock_rect(static_cast<INT>(source.x), static_cast<INT>(source.y),
                                static_cast<INT>(source.width), static_cast<INT>(source.height));
        Gdiplus::BitmapData data{};
        if (bitmap->LockBits(&lock_rect, Gdiplus::ImageLockModeRead, PixelFormat32bppPARGB,
                             &data) == Gdiplus::Ok) {
            const bool drawn = detail::D2DFrameRenderer::instance().drawImage(
                bounds, static_cast<int>(data.Width), static_cast<int>(data.Height), data.Scan0,
                static_cast<int>(data.Stride), smooth);
            bitmap->UnlockBits(&data);
            if (drawn) {
                return;
            }
        }
        impl_->flushD2DFrame();
    }
    impl_->graphics->SetInterpolationMode(smooth ? Gdiplus::InterpolationModeHighQualityBicubic
                                                 : Gdiplus::InterpolationModeNearestNeighbor);
    impl_->graphics->DrawImage(bitmap, detail::toRectF(bounds), source.x, source.y, source.width,
                               source.height, Gdiplus::UnitPixel);
}

}  // namespace aurora

namespace aurora::detail {

void clearPainterCaches() noexcept {
    // Must run before GdiplusShutdown: every object below owns GDI+ resources.
    clearTextRasterCache();
    aurora::detail::D2DFrameRenderer::shutdown();
    if (MeasurementSurface*& surface = measurementSurfaceSlot(); surface != nullptr) {
        delete surface;
        surface = nullptr;
    }
    if (MeasureCache*& cache = measureCacheSlot(); cache != nullptr) {
        cache->entries.clear();
        cache->seen.clear();
    }
    if (RoundedPathCache*& cache = roundedPathCacheSlot(); cache != nullptr) {
        cache->paths.clear();
    }
    if (TextFormatCache*& cache = textFormatCacheSlot(); cache != nullptr) {
        cache->formats = {};
    }
    if (aurora::line_height_cache != nullptr) {
        aurora::line_height_cache->clear();
    }
}

}  // namespace aurora::detail

















