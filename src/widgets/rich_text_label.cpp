// Aurora UI: inline rich-text label.
module aurora.ui;

import std;

namespace aurora {

namespace {

struct RichSegment {
    const TextRun* run = nullptr;
    std::string text;
};

using RichLine = std::vector<RichSegment>;

std::vector<RichLine> splitRichLines(const std::vector<TextRun>& runs) {
    std::vector<RichLine> lines(1);
    for (const TextRun& run : runs) {
        if (run.image.has_value()) {
            lines.back().push_back(RichSegment{&run, {}});
            continue;
        }
        std::size_t start = 0;
        while (start <= run.text.size()) {
            const std::size_t newline = run.text.find('\n', start);
            const std::size_t end =
                newline == std::string::npos ? run.text.size() : newline;
            if (end > start) {
                lines.back().push_back(RichSegment{&run, run.text.substr(start, end - start)});
            }
            if (newline == std::string::npos) {
                break;
            }
            lines.emplace_back();
            start = newline + 1;
        }
    }
    return lines;
}

std::string listPrefix(ListStyle style, int line) {
    if (style == ListStyle::Bullet) {
        return "\xE2\x80\xA2 ";
    }
    if (style == ListStyle::Numbered) {
        return std::to_string(line + 1) + ". ";
    }
    return {};
}

}  // namespace

RichTextLabel::RichTextLabel() : Widget("RichTextLabel") {}

void RichTextLabel::setRuns(std::vector<TextRun> runs) {
    runs_ = std::move(runs);
    update();
}

void RichTextLabel::appendRun(TextRun run) {
    runs_.push_back(std::move(run));
    update();
}

void RichTextLabel::appendImage(Image image, Size image_size) {
    runs_.push_back(TextRun{.text = {}, .color = {}, .bold = false, .italic = false,
                            .image = std::move(image), .image_size = image_size});
    update();
}

Size RichTextLabel::sizeHint() const {
    const std::vector<RichLine> lines = splitRichLines(runs_);
    const float line_height = std::max(1.0f, textLineHeight(font()));
    float width = 0.0f;
    float height = 0.0f;
    for (std::size_t line_index = 0; line_index < lines.size(); ++line_index) {
        float line_width = 0.0f;
        if (list_style_ != ListStyle::None) {
            line_width += measureText(listPrefix(list_style_, static_cast<int>(line_index)), font()).width;
        }
        float line_own_height = line_height;
        for (const RichSegment& segment : lines[line_index]) {
            if (segment.run->image.has_value()) {
                const Size image_size = segment.run->image_size.isEmpty()
                                            ? segment.run->image->size()
                                            : segment.run->image_size;
                line_width += image_size.width;
                line_own_height = std::max(line_own_height, image_size.height);
                continue;
            }
            if (segment.text.empty()) {
                continue;
            }
            const Font run_font =
                segment.run->bold ? theme().fonts.bodyStrong : font();
            line_width += measureText(segment.text, run_font).width;
        }
        width = std::max(width, line_width);
        height += line_own_height;
    }
    if (lines.size() > 1) {
        height += static_cast<float>(lines.size() - 1) * (line_spacing_ + paragraph_spacing_);
    }
    return {width + 2.0f, height};
}

void RichTextLabel::setTextDirection(TextDirection direction) {
    direction_ = direction;
    update();
}

void RichTextLabel::setLineSpacing(float spacing) {
    line_spacing_ = std::max(0.0f, spacing);
    update();
}

void RichTextLabel::setParagraphSpacing(float spacing) {
    paragraph_spacing_ = std::max(0.0f, spacing);
    update();
}

void RichTextLabel::setListStyle(ListStyle style) {
    list_style_ = style;
    update();
}

void RichTextLabel::setTextAlignment(TextHAlign alignment) {
    alignment_ = alignment;
    update();
}

void RichTextLabel::paintD2D(D2DRenderer& renderer, Rect pixel_bounds) {
    std::vector<D2DRenderer::TextDrawRun> runs;
    runs.reserve(runs_.size());
    for (const TextRun& run : runs_) {
        if (run.image.has_value() || run.text.empty()) {
            continue;
        }
        runs.push_back(D2DRenderer::TextDrawRun{
            .text = run.text,
            .color = run.color.value_or(theme().palette.text),
            .bold = run.bold,
            .italic = run.italic});
    }
    if (runs.empty()) {
        return;
    }
    renderer.drawRichText(pixel_bounds, runs, direction_);
}

void RichTextLabel::paintEvent(PaintEvent& event) {
    Painter& painter = event.painter();
    const Rect area = rect();
    const float line_height = std::max(1.0f, textLineHeight(font()));
    std::string flattened;
    for (const TextRun& run : runs_) {
        flattened += run.text;
    }
    const TextDirection effective =
        direction_ == TextDirection::Auto ? detectTextDirection(flattened) : direction_;
    bool multiline = false;
    for (const TextRun& run : runs_) {
        if (run.text.find('\n') != std::string::npos) {
            multiline = true;
            break;
        }
    }
    const bool block_layout = multiline || list_style_ != ListStyle::None ||
                              alignment_ != TextHAlign::Left || line_spacing_ > 0.0f ||
                              paragraph_spacing_ > 0.0f;
    bool uniform_style = !runs_.empty();
    for (std::size_t index = 0; index < runs_.size(); ++index) {
        const TextRun& run = runs_[index];
        if (run.image.has_value()) {
            uniform_style = false;
            break;
        }
        if (index > 0) {
            const TextRun& first = runs_.front();
            if (run.bold != first.bold || run.italic != first.italic ||
                run.color != first.color) {
                uniform_style = false;
                break;
            }
        }
    }
    if (uniform_style && !block_layout) {
        const Color color = runs_.front().color.value_or(theme().palette.text);
        const std::string display =
            effective == TextDirection::RightToLeft ? bidiMirrorText(flattened) : flattened;
        painter.drawText(area, display, font(), color,
                         TextAlignment{TextHAlign::Left, TextVAlign::Middle, effective}, false,
                         false);
        return;
    }
    bool has_image = false;
    for (const TextRun& run : runs_) {
        if (run.image.has_value()) {
            has_image = true;
            break;
        }
    }
    if (!has_image && !block_layout && area.width > 0.0f && area.height > 0.0f) {
        D2DRenderer renderer;
        if (renderer.beginOffscreen(Size{area.width, area.height})) {
            renderer.clear(Color{0, 0, 0, 0});
            std::vector<D2DRenderer::TextDrawRun> d2d_runs;
            d2d_runs.reserve(runs_.size());
            for (const TextRun& run : runs_) {
                d2d_runs.push_back(D2DRenderer::TextDrawRun{
                    .text = effective == TextDirection::RightToLeft
                                ? bidiMirrorText(run.text)
                                : run.text,
                    .color = run.color.value_or(theme().palette.text),
                    .bold = run.bold,
                    .italic = run.italic});
            }
            renderer.drawRichText({0.0f, 0.0f, area.width, area.height}, d2d_runs, effective);
            Image rendered = renderer.toImage();
            renderer.end();
            if (!rendered.isNull()) {
                painter.drawImage(area, rendered, true);
                return;
            }
        }
    }
    const std::vector<RichLine> lines = splitRichLines(runs_);
    float y = area.y;
    for (std::size_t line_index = 0; line_index < lines.size(); ++line_index) {
        const RichLine& line = lines[line_index];
        float line_own_height = line_height;
        float line_width = 0.0f;
        const std::string prefix =
            listPrefix(list_style_, static_cast<int>(line_index));
        if (!prefix.empty()) {
            line_width += painter.measureText(prefix, font()).width;
        }
        for (const RichSegment& segment : line) {
            if (segment.run->image.has_value()) {
                const Size image_size = segment.run->image_size.isEmpty()
                                            ? segment.run->image->size()
                                            : segment.run->image_size;
                line_width += image_size.width;
                line_own_height = std::max(line_own_height, image_size.height);
                continue;
            }
            if (segment.text.empty()) {
                continue;
            }
            const Font run_font =
                segment.run->bold ? theme().fonts.bodyStrong : font();
            line_width += painter.measureText(segment.text, run_font).width;
        }
        float x = area.x;
        if (alignment_ == TextHAlign::Center) {
            x += std::max(0.0f, (area.width - line_width) * 0.5f);
        } else if (alignment_ == TextHAlign::Right) {
            x += std::max(0.0f, area.width - line_width);
        }
        if (!prefix.empty()) {
            const Font prefix_font = font();
            painter.drawText({x, y, painter.measureText(prefix, prefix_font).width + 2.0f,
                              line_own_height},
                             prefix, prefix_font, theme().palette.text,
                             TextAlignment{TextHAlign::Left, TextVAlign::Middle, effective}, false,
                             false);
            x += painter.measureText(prefix, prefix_font).width;
        }
        for (const RichSegment& segment : line) {
            const TextRun& run = *segment.run;
            if (run.image.has_value()) {
                const Size image_size =
                    run.image_size.isEmpty() ? run.image->size() : run.image_size;
                painter.drawImage({x, y + (line_own_height - image_size.height) * 0.5f,
                                   image_size.width, image_size.height},
                                  *run.image, true);
                x += image_size.width;
                continue;
            }
            if (segment.text.empty()) {
                continue;
            }
            const Font run_font = run.bold ? theme().fonts.bodyStrong : font();
            const Color color = run.color.value_or(theme().palette.text);
            const std::string display =
                effective == TextDirection::RightToLeft ? bidiMirrorText(segment.text)
                                                        : segment.text;
            const Size measured = painter.measureText(display, run_font);
            painter.drawText({x, y, measured.width + 2.0f, line_own_height}, display,
                             run_font, color,
                             TextAlignment{TextHAlign::Left, TextVAlign::Middle, effective},
                             false, false);
            x += measured.width;
        }
        y += line_own_height;
        if (line_index + 1 < lines.size()) {
            y += line_spacing_ + paragraph_spacing_;
        }
    }
}

AccessibleInfo RichTextLabel::accessibility() {
    AccessibleInfo info;
    info.role = AccessibleRole::Text;
    info.text = [this] {
        std::string result;
        for (const auto& run : runs()) result += run.text;
        return result;
    };
    return info;
}

}  // namespace aurora
