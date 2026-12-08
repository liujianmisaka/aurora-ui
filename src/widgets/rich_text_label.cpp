// Aurora UI: inline rich-text label.
module aurora;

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
    const bool right_to_left = effective == TextDirection::RightToLeft;
    float x = right_to_left ? area.right() - total_width : area.x;
    for (std::size_t index = 0; index < runs_.size(); ++index) {
        const TextRun& run =
            right_to_left ? runs_[runs_.size() - 1 - index] : runs_[index];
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



