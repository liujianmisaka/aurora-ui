// Aurora UI: minimal editable rich-text field.
module aurora.ui;

import std;
import :editing;

namespace aurora {

using detail::nextUtf8Offset;
using detail::previousUtf8Offset;

namespace {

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
    const Position clamped = positionAt(absoluteOffset(position));
    if (!extend_selection) {
        anchor_ = clamped;
    }
    caret_ = clamped;
    update();
}

RichTextEditor::Position RichTextEditor::hitPosition(Point local_position) const {
    if (auto hit = hitParagraph(local_position)) return positionAt(*hit);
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
    if (paintParagraphs(painter)) return;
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
    const bool shift = hasModifier(event.modifiers(), Modifier::Shift);
    const int cursor = absoluteOffset(caret_);
    const auto flat = text();
    if (hasModifier(event.modifiers(), Modifier::Control)) {
        if (event.key() == Key::Z && (shift ? redo() : undo())) event.accept();
        if (event.key() == Key::Y && redo()) event.accept();
        if (event.key() == Key::A) { selectAll(); event.accept(); }
        return;
    }
    if ((event.key() == Key::Left || event.key() == Key::Right) && (!hasSelection() || shift) &&
        detail::needsBidi(utf8ToWide(flat))) {
        if (const auto next = visualNeighbor(cursor, event.key() == Key::Right)) {
            setCaret(positionAt(*next), shift);
            event.accept();
            return;
        }
    }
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
            setCaret(positionAt(target), shift);
            break;
        }
        case Key::Left:
            setCaret(positionAt(!shift && hasSelection() ? selectionStart() :
                static_cast<int>(previousUtf8Offset(flat, cursor))), shift);
            break;
        case Key::Right:
            setCaret(positionAt(!shift && hasSelection() ? selectionEnd() :
                static_cast<int>(nextUtf8Offset(flat, cursor))), shift);
            break;
        case Key::Home:
            setCaret(positionAt(0), shift);
            break;
        case Key::End:
            setCaret(positionAt(static_cast<int>(flat.size())), shift);
            break;
        case Key::Backspace:
            backspace();
            break;
        case Key::Delete: {
            const int end = hasSelection() ? selectionEnd() :
                static_cast<int>(nextUtf8Offset(flat, cursor));
            if (end > selectionStart()) {
                auto before = snapshot();
                splice(selectionStart(), end, {});
                record(std::move(before));
            }
            break;
        }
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
    composition_cursor_ = detail::clusterStart(composition_, event.cursor());
    update();
    event.accept();
}

void RichTextEditor::focusInEvent(FocusEvent& event) {
    Widget::focusInEvent(event);
    update();
}

void RichTextEditor::focusOutEvent(FocusEvent& event) {
    composition_.clear();
    composition_cursor_ = 0;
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
