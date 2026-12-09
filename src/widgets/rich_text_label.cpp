// Aurora UI: inline rich-text label.
module aurora.ui;

import std;
import :internal;

namespace aurora {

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
    float width = 0.0f;
    float height = textLineHeight(font());
    for (const TextRun& run : runs_) {
        if (run.image.has_value()) {
            const Size image_size = run.image_size.isEmpty() ? run.image->size() : run.image_size;
            width += image_size.width;
            height = std::max(height, image_size.height);
            continue;
        }
        const Font run_font = run.bold ? theme().fonts.bodyStrong : font();
        const Size measured = measureText(run.text, run_font);
        width += measured.width;
        height = std::max(height, measured.height);
    }
    return {width + 2.0f, height};
}

void RichTextLabel::setTextDirection(TextDirection direction) {
    direction_ = direction;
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
    const float total_width =
        std::max(0.0f, sizeHint().width - 2.0f);
    std::string flattened;
    for (const TextRun& run : runs_) {
        flattened += run.text;
    }
    const TextDirection effective =
        direction_ == TextDirection::Auto ? detectTextDirection(flattened) : direction_;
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
    if (uniform_style) {
        const Color color = runs_.front().color.value_or(theme().palette.text);
        painter.drawText(area, flattened, font(), color,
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
    if (!has_image && area.width > 0.0f && area.height > 0.0f) {
        D2DRenderer renderer;
        if (renderer.beginOffscreen(Size{area.width, area.height})) {
            renderer.clear(Color{0, 0, 0, 0});
            std::vector<D2DRenderer::TextDrawRun> d2d_runs;
            d2d_runs.reserve(runs_.size());
            for (const TextRun& run : runs_) {
                d2d_runs.push_back(D2DRenderer::TextDrawRun{
                    .text = run.text,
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
    const bool right_to_left = effective == TextDirection::RightToLeft;
    float x = right_to_left ? area.right() - total_width : area.x;
    std::vector<std::string_view> run_texts;
    run_texts.reserve(runs_.size());
    for (const TextRun& run : runs_) {
        run_texts.push_back(run.text);
    }
    for (int logical_index : bidiRunOrder(run_texts, effective)) {
        const TextRun& run = runs_[static_cast<std::size_t>(logical_index)];
        if (run.image.has_value()) {
            const Size image_size = run.image_size.isEmpty() ? run.image->size() : run.image_size;
            painter.drawImage({x, area.y + (line_height - image_size.height) * 0.5f,
                               image_size.width, image_size.height},
                              *run.image, true);
            x += image_size.width;
            continue;
        }
        if (run.text.empty()) {
            continue;
        }
        const Font run_font = run.bold ? theme().fonts.bodyStrong : font();
        const Color color = run.color.value_or(theme().palette.text);
        const Size measured = painter.measureText(run.text, run_font);
        painter.drawText({x, area.y, measured.width + 2.0f, line_height}, run.text, run_font,
                         color,
                         TextAlignment{TextHAlign::Left, TextVAlign::Middle, effective}, false,
                         false);
        x += measured.width;
    }
}

}  // namespace aurora



