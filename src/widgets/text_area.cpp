// Aurora UI: multi-line plain-text editor.
module aurora;

import std;
import :internal;

namespace aurora {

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
    lines_.clear();
    std::wstring wide = utf8ToWide(text);
    std::size_t start = 0;
    while (start <= wide.size()) {
        const std::size_t newline = wide.find(L'\n', start);
        std::wstring line = wide.substr(start, newline == std::wstring::npos
                                                  ? std::wstring::npos
                                                  : newline - start);
        if (!line.empty() && line.back() == L'\r') {
            line.pop_back();
        }
        lines_.push_back(std::move(line));
        if (newline == std::wstring::npos) {
            break;
        }
        start = newline + 1;
    }
    if (lines_.empty()) {
        lines_.emplace_back();
    }
    caret_line_ = 0;
    caret_column_ = 0;
    scroll_line_ = 0;
    update();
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
    return {area.x + 8.0f + prefix.width,
            area.y + 8.0f + static_cast<float>(caret_line_ - scroll_line_) * line_height,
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
    caret_column_ = std::clamp(column, 0, static_cast<int>(lineAt(caret_line_).size()));
    scrollToCursor();
    update();
}

void TextArea::clampCursor() {
    if (lines_.empty()) {
        lines_.emplace_back();
    }
    caret_line_ = std::clamp(caret_line_, 0, lineCount() - 1);
    caret_column_ = std::clamp(caret_column_, 0, static_cast<int>(lineAt(caret_line_).size()));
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
    for (int line = scroll_line_; line < last; ++line) {
        const float y = text_area.y + static_cast<float>(line - scroll_line_) * line_height;
        const std::wstring& content = lineAt(line);
        if (!content.empty()) {
            painter.drawText({text_area.x, y, text_area.width, line_height},
                             wideToUtf8(content), font(), text_color,
                             TextAlignment{TextHAlign::Left, TextVAlign::Middle}, false, false);
        }
    }

    if (hasFocus() && isEnabled() && !read_only_) {
        const std::wstring& line = lineAt(caret_line_);
        const int column = std::clamp(caret_column_, 0, static_cast<int>(line.size()));
        const float caret_x =
            text_area.x + painter.measureText(wideToUtf8(line.substr(0, static_cast<std::size_t>(column))),
                                              font())
                                  .width;
        const float caret_y =
            text_area.y + static_cast<float>(caret_line_ - scroll_line_) * line_height;
        if (!composition_.empty()) {
            const std::string composition_text = wideToUtf8(composition_);
            const Size composition_size = painter.measureText(composition_text, font());
            painter.drawText({caret_x, caret_y, text_area.right() - caret_x, line_height},
                             composition_text, font(), current_theme.palette.accent,
                             TextAlignment{TextHAlign::Left, TextVAlign::Middle}, false, false);
            painter.drawLine({caret_x, caret_y + line_height - 1.0f},
                             {caret_x + composition_size.width, caret_y + line_height - 1.0f},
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
    const float target_x = event.position().x - area.x;
    int column = 0;
    float best = std::numeric_limits<float>::max();
    for (int index = 0; index <= static_cast<int>(content.size()); ++index) {
        const float width = measureText(wideToUtf8(content.substr(0, static_cast<std::size_t>(index))),
                                        font())
                                .width;
        const float distance = std::abs(width - target_x);
        if (distance < best) {
            best = distance;
            column = index;
        }
    }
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
    const std::wstring& current = lineAt(caret_line_);
    switch (event.key()) {
        case Key::Left:
            if (caret_column_ > 0) {
                --caret_column_;
                if (caret_column_ > 0 &&
                    current[static_cast<std::size_t>(caret_column_ - 1)] >= 0xDC00 &&
                    current[static_cast<std::size_t>(caret_column_ - 1)] <= 0xDFFF) {
                    --caret_column_;
                }
            } else if (caret_line_ > 0) {
                --caret_line_;
                caret_column_ = static_cast<int>(lineAt(caret_line_).size());
            }
            break;
        case Key::Right:
            if (caret_column_ < static_cast<int>(current.size())) {
                ++caret_column_;
                if (caret_column_ < static_cast<int>(current.size()) &&
                    current[static_cast<std::size_t>(caret_column_)] >= 0xDC00 &&
                    current[static_cast<std::size_t>(caret_column_)] <= 0xDFFF) {
                    ++caret_column_;
                }
            } else if (caret_line_ + 1 < lineCount()) {
                ++caret_line_;
                caret_column_ = 0;
            }
            break;
        case Key::Up:
            if (caret_line_ > 0) {
                --caret_line_;
                caret_column_ = std::min(caret_column_, static_cast<int>(lineAt(caret_line_).size()));
            }
            break;
        case Key::Down:
            if (caret_line_ + 1 < lineCount()) {
                ++caret_line_;
                caret_column_ = std::min(caret_column_, static_cast<int>(lineAt(caret_line_).size()));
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
                if (caret_column_ > 0) {
                    std::wstring& line = lineAt(caret_line_);
                    int erase_count = 1;
                    if (caret_column_ >= 2 && line[static_cast<std::size_t>(caret_column_ - 1)] >= 0xDC00 &&
                        line[static_cast<std::size_t>(caret_column_ - 1)] <= 0xDFFF) {
                        erase_count = 2;
                    }
                    line.erase(static_cast<std::size_t>(caret_column_ - erase_count),
                               static_cast<std::size_t>(erase_count));
                    caret_column_ -= erase_count;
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
                std::wstring& line = lineAt(caret_line_);
                if (caret_column_ < static_cast<int>(line.size())) {
                    line.erase(static_cast<std::size_t>(caret_column_), 1);
                } else if (caret_line_ + 1 < lineCount()) {
                    line.append(lineAt(caret_line_ + 1));
                    lines_.erase(lines_.begin() + caret_line_ + 1);
                }
                notifyTextChanged();
            }
            break;
        case Key::Tab:
            if (editable) {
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

void TextArea::notifyTextChanged() {
    update();
    textChanged.emit();
}

}  // namespace aurora

