// Aurora UI: minimal editable rich-text field.
module aurora.ui;

import std;
import :editing;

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

char lowerAscii(char value) {
    return value >= 'A' && value <= 'Z' ? static_cast<char>(value - 'A' + 'a') : value;
}

bool equalsIgnoreCase(std::string_view left, std::string_view right) {
    if (left.size() != right.size()) {
        return false;
    }
    for (std::size_t index = 0; index < left.size(); ++index) {
        if (lowerAscii(left[index]) != lowerAscii(right[index])) {
            return false;
        }
    }
    return true;
}

struct RichSegment {
    const TextRun* run = nullptr;
    int absolute_start = 0;
    std::string text;
};

std::vector<RichSegment> buildSegments(const std::vector<TextRun>& runs) {
    std::vector<RichSegment> segments;
    int absolute = 0;
    for (const TextRun& run : runs) {
        std::size_t start = 0;
        while (start <= run.text.size()) {
            const std::size_t newline = run.text.find('\n', start);
            const std::size_t end = newline == std::string::npos ? run.text.size() : newline;
            if (end > start) {
                segments.push_back(RichSegment{
                    &run, absolute + static_cast<int>(start),
                    run.text.substr(start, end - start)});
            }
            if (newline == std::string::npos) {
                absolute += static_cast<int>(run.text.size());
                break;
            }
            absolute += static_cast<int>(end) + 1;
            start = end + 1;
        }
    }
    return segments;
}

std::vector<std::pair<int, int>> buildLines(std::string_view text) {
    std::vector<std::pair<int, int>> lines;
    int start = 0;
    for (int index = 0; index <= static_cast<int>(text.size()); ++index) {
        if (index == static_cast<int>(text.size()) || text[static_cast<std::size_t>(index)] == '\n') {
            lines.emplace_back(start, index);
            start = index + 1;
        }
    }
    return lines;
}

