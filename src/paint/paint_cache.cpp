module;

#include <windows.h>
#include <objidl.h>
#include <gdiplus.h>

module aurora.ui;

import std;
import :gdi_resources;
import :text_engine;
import :gdi_cache;
import :gpu_frame;

namespace aurora::detail::paint_cache {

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
    std::list<std::string>::iterator position;
    std::shared_ptr<Gdiplus::Bitmap> bitmap;
    std::size_t bytes = 0;
};

struct TextRasterCache {
    std::size_t hits = 0;
    std::unordered_map<std::string, TextRasterEntry> entries;
    std::list<std::string> order;  // most recently used front
    std::size_t bytes = 0;
    // Tiny, rarely repeated labels also allocate a GDI+ image and two key strings.
    static constexpr std::size_t kEntryLimit = 768;
    static constexpr std::size_t kByteLimit = 32U * 1024U * 1024U;

    // Fit two pages of 200 short labels with room for headers. Smaller
    // budgets slowed large jumps in the eight-column table benchmark.
    // A miss on a recently evicted key means a larger working set can
    // benefit from the full LRU. Fingerprints affect capacity only: a hit
    // still requires equality of the complete key, including DPI and style.
    static constexpr std::size_t kInitialLimit = 448;
    std::array<std::size_t, kEntryLimit - kInitialLimit> recent{};
    std::size_t recorded = 0;
    std::size_t cursor = 0;
    std::size_t limit = kInitialLimit;

    void observeMiss(const std::string& key) {
        if (limit == kEntryLimit || recorded == 0) return;
        const auto end = recent.begin() + recorded;
        if (std::find(recent.begin(), end, std::hash<std::string>{}(key)) != end) {
            limit = kEntryLimit;
        }
    }
    void rememberEviction(const std::string& key) {
        if (limit == kEntryLimit) return;
        recent[cursor] = std::hash<std::string>{}(key);
        cursor = (cursor + 1) % recent.size();
        recorded = std::min(recorded + 1, recent.size());
    }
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

[[nodiscard]] std::shared_ptr<Gdiplus::Bitmap> lookupTextRaster(const std::string& key) {
    TextRasterCache*& slot = textRasterCacheSlot();
    if (slot == nullptr) {
        return {};
    }
    const auto found = slot->entries.find(key);
    if (found == slot->entries.end()) {
        return {};
    }
    ++slot->hits;
    // A hit costs one lookup and a list splice, independent of the number
    // of other cached strings. Iterators remain valid after splicing.
    slot->order.splice(slot->order.begin(), slot->order, found->second.position);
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
        cache.order.erase(existing->second.position);
        cache.entries.erase(existing);
    }
    cache.observeMiss(key);
    cache.order.push_front(key);
    cache.entries.emplace(key, TextRasterEntry{cache.order.begin(), std::move(bitmap), bytes});
    cache.bytes += bytes;
    while (cache.bytes > TextRasterCache::kByteLimit || cache.order.size() > cache.limit) {
        if (cache.order.size() > cache.limit) cache.rememberEviction(cache.order.back());
        const auto found = cache.entries.find(cache.order.back());
        cache.order.pop_back();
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

}  // namespace aurora::detail::paint_cache

namespace aurora {

using namespace detail::paint_cache;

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

}  // namespace aurora

namespace aurora::detail {

using namespace paint_cache;

// Internal diagnostics for the static-library regression suite.
extern "C++" std::size_t rasterCacheHits() noexcept {
    const auto* cache = textRasterCacheSlot();
    return cache ? cache->hits : 0;
}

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
