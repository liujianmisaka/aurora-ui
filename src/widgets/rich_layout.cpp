// Shape a complete paragraph, retaining the mapping between public byte
// positions and the UTF-16 offsets used by DirectWrite.
module aurora.ui;

import std;

namespace aurora {
namespace {

struct ParagraphLayout {
    std::string text;
    TextLayout layout;
    Point origin;
    int first;
    int number;
    ListStyle list;
    bool rtl;
    float width;

    int unit(int byte) const {
        const int offset = std::clamp(byte - first, 0, static_cast<int>(text.size()));
        return static_cast<int>(utf8ToWide(std::string_view(text).substr(0, offset)).size());
    }
    int byte(int unitOffset) const {
        auto wide = utf8ToWide(text);
        return first + static_cast<int>(wideToUtf8(std::wstring_view(wide).substr(0, unitOffset)).size());
    }
};

std::vector<ParagraphLayout> shapeParagraphs(const RichTextEditor& editor) {
    // Inline images retain the existing image-aware placement path.
    for (auto& run : editor.runs()) if (run.image) return {};
    std::vector<ParagraphLayout> result;
    int offset = 0;
    int number = 0;
    float y = 8;
    for (const auto& paragraph : editor.paragraphs()) {
        std::string text;
        std::vector<TextStyleRange> spans;
        int units = 0;
        for (const auto& run : paragraph.runs) {
            const int length = static_cast<int>(utf8ToWide(run.text).size());
            spans.push_back({units, length, run.bold, run.italic, run.color});
            units += length;
            text += run.text;
        }
        const auto& format = paragraph.format;
        const auto direction = format.direction == TextDirection::Auto ?
            detectTextDirection(text) : format.direction;
        const bool rtl = direction == TextDirection::RightToLeft;
        const float indent = std::max(0.f, format.indent) + (format.list == ListStyle::None ? 0.f : 26.f);
        const float width = std::max(1.f, editor.rect().width - 20.f - indent);
        const auto alignment = rtl && format.alignment == TextHAlign::Left ? TextHAlign::Right : format.alignment;
        TextLayout layout(text, editor.font(), width, direction, true, alignment, spans);
        if (!layout.valid()) return {};
        const Point origin{rtl ? 10.f : 10.f + indent, y};
        number = format.list == ListStyle::Numbered ? number + 1 : 0;
        result.push_back({text, layout, origin, offset, number, format.list, rtl, width});
        offset += static_cast<int>(text.size()) + 1;
        y += std::max(textLineHeight(editor.font()), layout.size().height);
    }
    return result;
}

}  // namespace

std::optional<int> RichTextEditor::hitParagraph(Point point) const {
    const auto blocks = shapeParagraphs(*this);
    if (blocks.empty()) return {};
    for (std::size_t i = 0; i < blocks.size(); ++i) {
        if (i + 1 < blocks.size() && point.y >= blocks[i + 1].origin.y) continue;
        const auto& block = blocks[i];
        return block.byte(block.layout.hitTest(point - block.origin));
    }
    return static_cast<int>(text().size());
}

std::optional<int> RichTextEditor::visualNeighbor(int offset, bool right) const {
    for (const auto& block : shapeParagraphs(*this)) {
        if (offset < block.first || offset > block.first + static_cast<int>(block.text.size())) continue;
        const int current = block.unit(offset);
        const int next = block.layout.visualNeighbor(current, right);
        if (next != current) return block.byte(next);
    }
    return {};
}

bool RichTextEditor::paintParagraphs(Painter& painter) {
    const auto blocks = shapeParagraphs(*this);
    if (blocks.empty()) return false;
    const auto& colors = theme().palette;
    const int start = selectionStart(), end = selectionEnd(), cursor = absoluteOffset(caret_);
    painter.save();
    painter.clipRect(rect().deflated(Insets::all(2)));
    for (const auto& block : blocks) {
        const int last = block.first + static_cast<int>(block.text.size());
        if (block.list != ListStyle::None) {
            const auto marker = block.list == ListStyle::Bullet ? std::string("•") : std::format("{}.", block.number);
            const float x = block.rtl ? block.origin.x + block.width : block.origin.x - 26;
            if (block.list == ListStyle::Bullet) {
                const float y = block.origin.y + textLineHeight(font()) * 0.5f;
                painter.fillEllipse({x + (block.rtl ? 17.f : 3.f), y - 2.25f, 4.5f, 4.5f}, colors.text);
            } else {
                painter.drawText({x, block.origin.y, 24, textLineHeight(font())}, marker, font(), colors.text,
                                 {TextHAlign::Center, TextVAlign::Middle});
            }
        }
        if (end > block.first && start < last) {
            for (auto box : block.layout.selectionRects(block.unit(start), block.unit(end))) {
                box.x += block.origin.x;
                box.y += block.origin.y;
                painter.fillRect(box, colors.selection);
            }
        }
        if (!block.text.empty() && !painter.drawLayout(block.origin, block.layout, colors.text)) {
            painter.restore();
            return false;
        }
        if (cursor < block.first || cursor > last) continue;
        auto caret = block.layout.caretRect(block.unit(cursor));
        caret.x += block.origin.x;
        caret.y += block.origin.y;
        if (caret.height <= 0) caret.height = textLineHeight(font());
        if (hasFocus() && !composition_.empty()) {
            TextLayout input(composition(), font(), block.width);
            Point origin{caret.x - (block.rtl ? input.size().width : 0), caret.y};
            painter.drawLayout(origin, input, colors.accent);
            painter.drawLine({origin.x, caret.bottom()}, {origin.x + input.size().width, caret.bottom()}, colors.accent);
            caret.x = origin.x + input.caretRect(composition_cursor_).x;
        }
        caret_rect_ = {mapToWindow(caret.position()), caret.size()};
        if (hasFocus()) painter.drawLine(caret.position(), {caret.x, caret.bottom()}, colors.text, 1.5f);
    }
    painter.restore();
    return true;
}

}  // namespace aurora