int lineIndexFor(const std::vector<std::pair<int, int>>& lines, int absolute) {
    for (int index = 0; index < static_cast<int>(lines.size()); ++index) {
        if (absolute <= lines[static_cast<std::size_t>(index)].second) {
            return index;
        }
    }
    return std::max(0, static_cast<int>(lines.size()) - 1);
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

std::string RichTextEditor::composition() const {
    return wideToUtf8(composition_);
}

bool RichTextEditor::findText(std::string_view needle, bool match_case) {
    if (needle.empty()) {
        return false;
    }
    const std::string flattened = text();
    std::size_t found = std::string::npos;
    for (std::size_t index = 0; index + needle.size() <= flattened.size(); ++index) {
        const std::string_view candidate =
            std::string_view(flattened).substr(index, needle.size());
        if (match_case ? candidate == needle : equalsIgnoreCase(candidate, needle)) {
            found = index;
            break;
        }
    }
    if (found == std::string::npos) {
        return false;
    }
    setSelectionRange(static_cast<int>(found), static_cast<int>(found + needle.size()));
    return true;
}

bool RichTextEditor::findNext(bool match_case) {
    if (!hasSelection()) {
        return false;
    }
    const std::string needle = selectedText();
    const int start = std::max(absoluteOffset(anchor_), absoluteOffset(caret_));
    const std::string flattened = text();
    if (start >= static_cast<int>(flattened.size())) {
        return false;
    }
    for (int index = start; index + static_cast<int>(needle.size()) <=
                                  static_cast<int>(flattened.size());
         ++index) {
        const std::string_view candidate = std::string_view(flattened).substr(
            static_cast<std::size_t>(index), needle.size());
        if (match_case ? candidate == needle : equalsIgnoreCase(candidate, needle)) {
            setSelectionRange(index, index + static_cast<int>(needle.size()));
            return true;
        }
    }
    return false;
}

int RichTextEditor::replaceAll(std::string_view needle, std::string_view replacement,
                               bool match_case) {
    if (needle.empty()) {
        return 0;
    }
    const std::string flattened = text();
    std::string result;
    int count = 0;
    std::size_t index = 0;
    while (index < flattened.size()) {
        const std::string_view remaining = std::string_view(flattened).substr(index);
        const bool match =
            remaining.size() >= needle.size() &&
            (match_case ? remaining.substr(0, needle.size()) == needle
                        : equalsIgnoreCase(remaining.substr(0, needle.size()), needle));
        if (match) {
            result += replacement;
            index += needle.size();
            ++count;
        } else {
            result += flattened[index];
            ++index;
        }
    }
    if (count > 0) {
        runs_.clear();
        runs_.push_back(TextRun{.text = std::move(result), .color = color_, .bold = bold_,
                                .italic = italic_});
        caret_ = positionAt(static_cast<int>(text().size()));
        anchor_ = caret_;
        notifyChanged();
    }
    return count;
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

int RichTextEditor::absoluteOffset(Position position) const {
    if (runs_.empty()) {
        return 0;
    }
    const Position clamped = clampPosition(position);
    int offset = 0;
    for (int index = 0; index < clamped.run; ++index) {
        offset += static_cast<int>(runs_[static_cast<std::size_t>(index)].text.size());
    }
    return offset + clamped.offset;
}

RichTextEditor::Position RichTextEditor::positionAt(int absolute_offset) const {
    if (runs_.empty()) {
        return {0, 0};
    }
    int remaining = std::clamp(absolute_offset, 0, static_cast<int>(text().size()));
    for (int index = 0; index < static_cast<int>(runs_.size()); ++index) {
        const int length = static_cast<int>(runs_[static_cast<std::size_t>(index)].text.size());
        if (remaining <= length) {
            return {index, remaining};
        }
        remaining -= length;
    }
    return {static_cast<int>(runs_.size()) - 1,
            static_cast<int>(runs_.back().text.size())};
}

bool RichTextEditor::hasSelection() const {
    return absoluteOffset(caret_) != absoluteOffset(anchor_);
}

std::string RichTextEditor::selectedText() const {
    if (!hasSelection()) {
        return {};
    }
    int start = absoluteOffset(anchor_);
    int end = absoluteOffset(caret_);
    if (start > end) {
        std::swap(start, end);
    }
    const std::string flattened = text();
    return flattened.substr(static_cast<std::size_t>(start),
                            static_cast<std::size_t>(end - start));
}

int RichTextEditor::selectionStart() const {
    return std::min(absoluteOffset(anchor_), absoluteOffset(caret_));
}

int RichTextEditor::selectionEnd() const {
    return std::max(absoluteOffset(anchor_), absoluteOffset(caret_));
}

void RichTextEditor::setSelectionRange(int start, int end) {
    anchor_ = positionAt(start);
    caret_ = positionAt(end);
    update();
}

void RichTextEditor::selectAll() {
    if (runs_.empty()) {
        return;
    }
    anchor_ = positionAt(0);
    caret_ = positionAt(static_cast<int>(text().size()));
    update();
}

void RichTextEditor::clearSelection() {
    anchor_ = clampPosition(caret_);
    update();
}

void RichTextEditor::setSelectionBold(bool bold) {
    if (!hasSelection()) {
        bold_ = bold;
        return;
    }
    int start = absoluteOffset(anchor_);
    int end = absoluteOffset(caret_);
    if (start > end) {
        std::swap(start, end);
    }
    std::vector<TextRun> result;
    int run_start = 0;
    for (const TextRun& run : runs_) {
        const int run_end = run_start + static_cast<int>(run.text.size());
        const int inside_start = std::max(start, run_start);
        const int inside_end = std::min(end, run_end);
        if (inside_start >= inside_end) {
            result.push_back(run);
        } else {
            if (inside_start > run_start) {
                result.push_back(TextRun{run.text.substr(0, static_cast<std::size_t>(inside_start - run_start)),
                                         run.color, run.bold, run.italic});
            }
            result.push_back(TextRun{
                run.text.substr(static_cast<std::size_t>(inside_start - run_start),
                                static_cast<std::size_t>(inside_end - inside_start)),
                run.color, bold, run.italic});
            if (inside_end < run_end) {
                result.push_back(TextRun{
                    run.text.substr(static_cast<std::size_t>(inside_end - run_start)),
                    run.color, run.bold, run.italic});
            }
        }
        run_start = run_end;
    }
    runs_ = std::move(result);
    setSelectionRange(start, end);
    notifyChanged();
}

void RichTextEditor::setSelectionItalic(bool italic) {
    if (!hasSelection()) {
        italic_ = italic;
        return;
    }
    int start = absoluteOffset(anchor_);
    int end = absoluteOffset(caret_);
    if (start > end) {
        std::swap(start, end);
    }
    std::vector<TextRun> result;
    int run_start = 0;
    for (const TextRun& run : runs_) {
        const int run_end = run_start + static_cast<int>(run.text.size());
        const int inside_start = std::max(start, run_start);
        const int inside_end = std::min(end, run_end);
        if (inside_start >= inside_end) {
            result.push_back(run);
        } else {
            if (inside_start > run_start) {
                result.push_back(TextRun{run.text.substr(0, static_cast<std::size_t>(inside_start - run_start)),
                                         run.color, run.bold, run.italic});
            }
            result.push_back(TextRun{
                run.text.substr(static_cast<std::size_t>(inside_start - run_start),
                                static_cast<std::size_t>(inside_end - inside_start)),
                run.color, run.bold, italic});
            if (inside_end < run_end) {
                result.push_back(TextRun{
                    run.text.substr(static_cast<std::size_t>(inside_end - run_start)),
                    run.color, run.bold, run.italic});
            }
        }
        run_start = run_end;
    }
    runs_ = std::move(result);
    setSelectionRange(start, end);
    notifyChanged();
}

void RichTextEditor::setSelectionColor(std::optional<Color> color) {
    if (!hasSelection()) {
        color_ = color;
        return;
    }
    int start = absoluteOffset(anchor_);
    int end = absoluteOffset(caret_);
    if (start > end) {
        std::swap(start, end);
    }
    std::vector<TextRun> result;
    int run_start = 0;
    for (const TextRun& run : runs_) {
        const int run_end = run_start + static_cast<int>(run.text.size());
        const int inside_start = std::max(start, run_start);
        const int inside_end = std::min(end, run_end);
        if (inside_start >= inside_end) {
            result.push_back(run);
        } else {
            if (inside_start > run_start) {
                result.push_back(TextRun{run.text.substr(0, static_cast<std::size_t>(inside_start - run_start)),
                                         run.color, run.bold, run.italic});
            }
            result.push_back(TextRun{
                run.text.substr(static_cast<std::size_t>(inside_start - run_start),
                                static_cast<std::size_t>(inside_end - inside_start)),
                color, run.bold, run.italic});
            if (inside_end < run_end) {
                result.push_back(TextRun{
                    run.text.substr(static_cast<std::size_t>(inside_end - run_start)),
                    run.color, run.bold, run.italic});
            }
        }
        run_start = run_end;
    }
    runs_ = std::move(result);
    setSelectionRange(start, end);
    notifyChanged();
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
        caret_.offset += static_cast<int>(text.size());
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

void RichTextEditor::insertImage(Image image, Size image_size) {
    if (image.isNull()) {
        return;
    }
    const Size size = image_size.isEmpty() ? image.size() : image_size;
    runs_.push_back(TextRun{.text = "\xEF\xBF\xBC", .color = {}, .bold = bold_,
                            .italic = italic_, .image = std::move(image),
                            .image_size = size});
    caret_ = {static_cast<int>(runs_.size()) - 1, 1};
    anchor_ = caret_;
    notifyChanged();
}

void RichTextEditor::setListStyle(ListStyle style) {
    list_style_ = style;
    update();
}

void RichTextEditor::setTextDirection(TextDirection direction) {
    direction_ = direction;
    update();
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
    const std::string flat = text();
    const std::vector<std::pair<int, int>> lines = buildLines(flat);
    const int caret_absolute = absoluteOffset(caret_);
    const int caret_line = lineIndexFor(lines, caret_absolute);
    const int line_start = lines[static_cast<std::size_t>(caret_line)].first;
    const int line_end = lines[static_cast<std::size_t>(caret_line)].second;
    float x = 10.0f;
    for (const RichSegment& segment : buildSegments(runs_)) {
        const int segment_start = segment.absolute_start;
        const int segment_end = segment_start + static_cast<int>(segment.text.size());
        if (segment_start >= line_end || segment_start >= caret_absolute) {
            break;
        }
        if (segment_end <= line_start) {
            continue;
        }
        const int start = std::max(segment_start, line_start);
        const int end = std::min(caret_absolute, segment_end);
        if (end > start) {
            if (segment.run->image.has_value()) {
                const Size image_size = segment.run->image_size.isEmpty()
                                            ? segment.run->image->size()
                                            : segment.run->image_size;
                x += image_size.width;
                continue;
            }
            const Font run_font = segment.run->bold ? theme().fonts.bodyStrong : font();
            x += measureText(std::string_view(segment.text).substr(
                                 static_cast<std::size_t>(start - segment_start),
                                 static_cast<std::size_t>(end - start)),
                             run_font)
                     .width;
        }
    }
    return x;
}

void RichTextEditor::setCaret(Position position, bool extend_selection) {
    const Position clamped = clampPosition(position);
    if (!extend_selection) {
        anchor_ = clamped;
    }
    caret_ = clamped;
    update();
}

RichTextEditor::Position RichTextEditor::hitPosition(Point local_position) const {
    if (runs_.empty()) {
        return {0, 0};
    }
    const std::string flat = text();
    const std::vector<std::pair<int, int>> lines = buildLines(flat);
    const float line_height = std::max(1.0f, textLineHeight(font()));
    const int caret_line = std::clamp(
        static_cast<int>(std::floor((local_position.y - 8.0f) / line_height)), 0,
        static_cast<int>(lines.size()) - 1);
    const int line_start = lines[static_cast<std::size_t>(caret_line)].first;
    const int line_end = lines[static_cast<std::size_t>(caret_line)].second;
    const TextDirection effective =
        direction_ == TextDirection::Auto ? detectTextDirection(flat) : direction_;
    const bool right_to_left = effective == TextDirection::RightToLeft;
    const float list_indent = list_style_ == ListStyle::None ? 0.0f : 18.0f;
    std::vector<std::string_view> run_texts;
    run_texts.reserve(runs_.size());
    for (const TextRun& run : runs_) {
        run_texts.push_back(run.text);
    }
    const std::vector<int> visual_order = bidiRunOrder(run_texts, effective);
    std::vector<int> rank(runs_.size(), 0);
    for (std::size_t position = 0; position < visual_order.size(); ++position) {
        rank[static_cast<std::size_t>(visual_order[position])] = static_cast<int>(position);
    }
    std::vector<const RichSegment*> line_segments;
    const std::vector<RichSegment> hit_segments = buildSegments(runs_);
    for (const RichSegment& segment : hit_segments) {
        const int segment_start = segment.absolute_start;
        const int segment_end = segment_start + static_cast<int>(segment.text.size());
        if (segment_end <= line_start || segment_start >= line_end) {
            continue;
        }
        line_segments.push_back(&segment);
    }
    std::stable_sort(line_segments.begin(), line_segments.end(),
                     [&](const RichSegment* left, const RichSegment* right) {
                         const auto index_of = [&](const RichSegment* segment) {
                             return static_cast<std::size_t>(segment->run - runs_.data());
                         };
                         return rank[index_of(left)] < rank[index_of(right)];
                     });
    float line_width = 0.0f;
    for (const RichSegment* segment : line_segments) {
        if (segment->run->image.has_value()) {
            line_width += segment->run->image_size.isEmpty()
                              ? segment->run->image->size().width
                              : segment->run->image_size.width;
        } else {
            const Font run_font = segment->run->bold ? theme().fonts.bodyStrong : font();
            line_width += measureText(segment->text, run_font).width;
        }
    }
    const float content_left = 10.0f + list_indent;
    const float line_origin =
        right_to_left ? std::max(content_left, rect().width - 10.0f - line_width)
                      : content_left;
    const float target = local_position.x - line_origin;
    int best = line_start;
    float best_distance = std::numeric_limits<float>::max();
    float accumulated = 0.0f;
    for (const RichSegment* segment : line_segments) {
        const int segment_start = segment->absolute_start;
        if (segment->run->image.has_value()) {
            const float width = segment->run->image_size.isEmpty()
                                    ? segment->run->image->size().width
                                    : segment->run->image_size.width;
            const float distance = std::abs(accumulated + width * 0.5f - target);
            if (distance < best_distance) {
                best_distance = distance;
                best = segment_start;
            }
            accumulated += width;
            continue;
        }
        const Font run_font = segment->run->bold ? theme().fonts.bodyStrong : font();
        TextDirection segment_direction = detectTextDirection(segment->text);
        if (segment_direction == TextDirection::Auto) {
            segment_direction = effective;
        }
        const bool segment_rtl = segment_direction == TextDirection::RightToLeft;
        const float segment_width = measureText(segment->text, run_font).width;
        for (int offset = 0; offset <= static_cast<int>(segment->text.size());) {
            const float raw_prefix =
                measureText(std::string_view(segment->text).substr(
                                0, static_cast<std::size_t>(offset)),
                            run_font)
                    .width;
            const float prefix = std::clamp(raw_prefix, 0.0f, segment_width);
            const float boundary =
                accumulated + (segment_rtl ? segment_width - prefix : prefix);
            const float distance = std::abs(boundary - target);
            if (distance <= best_distance) {
                best_distance = distance;
                best = segment_start + offset;
            }
            if (offset == static_cast<int>(segment->text.size())) {
                break;
            }
            offset = static_cast<int>(nextUtf8Offset(
                segment->text, static_cast<std::size_t>(offset)));
        }
        accumulated += segment_width;
    }
    return positionAt(best);
}

void RichTextEditor::paintEvent(PaintEvent& event) {
    const detail::EditableTextScope editable;
    Painter& painter = event.painter();
    const Theme& current_theme = theme();
    const Rect area = rect();
    painter.fillRoundedRect(area, current_theme.metrics.controlRadius,
                            current_theme.palette.surfaceAlt);
    painter.drawRoundedRect(area, current_theme.metrics.controlRadius,
                            hasFocus() ? current_theme.palette.accent
                                       : current_theme.palette.border);
    const std::string flat = text();
    const std::vector<RichSegment> segments = buildSegments(runs_);
    const std::vector<std::pair<int, int>> lines = buildLines(flat);
    const float line_height = std::max(1.0f, textLineHeight(font()));
    const float left = area.x + 10.0f;
    const float top = area.y + 8.0f;
    const TextDirection effective =
        direction_ == TextDirection::Auto ? detectTextDirection(text()) : direction_;
    const bool right_to_left = effective == TextDirection::RightToLeft;
    int selection_start = absoluteOffset(anchor_);
    int selection_end = absoluteOffset(caret_);
    if (selection_start > selection_end) {
        std::swap(selection_start, selection_end);
    }
    std::vector<std::string_view> run_texts;
    run_texts.reserve(runs_.size());
    for (const TextRun& run : runs_) {
        run_texts.push_back(run.text);
    }
    const std::vector<int> visual_order = bidiRunOrder(run_texts, effective);
    std::vector<int> rank(runs_.size(), 0);
    for (std::size_t position = 0; position < visual_order.size(); ++position) {
        rank[static_cast<std::size_t>(visual_order[position])] = static_cast<int>(position);
    }

    for (int line_index = 0; line_index < static_cast<int>(lines.size()); ++line_index) {
        const auto [line_start, line_end] = lines[static_cast<std::size_t>(line_index)];
        const float y = top + static_cast<float>(line_index) * line_height;
        float line_width = 0.0f;
        if (right_to_left) {
            for (const RichSegment& segment : segments) {
                const int segment_start = segment.absolute_start;
                const int segment_end = segment_start + static_cast<int>(segment.text.size());
                if (segment_end <= line_start) {
                    continue;
                }
                if (segment_start >= line_end) {
                    break;
                }
                if (segment.run->image.has_value()) {
                    line_width += segment.run->image_size.isEmpty()
                                      ? segment.run->image->size().width
                                      : segment.run->image_size.width;
                } else {
                    const int local_start = std::max(segment_start, line_start) - segment_start;
                    const int local_end = std::min(segment_end, line_end) - segment_start;
                    const Font run_font =
                        segment.run->bold ? current_theme.fonts.bodyStrong : font();
                    line_width += painter
                                      .measureText(std::string_view(segment.text).substr(
                                                       static_cast<std::size_t>(local_start),
                                                       static_cast<std::size_t>(local_end - local_start)),
                                                   run_font)
                                      .width;
                }
            }
        }
        float x = right_to_left ? area.right() - 10.0f - line_width : left;
        std::vector<const RichSegment*> line_segments;
        for (const RichSegment& segment : segments) {
            const int segment_start = segment.absolute_start;
            const int segment_end = segment_start + static_cast<int>(segment.text.size());
            if (segment_end <= line_start || segment_start >= line_end) {
                continue;
            }
            line_segments.push_back(&segment);
        }
        std::stable_sort(line_segments.begin(), line_segments.end(),
                         [&](const RichSegment* left, const RichSegment* right) {
                             const auto index_of = [&](const RichSegment* segment) {
                                 return static_cast<std::size_t>(segment->run - runs_.data());
                             };
                             return rank[index_of(left)] < rank[index_of(right)];
                         });
        for (const RichSegment* segment_pointer : line_segments) {
            const RichSegment& segment = *segment_pointer;
            const int segment_start = segment.absolute_start;
            const int segment_end = segment_start + static_cast<int>(segment.text.size());
            const int local_start = std::max(segment_start, line_start) - segment_start;
            const int local_end = std::min(segment_end, line_end) - segment_start;
            if (local_end <= local_start) {
                continue;
            }
            if (segment.run->image.has_value()) {
                const Size image_size = segment.run->image_size.isEmpty()
                                            ? segment.run->image->size()
                                            : segment.run->image_size;
                painter.drawImage({x, y, image_size.width, image_size.height},
                                  *segment.run->image, true);
                x += image_size.width;
                continue;
            }
            const std::string_view visible =
                std::string_view(segment.text).substr(static_cast<std::size_t>(local_start),
                                                      static_cast<std::size_t>(local_end - local_start));
            const Font run_font =
                segment.run->bold ? current_theme.fonts.bodyStrong : font();
            const Size measured = painter.measureText(visible, run_font);
            TextDirection segment_direction = detectTextDirection(segment.text);
            if (segment_direction == TextDirection::Auto) {
                segment_direction = effective;
            }
            const bool segment_rtl = segment_direction == TextDirection::RightToLeft;
            const int absolute_start = segment_start + local_start;
            const int absolute_end = segment_start + local_end;
            const int selected_start = std::max(absolute_start, selection_start);
            const int selected_end = std::min(absolute_end, selection_end);
            if (selected_start < selected_end) {
                const float prefix = painter
                                         .measureText(std::string_view(segment.text).substr(
                                                          static_cast<std::size_t>(local_start),
                                                          static_cast<std::size_t>(selected_start - absolute_start)),
                                                      run_font)
                                         .width;
                const float selected = painter
                                           .measureText(std::string_view(segment.text).substr(
                                                            static_cast<std::size_t>(selected_start - segment_start),
                                                            static_cast<std::size_t>(selected_end - selected_start)),
                                                        run_font)
                                           .width;
                const float highlight_x =
                    segment_rtl ? x + measured.width - prefix - selected : x + prefix;
                painter.fillRect({highlight_x, y, selected, line_height},
                                 current_theme.palette.selection);
            }
            painter.drawText({x, y, measured.width + 2.0f, line_height}, visible, run_font,
                             segment.run->color.value_or(current_theme.palette.text),
                             TextAlignment{TextHAlign::Left, TextVAlign::Middle, segment_direction},
                             false, false);
            x += measured.width;
        }
    }

    const int caret_absolute = absoluteOffset(caret_);
    const int caret_line = lineIndexFor(lines, caret_absolute);
    const auto [caret_line_start, caret_line_end] =
        lines[static_cast<std::size_t>(caret_line)];
    std::vector<const RichSegment*> caret_segments;
    for (const RichSegment& segment : segments) {
        const int segment_start = segment.absolute_start;
        const int segment_end = segment_start + static_cast<int>(segment.text.size());
        if (segment_end <= caret_line_start || segment_start >= caret_line_end) {
            continue;
        }
        caret_segments.push_back(&segment);
    }
    std::stable_sort(caret_segments.begin(), caret_segments.end(),
                     [&](const RichSegment* left, const RichSegment* right) {
                         const auto index_of = [&](const RichSegment* segment) {
                             return static_cast<std::size_t>(segment->run - runs_.data());
                         };
                         return rank[index_of(left)] < rank[index_of(right)];
                     });
    const auto segment_width = [&](const RichSegment& segment) {
        if (segment.run->image.has_value()) {
            return segment.run->image_size.isEmpty() ? segment.run->image->size().width
                                                      : segment.run->image_size.width;
        }
        const Font run_font = segment.run->bold ? current_theme.fonts.bodyStrong : font();
        return painter.measureText(segment.text, run_font).width;
    };
    const RichSegment* caret_segment = nullptr;
    for (const RichSegment& segment : segments) {
        const int segment_start = segment.absolute_start;
        const int segment_end = segment_start + static_cast<int>(segment.text.size());
        if (segment_end < caret_line_start || segment_start > caret_line_end) {
            continue;
        }
        if (caret_absolute >= segment_start && caret_absolute <= segment_end) {
            caret_segment = &segment;
            break;
        }
    }
    float caret_position = 0.0f;
    if (caret_segment != nullptr) {
        float accumulated = 0.0f;
        for (const RichSegment* segment : caret_segments) {
            if (segment == caret_segment) {
                break;
            }
            accumulated += segment_width(*segment);
        }
        const int segment_start = caret_segment->absolute_start;
        const int segment_end = segment_start + static_cast<int>(caret_segment->text.size());
        const float width = segment_width(*caret_segment);
        TextDirection segment_direction = detectTextDirection(caret_segment->text);
        if (segment_direction == TextDirection::Auto) {
            segment_direction = effective;
        }
        const bool segment_rtl = segment_direction == TextDirection::RightToLeft;
        float local = 0.0f;
        if (caret_absolute <= segment_start) {
            local = segment_rtl ? width : 0.0f;
        } else if (caret_absolute >= segment_end) {
            local = segment_rtl ? 0.0f : width;
        } else if (caret_segment->run->image.has_value()) {
            local = segment_rtl ? 0.0f : width;
        } else {
            const Font run_font =
                caret_segment->run->bold ? current_theme.fonts.bodyStrong : font();
            const float prefix =
                painter
                    .measureText(std::string_view(caret_segment->text).substr(
                                     0, static_cast<std::size_t>(caret_absolute - segment_start)),
                                 run_font)
                    .width;
            local = segment_rtl ? width - prefix : prefix;
        }
        caret_position = accumulated + local;
    }
    float caret_line_width = 0.0f;
    for (const RichSegment* segment : caret_segments) {
        caret_line_width += segment_width(*segment);
    }
    const float caret_line_origin =
        right_to_left ? area.right() - 10.0f - caret_line_width : left;
    const float caret_x = caret_line_origin + caret_position;
    const float caret_y = top + static_cast<float>(caret_line) * line_height;
    const Point window_origin = mapToWindow({0.0f, 0.0f});
    caret_rect_ = {window_origin.x + caret_x, window_origin.y + caret_y, 2.0f, line_height};
    if (hasFocus() && !composition_.empty()) {
        const std::string composition_text = wideToUtf8(composition_);
        const Size composition_size = painter.measureText(composition_text, font());
        painter.drawText({caret_x, caret_y, composition_size.width + 2.0f, line_height},
                         composition_text, font(), current_theme.palette.text,
                         TextAlignment{TextHAlign::Left, TextVAlign::Middle}, false, false);
        painter.drawLine({caret_x, caret_y + line_height - 1.0f},
                         {caret_x + composition_size.width, caret_y + line_height - 1.0f},
                         current_theme.palette.accent, 1.0f);
    }
    if (hasFocus()) {
        painter.drawLine({caret_x, caret_y}, {caret_x, caret_y + line_height},
                         current_theme.palette.text, 1.5f);
    }
}

Rect RichTextEditor::caretRect() const {
    return caret_rect_;
}

void RichTextEditor::mousePressEvent(MouseEvent& event) {
    setFocus();
    if (runs_.empty()) {
        caret_ = {0, 0};
        anchor_ = caret_;
        event.accept();
        return;
    }
    setCaret(hitPosition({event.position().x - rect().x, event.position().y - rect().y}), false);
    selecting_ = true;
    event.accept();
}

void RichTextEditor::mouseMoveEvent(MouseEvent& event) {
    if (selecting_) {
        setCaret(hitPosition({event.position().x - rect().x, event.position().y - rect().y}), true);
        event.accept();
    }
}

void RichTextEditor::mouseReleaseEvent(MouseEvent& event) {
    if (selecting_) {
        setCaret(hitPosition({event.position().x - rect().x, event.position().y - rect().y}), true);
        selecting_ = false;
        event.accept();
    }
}

void RichTextEditor::keyPressEvent(KeyEvent& event) {
    ensureRun();
    caret_ = clampPosition(caret_);
    TextRun& run = runs_[static_cast<std::size_t>(caret_.run)];
    switch (event.key()) {
        case Key::Enter:
            insertText("\n");
            break;
        case Key::Up:
        case Key::Down: {
            const std::vector<std::pair<int, int>> lines = buildLines(text());
            const int absolute = absoluteOffset(caret_);
            const int line_index = lineIndexFor(lines, absolute);
            const int column = absolute - lines[static_cast<std::size_t>(line_index)].first;
            const int target_line =
                std::clamp(event.key() == Key::Up ? line_index - 1 : line_index + 1, 0,
                           static_cast<int>(lines.size()) - 1);
            const auto [target_start, target_end] =
                lines[static_cast<std::size_t>(target_line)];
            const int target = target_start + std::min(column, target_end - target_start);
            setCaret(positionAt(target), hasModifier(event.modifiers(), Modifier::Shift));
            break;
        }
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
    composition_.clear();
    composition_cursor_ = 0;
    insertText(event.text());
    event.accept();
}

void RichTextEditor::compositionEvent(CompositionEvent& event) {
    if (!isEnabled() || !hasFocus()) {
        return;
    }
    composition_ = utf8ToWide(event.text());
    composition_cursor_ =
        std::clamp(event.cursor(), 0, static_cast<int>(composition_.size()));
    update();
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

AccessibleInfo RichTextEditor::accessibility() {
    AccessibleInfo info;
    info.role = AccessibleRole::Edit;
    info.text = [this] { return text(); };
    info.selection = [this] {
        const auto content = text();
        const auto position = [&](int offset) {
            return static_cast<int>(utf8ToWide(std::string_view(content).substr(
                0, static_cast<std::size_t>(offset))).size());
        };
        return std::pair{position(selectionStart()), position(selectionEnd())};
    };
    return info;
}

}  // namespace aurora
