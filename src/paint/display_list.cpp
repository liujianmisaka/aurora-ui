module;

#include <windows.h>
#include <objidl.h>
#include <gdiplus.h>

module aurora.ui;

import std;

namespace aurora {

void DisplayList::fillRect(Rect bounds, Color color) {
    commands_.emplace_back(Fill{bounds, color});
    ++revision_;
}

void DisplayList::drawRect(Rect bounds, Color color, float width) {
    commands_.emplace_back(Stroke{bounds, color, width});
    ++revision_;
}

void DisplayList::drawLine(Point from, Point to, Color color, float width) {
    commands_.emplace_back(Line{from, to, color, width});
    ++revision_;
}

void DisplayList::drawText(Rect bounds, std::string text, Color color, float size, TextAlignment align) {
    commands_.emplace_back(Text{bounds, std::move(text), color, size, align});
    ++revision_;
}

template<class Target>
void DisplayList::play(Target& target) const {
    for (const auto& item : commands_) {
        std::visit([&]<class T>(const T& op) {
            if constexpr (std::same_as<T, Fill>) target.fillRect(op.bounds, op.color);
            else if constexpr (std::same_as<T, Stroke>) target.drawRect(op.bounds, op.color, op.width);
            else if constexpr (std::same_as<T, Line>) target.drawLine(op.from, op.to, op.color, op.width);
            else if constexpr (std::same_as<Target, Painter>)
                target.drawText(op.bounds, op.text, Font::systemUi(op.size), op.color, op.align);
            else target.drawText(op.bounds, op.text, op.color, op.size, op.align);
        }, item);
    }
}

void DisplayList::replay(Painter& painter) const { play(painter); }
void DisplayList::replay(D2DRenderer& renderer) const { play(renderer); }

void PaintLayer::invalidate() noexcept {
    cache_ = {};
    stats_.bytes = 0;
}

void PaintLayer::setByteLimit(std::uint64_t bytes) noexcept {
    limit_ = bytes;
    if (stats_.bytes > limit_) invalidate();
}

void PaintLayer::draw(Painter& painter, Rect bounds) {
    if (bounds.isEmpty()) return;
    const float scale = painter.scale();
    const float width = bounds.width * scale;
    const float height = bounds.height * scale;
    // Never stretch a partially covered physical pixel into a full cache texel.
    const bool aligned = width >= 1 && height >= 1 && width <= 16384 && height <= 16384 &&
        width == std::floor(width) && height == std::floor(height) &&
        bounds.x * scale == std::floor(bounds.x * scale) && bounds.y * scale == std::floor(bounds.y * scale);
    const auto bytes = aligned ? static_cast<std::uint64_t>(width) * static_cast<std::uint64_t>(height) * 4 : 0;
    if (cache_.isNull() || revision_ != commands_.revision() || scale_ != scale ||
        cache_.size().width != width || cache_.size().height != height || !aligned) {
        invalidate();
        if (aligned && bytes <= limit_) {
            auto image = Image::create(static_cast<int>(width), static_cast<int>(height));
            if (!image.isNull()) {
                Gdiplus::Graphics g(static_cast<Gdiplus::Bitmap*>(image.nativeBitmapHandle()));
                g.Clear(Gdiplus::Color(0, 0, 0, 0));
                g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
                g.SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAliasGridFit);
                g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHighQuality);
                g.ScaleTransform(scale, scale);
                Painter local(&g, scale);
                commands_.replay(local);
                if (g.GetLastStatus() == Gdiplus::Ok) {
                    cache_ = std::move(image);
                    scale_ = scale;
                    revision_ = commands_.revision();
                    stats_.bytes = bytes;
                    ++stats_.builds;
                }
            }
        }
    } else {
        ++stats_.hits;
    }
    if (!cache_.isNull()) {
        painter.drawImage(bounds, cache_, false);
        return;
    }
    ++stats_.bypasses;
    painter.save();
    painter.translate(bounds.position());
    painter.clipRect({0, 0, bounds.width, bounds.height});
    commands_.replay(painter);
    painter.restore();
}

}  // namespace aurora
