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

Size RichTextLabel::sizeHint() const {
    float width = 0.0f;
    float height = textLineHeight(font());
    for (const TextRun& run : runs_) {
        const Font run_font = run.bold ? theme().fonts.bodyStrong : font();
        const Size measured = measureText(run.text, run_font);
        width += measured.width;
        height = std::max(height, measured.height);
    }
    return {width + 2.0f, height};
}

void RichTextLabel::paintEvent(PaintEvent& event) {
    Painter& painter = event.painter();
    const Rect area = rect();
    float x = area.x;
    const float line_height = std::max(1.0f, textLineHeight(font()));
    for (const TextRun& run : runs_) {
        if (run.text.empty()) {
            continue;
        }
        const Font run_font = run.bold ? theme().fonts.bodyStrong : font();
        const Color color = run.color.value_or(theme().palette.text);
        const Size measured = painter.measureText(run.text, run_font);
        painter.drawText({x, area.y, measured.width + 2.0f, line_height}, run.text, run_font,
                         color, TextAlignment{TextHAlign::Left, TextVAlign::Middle}, false,
                         false);
        x += measured.width;
    }
}

}  // namespace aurora
