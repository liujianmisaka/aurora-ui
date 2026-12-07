// Aurora UI: minimal editable rich-text field.
module aurora;

import std;
import :internal;

namespace aurora {

namespace {

std::size_t previousUtf8Offset(const std::string& text, std::size_t offset) {
    if (offset == 0) {
        return 0;
    }
    --offset;
    while (offset > 0 && (static_cast<unsigned char>(text[offset]) & 0xC0U) == 0x80U) {
        --offset;
    }
    return offset;
}

std::size_t nextUtf8Offset(const std::string& text, std::size_t offset) {
    if (offset >= text.size()) {
        return text.size();
    }
    ++offset;
    while (offset < text.size() && (static_cast<unsigned char>(text[offset]) & 0xC0U) == 0x80U) {
        ++offset;
    }
    return offset;
}

bool sameStyle(const TextRun& run, bool bold, bool italic, const std::optional<Color>& color) {
    return run.bold == bold && run.italic == italic && run.color == color;
}

}  // namespace

RichTextEditor::RichTextEditor() : Widget("RichTextEditor") {
    setFocusPolicy(FocusPolicy::StrongFocus);
}

void RichTextEditor::setRuns(std::vector<TextRun> runs) {
    runs_ = std::move(runs);
    caret_ = clampPosition({0, 0});
    update();
}

std::string RichTextEditor::text() const {
    std::string result;
    for (const TextRun& run : runs_) {
        result += run.text;
    }
    return result;
}

void RichTextEditor::setBold(bool bold) {
    bold_ = bold;
}

void RichTextEditor::setItalic(bool italic) {
    italic_ = italic;
}

void RichTextEditor::setColor(std::optional<Color> color) {
    color_ = color;
}

void RichTextEditor::ensureRun() {
    if (runs_.empty()) {
        runs_.push_back(TextRun{.text = {}, .color = color_, .bold = bold_, .italic = italic_});
        caret_ = {0, 0};
    }
}

RichTextEditor::Position RichTextEditor::clampPosition(Position position) const {
    if (runs_.empty()) {
        return {0, 0};
    }
    position.run = std::clamp(position.run, 0, static_cast<int>(runs_.size()) - 1);
    const int length = static_cast<int>(runs_[static_cast<std::size_t>(position.run)].text.size());
    position.offset = std::clamp(position.offset, 0, length);
    return position;
}

void RichTextEditor::insertText(std::string text) {
    if (text.empty()) {
        return;
    }
    ensureRun();
    caret_ = clampPosition(caret_);
    TextRun& run = runs_[static_cast<std::size_t>(caret_.run)];
    if (caret_.offset == static_cast<int>(run.text.size()) &&
        sameStyle(run, bold_, italic_, color_)) {
        run.text += text;
    } else {
        const std::string before = run.text.substr(0, static_cast<std::size_t>(caret_.offset));
        const std::string after = run.text.substr(static_cast<std::size_t>(caret_.offset));
        run.text = before;
        TextRun inserted{.text = std::move(text), .color = color_, .bold = bold_,
                         .italic = italic_};
        const int insert_index = caret_.run + 1;
        runs_.insert(runs_.begin() + insert_index, std::move(inserted));
        if (!after.empty()) {
            TextRun tail{.text = after, .color = run.color, .bold = run.bold, .italic = run.italic};
            runs_.insert(runs_.begin() + insert_index + 1, std::move(tail));
        }
        caret_ = {insert_index, static_cast<int>(runs_[static_cast<std::size_t>(insert_index)].text.size())};
    }
    notifyChanged();
}

void RichTextEditor::backspace() {
    ensureRun();
    caret_ = clampPosition(caret_);
    TextRun& run = runs_[static_cast<std::size_t>(caret_.run)];
    if (caret_.offset > 0) {
        const std::size_t previous =
            previousUtf8Offset(run.text, static_cast<std::size_t>(caret_.offset));
        run.text.erase(previous, static_cast<std::size_t>(caret_.offset) - previous);
        caret_.offset = static_cast<int>(previous);
    } else if (caret_.run > 0) {
        TextRun& previous_run = runs_[static_cast<std::size_t>(caret_.run - 1)];
        caret_ = {caret_.run - 1, static_cast<int>(previous_run.text.size())};
        runs_.erase(runs_.begin() + caret_.run + 1);
    }
    if (run.text.empty() && runs_.size() > 1) {
        runs_.erase(runs_.begin() + caret_.run);
        caret_ = clampPosition({caret_.run, 0});
    }
    notifyChanged();
}

void RichTextEditor::clear() {
    runs_.clear();
    caret_ = {0, 0};
    notifyChanged();
}

Size RichTextEditor::sizeHint() const {
    float width = 0.0f;
    for (const TextRun& run : runs_) {
        const Font run_font = run.bold ? theme().fonts.bodyStrong : font();
        width += measureText(run.text, run_font).width;
    }
    return {std::max(180.0f, width + 20.0f), 34.0f};
}

float RichTextEditor::caretX() const {
    if (runs_.empty()) {
        return 10.0f;
    }
    const Position position = clampPosition(caret_);
    float x = 10.0f;
    for (int index = 0; index < position.run; ++index) {
        const TextRun& run = runs_[static_cast<std::size_t>(index)];
        x += measureText(run.text, run.bold ? theme().fonts.bodyStrong : font()).width;
    }
    const TextRun& run = runs_[static_cast<std::size_t>(position.run)];
    x += measureText(run.text.substr(0, static_cast<std::size_t>(position.offset)),
                     run.bold ? theme().fonts.bodyStrong : font())
             .width;
    return x;
}

void RichTextEditor::paintEvent(PaintEvent& event) {
    Painter& painter = event.painter();
    const Theme& current_theme = theme();
    const Rect area = rect();
    painter.fillRoundedRect(area, current_theme.metrics.controlRadius,
                            current_theme.palette.surfaceAlt);
    painter.drawRoundedRect(area, current_theme.metrics.controlRadius,
                            hasFocus() ? current_theme.palette.accent
                                       : current_theme.palette.border);
    float x = area.x + 10.0f;
    const float line_height = std::max(1.0f, textLineHeight(font()));
    const float y = area.y + (area.height - line_height) * 0.5f;
    for (const TextRun& run : runs_) {
        if (run.text.empty()) {
            continue;
        }
        const Font run_font = run.bold ? current_theme.fonts.bodyStrong : font();
        const Size measured = painter.measureText(run.text, run_font);
        painter.drawText({x, y, measured.width + 2.0f, line_height}, run.text, run_font,
                         run.color.value_or(current_theme.palette.text),
                         TextAlignment{TextHAlign::Left, TextVAlign::Middle}, false, false);
        x += measured.width;
    }
    if (hasFocus()) {
        painter.drawLine({area.x + caretX(), y}, {area.x + caretX(), y + line_height},
                         current_theme.palette.text, 1.5f);
    }
}

void RichTextEditor::mousePressEvent(MouseEvent& event) {
    setFocus();
    if (runs_.empty()) {
        caret_ = {0, 0};
        event.accept();
        return;
    }
    const float target = event.position().x - rect().x - 10.0f;
    float x = 0.0f;
    Position best{0, 0};
    float best_distance = std::numeric_limits<float>::max();
    for (int run_index = 0; run_index < static_cast<int>(runs_.size()); ++run_index) {
        const TextRun& run = runs_[static_cast<std::size_t>(run_index)];
        const Font run_font = run.bold ? theme().fonts.bodyStrong : font();
        const std::size_t length = run.text.size();
        std::size_t offset = 0;
        while (offset <= length) {
            const float width = measureText(run.text.substr(0, offset), run_font).width;
            const float distance = std::abs(x + width - target);
            if (distance < best_distance) {
                best_distance = distance;
                best = {run_index, static_cast<int>(offset)};
            }
            if (offset == length) {
                break;
            }
            offset = nextUtf8Offset(run.text, offset);
        }
        x += measureText(run.text, run_font).width;
    }
    caret_ = best;
    event.accept();
}

void RichTextEditor::keyPressEvent(KeyEvent& event) {
    ensureRun();
    caret_ = clampPosition(caret_);
    TextRun& run = runs_[static_cast<std::size_t>(caret_.run)];
    switch (event.key()) {
        case Key::Left:
            if (caret_.offset > 0) {
                caret_.offset = static_cast<int>(
                    previousUtf8Offset(run.text, static_cast<std::size_t>(caret_.offset)));
            } else if (caret_.run > 0) {
                caret_ = {caret_.run - 1,
                          static_cast<int>(runs_[static_cast<std::size_t>(caret_.run - 1)].text.size())};
            }
            break;
        case Key::Right:
            if (caret_.offset < static_cast<int>(run.text.size())) {
                caret_.offset = static_cast<int>(
                    nextUtf8Offset(run.text, static_cast<std::size_t>(caret_.offset)));
            } else if (caret_.run + 1 < static_cast<int>(runs_.size())) {
                caret_ = {caret_.run + 1, 0};
            }
            break;
        case Key::Home:
            caret_ = {0, 0};
            break;
        case Key::End:
            caret_ = {static_cast<int>(runs_.size()) - 1,
                      static_cast<int>(runs_.back().text.size())};
            break;
        case Key::Backspace:
            backspace();
            break;
        case Key::Delete:
            if (caret_.offset < static_cast<int>(run.text.size())) {
                const std::size_t next =
                    nextUtf8Offset(run.text, static_cast<std::size_t>(caret_.offset));
                run.text.erase(static_cast<std::size_t>(caret_.offset),
                               next - static_cast<std::size_t>(caret_.offset));
                notifyChanged();
            }
            break;
        default:
            Widget::keyPressEvent(event);
            return;
    }
    update();
    event.accept();
}

void RichTextEditor::textInputEvent(TextInputEvent& event) {
    if (!isEnabled() || !hasFocus()) {
        return;
    }
    insertText(event.text());
    event.accept();
}

void RichTextEditor::focusInEvent(FocusEvent& event) {
    Widget::focusInEvent(event);
    update();
}

void RichTextEditor::focusOutEvent(FocusEvent& event) {
    Widget::focusOutEvent(event);
    update();
}

void RichTextEditor::notifyChanged() {
    update();
    textChanged.emit();
}

}  // namespace aurora

