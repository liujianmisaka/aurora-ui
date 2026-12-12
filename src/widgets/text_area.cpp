// Aurora UI: multi-line plain-text editor.
module aurora.ui;

import std;
import :editing;

namespace aurora {

namespace {

bool isHighSurrogate(wchar_t character) {
    return character >= 0xD800 && character <= 0xDBFF;
}

bool isLowSurrogate(wchar_t character) {
    return character >= 0xDC00 && character <= 0xDFFF;
}

bool isCombiningMark(wchar_t character) {
    const std::uint32_t code = static_cast<std::uint32_t>(character);
    return (code >= 0x0300 && code <= 0x036F) || (code >= 0x1AB0 && code <= 0x1AFF) ||
           (code >= 0x1DC0 && code <= 0x1DFF) || (code >= 0x20D0 && code <= 0x20FF) ||
           (code >= 0xFE20 && code <= 0xFE2F);
}

// UTF-16 offsets are public. Never put the caret between a base and its
// combining marks or in a surrogate pair, including after vertical movement.
int clusterStart(const std::wstring& line, int position) {
    if (position == static_cast<int>(line.size())) {
        return position;
    }
    while (position > 0 && isCombiningMark(line[static_cast<std::size_t>(position)])) {
        --position;
    }
    if (position > 0 && isLowSurrogate(line[static_cast<std::size_t>(position)]) &&
        isHighSurrogate(line[static_cast<std::size_t>(position - 1)])) {
        --position;
    }
    return position;
}

int previousGrapheme(const std::wstring& line, int position) {
    return position > 0 ? clusterStart(line, position - 1) : 0;
}

int nextGrapheme(const std::wstring& line, int position) {
    const int length = static_cast<int>(line.size());
    if (position >= length) {
        return length;
    }
    int next = position + 1;
    if (next < length && isHighSurrogate(line[static_cast<std::size_t>(position)]) &&
        isLowSurrogate(line[static_cast<std::size_t>(next)])) {
        ++next;
    }
    while (next < length && isCombiningMark(line[static_cast<std::size_t>(next)])) {
        ++next;
    }
    return next;
}

std::vector<std::wstring> splitLines(const std::wstring& wide) {
    std::vector<std::wstring> lines;
    std::size_t start = 0;
    while (start <= wide.size()) {
        const std::size_t newline = wide.find(L'\n', start);
        std::wstring line = wide.substr(start, newline == std::wstring::npos
                                                  ? std::wstring::npos
                                                  : newline - start);
        if (!line.empty() && line.back() == L'\r') {
            line.pop_back();
        }
        lines.push_back(std::move(line));
        if (newline == std::wstring::npos) {
            break;
        }
        start = newline + 1;
    }
    if (lines.empty()) {
        lines.emplace_back();
    }
    return lines;
}

}  // namespace

TextArea::TextArea(std::string text) : Widget("TextArea") {
    setFocusPolicy(FocusPolicy::StrongFocus);
    setText(std::move(text));
}

TextArea::~TextArea() = default;

const std::wstring& TextArea::lineAt(int index) const {
    static const std::wstring empty;
    if (lines_.empty()) {
        return empty;
    }
    return lines_[static_cast<std::size_t>(std::clamp(index, 0, lineCount() - 1))];
}

std::wstring& TextArea::lineAt(int index) {
    static std::wstring fallback;
    if (lines_.empty()) {
        lines_.emplace_back();
    }
    return lines_[static_cast<std::size_t>(std::clamp(index, 0, lineCount() - 1))];
}

int TextArea::lineCount() const noexcept {
    return static_cast<int>(lines_.size());
}

std::string TextArea::text() const {
    std::string result;
    for (std::size_t index = 0; index < lines_.size(); ++index) {
        if (index != 0) {
            result += '\n';
        }
        result += wideToUtf8(lines_[index]);
    }
    return result;
}

void TextArea::setText(std::string text) {
    lines_ = splitLines(utf8ToWide(text));
    caret_line_ = 0;
    caret_column_ = 0;
    scroll_line_ = 0;
    undo_stack_.clear();
    redo_stack_.clear();
    notifyTextChanged();
}

std::string TextArea::placeholder() const {
    return wideToUtf8(placeholder_);
}

std::string TextArea::composition() const {
    return wideToUtf8(composition_);
}

Rect TextArea::caretRect() const {
    const Rect area = boundsInWindow();
    const float line_height = std::max(1.0f, cached_line_height_ > 0.0f
                                                  ? cached_line_height_
                                                  : textLineHeight(font()));
    const std::wstring& line = lineAt(caret_line_);
    const int column = std::clamp(caret_column_, 0, static_cast<int>(line.size()));
    const Size prefix = measureText(wideToUtf8(line.substr(0, static_cast<std::size_t>(column))),
                                    font());
    const float x = effectiveDirection() == TextDirection::RightToLeft
                        ? area.x + area.width - 8.0f - prefix.width
                        : area.x + 8.0f + prefix.width;
    return {x, area.y + 8.0f + static_cast<float>(caret_line_ - scroll_line_) * line_height,
            2.0f, line_height};
}

void TextArea::compositionEvent(CompositionEvent& event) {
    if (!isEnabled() || read_only_) {
        return;
    }
    composition_ = utf8ToWide(event.text());
    composition_cursor_ =
        std::clamp(event.cursor(), 0, static_cast<int>(composition_.size()));
    scrollToCursor();
    update();
}

void TextArea::setPlaceholder(std::string placeholder) {
    placeholder_ = utf8ToWide(placeholder);
    update();
}

void TextArea::setReadOnly(bool read_only) {
    read_only_ = read_only;
    update();
}

void TextArea::setCursorPosition(int line, int column) {
    caret_line_ = std::clamp(line, 0, lineCount() - 1);
    caret_column_ = column;
    clampCursor();
    scrollToCursor();
    update();
}

void TextArea::setTextDirection(TextDirection direction) {
    direction_ = direction;
    update();
}

TextDirection TextArea::effectiveDirection() const {
    if (direction_ != TextDirection::Auto) {
        return direction_;
    }
    return detectTextDirection(text());
}

void TextArea::clampCursor() {
    if (lines_.empty()) {
        lines_.emplace_back();
    }
    caret_line_ = std::clamp(caret_line_, 0, lineCount() - 1);
    const auto& text = lineAt(caret_line_);
    caret_column_ = clusterStart(text, std::clamp(caret_column_, 0, static_cast<int>(text.size())));
}

void TextArea::scrollToCursor() {
    const float line_height = std::max(1.0f, cached_line_height_);
    const Rect area = rect();
    const int visible = std::max(1, static_cast<int>((area.height - 12.0f) / line_height));
    if (caret_line_ < scroll_line_) {
        scroll_line_ = caret_line_;
    } else if (caret_line_ >= scroll_line_ + visible) {
        scroll_line_ = caret_line_ - visible + 1;
    }
    scroll_line_ = std::clamp(scroll_line_, 0, std::max(0, lineCount() - visible));
}

Size TextArea::sizeHint() const {
    return {360.0f, 160.0f};
}

void TextArea::paintEvent(PaintEvent& event) {
    const detail::EditableTextScope editable;
    Painter& painter = event.painter();
    const Theme& current_theme = theme();
    const Rect area = rect();
    if (area.isEmpty()) {
        return;
    }
    const float radius = current_theme.metrics.controlRadius;
    painter.fillRoundedRect(area, radius, current_theme.palette.surfaceAlt);
    painter.drawRoundedRect(area, radius,
                            hasFocus() ? current_theme.palette.accent
                                       : current_theme.palette.border);

    const Rect text_area = area.deflated(Insets::all(8.0f));
    if (text_area.isEmpty()) {
        return;
    }
    cached_line_height_ = textLineHeight(font());
    const float line_height = cached_line_height_;
    const int visible = std::max(1, static_cast<int>(text_area.height / line_height));
    scrollToCursor();

    painter.save();
    painter.clipRect(text_area);
    const Color text_color = isEnabled() ? current_theme.palette.text
                                         : current_theme.palette.textDisabled;
    const bool empty = text().empty();
    if (empty && !placeholder_.empty()) {
        painter.drawText(text_area, wideToUtf8(placeholder_), font(),
                         current_theme.palette.textDisabled,
                         TextAlignment{TextHAlign::Left, TextVAlign::Top}, true, true);
    }

    const int last = std::min(lineCount(), scroll_line_ + visible);
    const bool right_to_left = effectiveDirection() == TextDirection::RightToLeft;
    const TextHAlign line_alignment = right_to_left ? TextHAlign::Right : TextHAlign::Left;
    for (int line = scroll_line_; line < last; ++line) {
        const float y = text_area.y + static_cast<float>(line - scroll_line_) * line_height;
        const std::wstring& content = lineAt(line);
        if (!content.empty()) {
            painter.drawText({text_area.x, y, text_area.width, line_height},
                             wideToUtf8(content), font(), text_color,
                             TextAlignment{line_alignment, TextVAlign::Middle}, false, false);
        }
    }

    if (hasFocus() && isEnabled() && !read_only_) {
        const std::wstring& line = lineAt(caret_line_);
        const int column = std::clamp(caret_column_, 0, static_cast<int>(line.size()));
        const float prefix_width =
            painter.measureText(wideToUtf8(line.substr(0, static_cast<std::size_t>(column))), font())
                .width;
        const float caret_x = right_to_left ? text_area.right() - prefix_width
                                            : text_area.x + prefix_width;
        const float caret_y =
            text_area.y + static_cast<float>(caret_line_ - scroll_line_) * line_height;
        if (!composition_.empty()) {
            const std::string composition_text = wideToUtf8(composition_);
            const Size composition_size = painter.measureText(composition_text, font());
            const Rect composition_rect =
                right_to_left
                    ? Rect{caret_x - composition_size.width, caret_y, composition_size.width,
                           line_height}
                    : Rect{caret_x, caret_y, text_area.right() - caret_x, line_height};
            painter.drawText(composition_rect, composition_text, font(),
                             current_theme.palette.accent,
                             TextAlignment{line_alignment, TextVAlign::Middle}, false, false);
            painter.drawLine({composition_rect.x, caret_y + line_height - 1.0f},
                             {composition_rect.x + composition_size.width,
                              caret_y + line_height - 1.0f},
                             current_theme.palette.accent);
        }
        painter.drawLine({caret_x, caret_y}, {caret_x, caret_y + line_height},
                         current_theme.palette.text, 1.5f);
    }
    painter.restore();
}

void TextArea::mousePressEvent(MouseEvent& event) {
    if (event.button() != MouseButton::Left) {
        Widget::mousePressEvent(event);
        return;
    }
    setFocus();
    const Rect area = rect().deflated(Insets::all(8.0f));
    const float line_height = std::max(1.0f, textLineHeight(font()));
    const int line = std::clamp(scroll_line_ + static_cast<int>((event.position().y - area.y) / line_height),
                                0, std::max(0, lineCount() - 1));
    const std::wstring& content = lineAt(line);
    const float target_x = effectiveDirection() == TextDirection::RightToLeft
                               ? area.right() - event.position().x
                               : event.position().x - area.x;
    const auto prefixWidth = [&](int end) {
        return measureText(wideToUtf8(std::wstring_view(content).substr(
                               0, static_cast<std::size_t>(end))), font()).width;
    };
    int low = 0;
    int high = static_cast<int>(content.size());
    while (low < high) {
        int middle = clusterStart(content, low + (high - low + 1) / 2);
        if (middle == low) middle = nextGrapheme(content, low);
        if (prefixWidth(middle) <= target_x) {
            low = middle;
        } else {
            high = previousGrapheme(content, middle);
        }
    }
    const int next = nextGrapheme(content, low);
    const int column = next != low &&
        std::abs(prefixWidth(next) - target_x) < std::abs(prefixWidth(low) - target_x) ? next : low;
    setCursorPosition(line, column);
    event.accept();
}

void TextArea::wheelEvent(WheelEvent& event) {
    const float line_height = std::max(1.0f, textLineHeight(font()));
    const int visible = std::max(1, static_cast<int>((rect().height - 12.0f) / line_height));
    const int delta = static_cast<int>(-event.deltaY());
    scroll_line_ = std::clamp(scroll_line_ + delta, 0, std::max(0, lineCount() - visible));
    update();
    event.accept();
}

void TextArea::keyPressEvent(KeyEvent& event) {
    const bool editable = !read_only_ && isEnabled();
    if (hasModifier(event.modifiers(), Modifier::Control)) {
        if (event.key() == Key::Z) {
            undo();
            event.accept();
            return;
        }
        if (event.key() == Key::Y) {
            redo();
            event.accept();
            return;
        }
    }
    const std::wstring& current = lineAt(caret_line_);
    switch (event.key()) {
        case Key::Left:
            if (caret_column_ > 0) {
                caret_column_ = previousGrapheme(current, caret_column_);
            } else if (caret_line_ > 0) {
                --caret_line_;
                caret_column_ = static_cast<int>(lineAt(caret_line_).size());
            }
            break;
        case Key::Right:
            if (caret_column_ < static_cast<int>(current.size())) {
                caret_column_ = nextGrapheme(current, caret_column_);
            } else if (caret_line_ + 1 < lineCount()) {
                ++caret_line_;
                caret_column_ = 0;
            }
            break;
        case Key::Up:
            if (caret_line_ > 0) {
                --caret_line_;
                clampCursor();
            }
            break;
        case Key::Down:
            if (caret_line_ + 1 < lineCount()) {
                ++caret_line_;
                clampCursor();
            }
            break;
        case Key::Home:
            caret_column_ = 0;
            break;
        case Key::End:
            caret_column_ = static_cast<int>(current.size());
            break;
        case Key::Enter:
            if (editable) {
                pushUndo();
                std::wstring& line = lineAt(caret_line_);
                std::wstring tail = line.substr(static_cast<std::size_t>(caret_column_));
                line.erase(static_cast<std::size_t>(caret_column_));
                lines_.insert(lines_.begin() + caret_line_ + 1, std::move(tail));
                ++caret_line_;
                caret_column_ = 0;
                notifyTextChanged();
            }
            break;
        case Key::Backspace:
            if (editable) {
                pushUndo();
                if (caret_column_ > 0) {
                    std::wstring& line = lineAt(caret_line_);
                    const int previous = previousGrapheme(line, caret_column_);
                    line.erase(static_cast<std::size_t>(previous),
                               static_cast<std::size_t>(caret_column_ - previous));
                    caret_column_ = previous;
                } else if (caret_line_ > 0) {
                    const std::wstring tail = lineAt(caret_line_);
                    const int previous_length = static_cast<int>(lineAt(caret_line_ - 1).size());
                    lines_.erase(lines_.begin() + caret_line_);
                    --caret_line_;
                    lineAt(caret_line_).append(tail);
                    caret_column_ = previous_length;
                }
                notifyTextChanged();
            }
            break;
        case Key::Delete:
            if (editable) {
                pushUndo();
                std::wstring& line = lineAt(caret_line_);
                if (caret_column_ < static_cast<int>(line.size())) {
                    const int next = nextGrapheme(line, caret_column_);
                    line.erase(static_cast<std::size_t>(caret_column_),
                               static_cast<std::size_t>(next - caret_column_));
                } else if (caret_line_ + 1 < lineCount()) {
                    line.append(lineAt(caret_line_ + 1));
                    lines_.erase(lines_.begin() + caret_line_ + 1);
                }
                notifyTextChanged();
            }
            break;
        case Key::Tab:
            if (editable) {
                pushUndo();
                lineAt(caret_line_).insert(static_cast<std::size_t>(caret_column_), L"    ");
                caret_column_ += 4;
                notifyTextChanged();
            }
            break;
        default:
            Widget::keyPressEvent(event);
            return;
    }
    scrollToCursor();
    update();
    event.accept();
}

void TextArea::textInputEvent(TextInputEvent& event) {
    if (read_only_ || !isEnabled()) {
        return;
    }
    composition_.clear();
    composition_cursor_ = 0;
    const std::wstring input = utf8ToWide(event.text());
    if (input.empty()) {
        return;
    }
    std::wstring filtered;
    for (const wchar_t character : input) {
        if (character != L'\r' && character != L'\n') {
            filtered += character;
        }
    }
    if (filtered.empty()) {
        return;
    }
    std::wstring& line = lineAt(caret_line_);
    pushUndo();
    line.insert(static_cast<std::size_t>(caret_column_), filtered);
    caret_column_ += static_cast<int>(filtered.size());
    scrollToCursor();
    notifyTextChanged();
    event.accept();
}

void TextArea::focusInEvent(FocusEvent& event) {
    Widget::focusInEvent(event);
    update();
}

void TextArea::focusOutEvent(FocusEvent& event) {
    composition_.clear();
    composition_cursor_ = 0;
    Widget::focusOutEvent(event);
    update();
}

void TextArea::pushUndo() {
    undo_stack_.push_back(Snapshot{lines_, caret_line_, caret_column_});
    if (undo_stack_.size() > 100) {
        undo_stack_.erase(undo_stack_.begin());
    }
    redo_stack_.clear();
}

void TextArea::restoreSnapshot(const Snapshot& snapshot) {
    lines_ = snapshot.lines;
    caret_line_ = snapshot.caret_line;
    caret_column_ = snapshot.caret_column;
    clampCursor();
    scrollToCursor();
    notifyTextChanged();
}

void TextArea::undo() {
    if (undo_stack_.empty()) {
        return;
    }
    redo_stack_.push_back(Snapshot{lines_, caret_line_, caret_column_});
    const Snapshot snapshot = std::move(undo_stack_.back());
    undo_stack_.pop_back();
    restoreSnapshot(snapshot);
}

void TextArea::redo() {
    if (redo_stack_.empty()) {
        return;
    }
    undo_stack_.push_back(Snapshot{lines_, caret_line_, caret_column_});
    const Snapshot snapshot = std::move(redo_stack_.back());
    redo_stack_.pop_back();
    restoreSnapshot(snapshot);
}

void TextArea::notifyTextChanged() {
    update();
    textChanged.emit();
}

namespace {

[[nodiscard]] bool wideEqualsIgnoreCase(std::wstring_view left, std::wstring_view right) {
    if (left.size() != right.size()) {
        return false;
    }
    for (std::size_t index = 0; index < left.size(); ++index) {
        if (std::towlower(static_cast<wint_t>(left[index])) !=
            std::towlower(static_cast<wint_t>(right[index]))) {
            return false;
        }
    }
    return true;
}

[[nodiscard]] std::size_t findInLine(const std::wstring& line, std::wstring_view needle,
                                     std::size_t start, bool match_case) {
    if (needle.empty() || start >= line.size()) {
        return std::wstring::npos;
    }
    if (match_case) {
        return line.find(needle, start);
    }
    for (std::size_t index = start; index + needle.size() <= line.size(); ++index) {
        if (wideEqualsIgnoreCase(std::wstring_view(line).substr(index, needle.size()), needle)) {
            return index;
        }
    }
    return std::wstring::npos;
}

}  // namespace

bool TextArea::findText(std::string_view needle, bool match_case) {
    const std::wstring wide_needle = utf8ToWide(needle);
    if (wide_needle.empty() || lines_.empty()) {
        return false;
    }
    const int start_line = std::clamp(caret_line_, 0, static_cast<int>(lines_.size()) - 1);
    const std::size_t start_column = static_cast<std::size_t>(std::max(0, caret_column_));
    for (int pass = 0; pass < 2; ++pass) {
        for (int line = pass == 0 ? start_line : 0;
             line < static_cast<int>(lines_.size()); ++line) {
            const std::size_t from =
                (pass == 0 && line == start_line) ? start_column : 0U;
            const std::size_t found = findInLine(lines_[static_cast<std::size_t>(line)],
                                                 wide_needle, from, match_case);
            if (found != std::wstring::npos) {
                setCursorPosition(line, static_cast<int>(found));
                return true;
            }
            if (pass == 1 && line >= start_line) {
                break;
            }
        }
    }
    return false;
}

int TextArea::replaceAll(std::string_view needle, std::string_view replacement,
                         bool match_case) {
    const std::wstring wide_needle = utf8ToWide(needle);
    if (wide_needle.empty()) {
        return 0;
    }
    const std::wstring wide_replacement = utf8ToWide(replacement);
    std::vector<std::wstring> updated = lines_;
    int count = 0;
    for (std::wstring& line : updated) {
        std::size_t position = 0;
        while (position < line.size()) {
            const std::size_t found = findInLine(line, wide_needle, position, match_case);
            if (found == std::wstring::npos) {
                break;
            }
            line.replace(found, wide_needle.size(), wide_replacement);
            position = found + wide_replacement.size();
            ++count;
        }
    }
    if (count == 0) {
        return 0;
    }
    if (wide_replacement.find(L'\n') != std::wstring::npos) {
        std::wstring joined;
        for (std::size_t i = 0; i < updated.size(); ++i) {
            if (i != 0) joined += L'\n';
            joined += updated[i];
        }
        updated = splitLines(joined);
    }
    pushUndo();
    lines_ = std::move(updated);
    clampCursor();
    scrollToCursor();
    notifyTextChanged();
    return count;
}

AccessibleInfo TextArea::accessibility() {
    AccessibleInfo info;
    info.role = AccessibleRole::Edit;
    info.text = [this] { return text(); };
    return info;
}

}  // namespace aurora
