module aurora.ui;

import std;
import :control_style;
import :editing;

namespace aurora {

namespace {

constexpr float kHorizontalPadding = 10.0f;
constexpr float kVerticalPadding = 4.0f;
constexpr float kCaretWidth = 1.5f;
constexpr auto kBlinkInterval = std::chrono::milliseconds(600);

[[nodiscard]] bool isHighSurrogate(wchar_t character) {
    return character >= 0xD800 && character <= 0xDBFF;
}

[[nodiscard]] bool isLowSurrogate(wchar_t character) {
    return character >= 0xDC00 && character <= 0xDFFF;
}

[[nodiscard]] float measureWidePrefix(const Font& font, std::wstring_view text) {
    if (text.empty()) {
        return 0.0f;
    }
    return measureText(wideToUtf8(text), font).width;
}

}  // namespace

TextBox::TextBox(std::string text) : Widget("TextBox") {
    setFocusPolicy(FocusPolicy::StrongFocus);
    setCursor(CursorShape::IBeam);
    blink_timer_.setSingleShot(false);
    blink_connection_ = blink_timer_.timeout.connect([this] {
        if (!hasFocus()) {
            blink_timer_.stop();
            caret_visible_ = false;
            update();
            return;
        }
        caret_visible_ = !caret_visible_;
        update();
    });
    setText(std::move(text));
}

TextBox::~TextBox() = default;

std::string TextBox::text() const {
    return wideToUtf8(text_);
}

std::string TextBox::composition() const {
    return wideToUtf8(composition_);
}

void TextBox::setText(std::string text) {
    std::wstring wide = utf8ToWide(text);
    if (max_length_ > 0 && static_cast<int>(wide.size()) > max_length_) {
        int cut = max_length_;
        if (cut > 0 && cut < static_cast<int>(wide.size()) && isLowSurrogate(wide[static_cast<std::size_t>(cut)]) &&
            isHighSurrogate(wide[static_cast<std::size_t>(cut) - 1])) {
            --cut;
        }
        wide.resize(static_cast<std::size_t>(cut));
    }
    if (wide == text_) {
        return;
    }
    text_ = std::move(wide);
    caret_ = static_cast<int>(text_.size());
    anchor_ = caret_;
    scroll_offset_ = 0.0f;
    restartBlink();
    textChanged.emit();
}

std::string TextBox::placeholder() const {
    return wideToUtf8(placeholder_);
}

void TextBox::setPlaceholder(std::string placeholder) {
    placeholder_ = utf8ToWide(placeholder);
    update();
}

void TextBox::setPlaceholderKey(std::string key) {
    setTextKey(std::move(key));
}

void TextBox::retranslate() {
    if (!textKey().empty()) {
        setPlaceholder(tr(textKey()));
    }
}

void TextBox::setReadOnly(bool read_only) {
    if (read_only_ == read_only) {
        return;
    }
    read_only_ = read_only;
    update();
}

void TextBox::setPassword(bool password) {
    if (password_ == password) {
        return;
    }
    password_ = password;
    scroll_offset_ = 0.0f;
    update();
}

void TextBox::setAlignment(TextHAlign alignment) {
    if (alignment_ == alignment) {
        return;
    }
    alignment_ = alignment;
    update();
}

void TextBox::setMaxLength(int max_length) {
    max_length_ = max_length;
    if (max_length_ > 0 && static_cast<int>(text_.size()) > max_length_) {
        int cut = max_length_;
        if (cut > 0 && cut < static_cast<int>(text_.size()) && isLowSurrogate(text_[static_cast<std::size_t>(cut)]) &&
            isHighSurrogate(text_[static_cast<std::size_t>(cut) - 1])) {
            --cut;
        }
        text_.resize(static_cast<std::size_t>(cut));
        caret_ = std::min(caret_, static_cast<int>(text_.size()));
        anchor_ = std::min(anchor_, static_cast<int>(text_.size()));
        restartBlink();
        textChanged.emit();
    }
    update();
}

Size TextBox::sizeHint() const {
    const float height = std::max(1.0f, theme().metrics.inputHeight);
    return {220.0f, height};
}

std::wstring TextBox::displayText() const {
    if (!password_ || text_.empty()) {
        return text_;
    }
    std::wstring display;
    display.reserve(text_.size());
    for (std::size_t index = 0; index < text_.size(); ++index) {
        display.push_back(L'\u25CF');
        if (isHighSurrogate(text_[index]) && index + 1 < text_.size() && isLowSurrogate(text_[index + 1])) {
            ++index;
        }
    }
    return display;
}

void TextBox::setCaretPosition(int position) {
    setCaret(position, false);
    scroll_offset_ = 0.0f;
    update();
}

void TextBox::selectRange(int start, int end) {
    const int length = static_cast<int>(text_.size());
    const int first = std::clamp(std::min(start, end), 0, length);
    const int last = std::clamp(std::max(start, end), 0, length);
    setCaret(first, false);
    setCaret(last, true);
    scroll_offset_ = 0.0f;
    update();
}

int TextBox::displayIndex(int caret) const {
    const int clamped = std::clamp(caret, 0, static_cast<int>(text_.size()));
    if (!password_) {
        return clamped;
    }
    int display_index = 0;
    for (int position = 0; position < clamped; ++position) {
        if (isHighSurrogate(text_[static_cast<std::size_t>(position)]) && position + 1 < clamped &&
            isLowSurrogate(text_[static_cast<std::size_t>(position) + 1])) {
            ++position;
        }
        ++display_index;
    }
    return display_index;
}

float TextBox::textOriginX() const {
    const Rect area = rect();
    const Rect text_area = area.deflated(Insets{kHorizontalPadding, kVerticalPadding, kHorizontalPadding, kVerticalPadding});
    if (text_area.width <= 0.0f) {
        return text_area.x;
    }
    const std::wstring display = displayText();
    const float total_width = measureWidePrefix(font(), display);
    if (display.empty() || total_width <= text_area.width) {
        switch (alignment_) {
            case TextHAlign::Left:
                return text_area.x;
            case TextHAlign::Center:
                return text_area.x + (text_area.width - total_width) * 0.5f;
            case TextHAlign::Right:
                return text_area.right() - total_width;
        }
        return text_area.x;
    }
    return text_area.x - scroll_offset_;
}

int TextBox::caretForPositionX(float x) const {
    const std::wstring display = displayText();
    if (display.empty()) {
        return 0;
    }
    const float origin = textOriginX();
    const float target = x - origin;

    // Map display-unit boundaries back to UTF-16 caret boundaries so password
    // dots (one per code point) and surrogate pairs stay consistent.
    std::vector<int> caret_at(display.size() + 1, 0);
    if (!password_) {
        for (std::size_t index = 0; index < caret_at.size(); ++index) {
            caret_at[index] = static_cast<int>(index);
        }
    } else {
        std::size_t display_index = 0;
        int caret_position = 0;
        const int text_length = static_cast<int>(text_.size());
        while (caret_position < text_length && display_index < display.size()) {
            ++caret_position;
            if (caret_position < text_length && isLowSurrogate(text_[static_cast<std::size_t>(caret_position)]) &&
                isHighSurrogate(text_[static_cast<std::size_t>(caret_position) - 1])) {
                ++caret_position;
            }
            ++display_index;
            caret_at[display_index] = caret_position;
        }
    }

    const Font& text_font = font();
    // Prefix widths are monotonic, so binary search the nearest display
    // boundary instead of measuring every prefix (O(log n) instead of O(n)).
    int low = 0;
    int high = static_cast<int>(display.size());
    while (low < high) {
        const int middle = (low + high + 1) / 2;
        const float width =
            measureWidePrefix(text_font, std::wstring_view(display).substr(0, static_cast<std::size_t>(middle)));
        if (width <= target) {
            low = middle;
        } else {
            high = middle - 1;
        }
    }
    int best_index = low;
    if (low + 1 < static_cast<int>(display.size())) {
        const float current_width =
            measureWidePrefix(text_font, std::wstring_view(display).substr(0, static_cast<std::size_t>(low)));
        const float next_width = measureWidePrefix(
            text_font, std::wstring_view(display).substr(0, static_cast<std::size_t>(low + 1)));
        if (std::fabs(next_width - target) < std::fabs(current_width - target)) {
            best_index = low + 1;
        }
    }
    return caret_at[static_cast<std::size_t>(best_index)];
}

int TextBox::previousCaretPosition(int from) const {
    if (from <= 0) {
        return 0;
    }
    int position = from - 1;
    if (position > 0 && isLowSurrogate(text_[static_cast<std::size_t>(position)]) &&
        isHighSurrogate(text_[static_cast<std::size_t>(position) - 1])) {
        --position;
    }
    return position;
}

int TextBox::nextCaretPosition(int from) const {
    const int length = static_cast<int>(text_.size());
    if (from >= length) {
        return length;
    }
    int position = from + 1;
    if (position < length && isLowSurrogate(text_[static_cast<std::size_t>(position)]) &&
        isHighSurrogate(text_[static_cast<std::size_t>(position) - 1])) {
        ++position;
    }
    return position;
}

void TextBox::paintEvent(PaintEvent& event) {
    const detail::EditableTextScope editable;
    Painter& painter = event.painter();
    const Theme& current_theme = theme();
    const Rect area = rect();
    if (area.isEmpty()) {
        return;
    }

    const bool enabled = isEnabled();
    detail::ControlVisualState state;
    state.hovered = isHovered() && enabled;
    state.pressed = isPressed();
    state.focused = hasFocus();
    state.enabled = enabled;

    const Color fill = detail::interactiveFill(current_theme.palette.surfaceAlt, current_theme, state);
    Color border = current_theme.palette.border;
    if (enabled) {
        if (state.focused) {
            border = current_theme.palette.accent;
        } else if (state.hovered) {
            border = current_theme.palette.borderStrong;
        }
    }
    const float radius = current_theme.metrics.controlRadius;
    const StyleProperties style = resolvedStyle();
    detail::paintSurface(painter, area, style.radius.value_or(radius),
                         style.background.value_or(fill),
                         style.border.has_value() ? style.border : std::optional<Color>(border),
                         current_theme);

    const Rect text_area =
        area.deflated(Insets{kHorizontalPadding, kVerticalPadding, kHorizontalPadding, kVerticalPadding});
    if (text_area.width <= 0.0f || text_area.height <= 0.0f) {
        return;
    }

    const Font& text_font = style.font.value_or(font());
    const float line_height = textLineHeight(text_font);
    const float line_top = text_area.y + (text_area.height - line_height) * 0.5f;
    const std::wstring display = displayText();
    const float total_width = measureWidePrefix(text_font, display);
    const int caret_display = displayIndex(caret_);

    const auto prefix_width = [&](int display_index) -> float {
        if (display_index <= 0) {
            return 0.0f;
        }
        const std::size_t count =
            static_cast<std::size_t>(std::min(display_index, static_cast<int>(display.size())));
        if (count == 0) {
            return 0.0f;
        }
        return painter.measureText(wideToUtf8(std::wstring_view(display).substr(0, count)), text_font).width;
    };
    const float caret_offset = prefix_width(caret_display);

    // Horizontal scrolling: keep the caret inside the visible text area.
    float origin = text_area.x;
    if (!display.empty() && total_width > text_area.width) {
        if (caret_offset - scroll_offset_ > text_area.width - 2.0f) {
            scroll_offset_ = caret_offset - text_area.width + 2.0f;
        }
        if (caret_offset - scroll_offset_ < 0.0f) {
            scroll_offset_ = caret_offset;
        }
        scroll_offset_ = clampf(scroll_offset_, 0.0f, total_width - text_area.width);
        origin = text_area.x - scroll_offset_;
    } else {
        scroll_offset_ = 0.0f;
        if (!display.empty()) {
            switch (alignment_) {
                case TextHAlign::Left:
                    origin = text_area.x;
                    break;
                case TextHAlign::Center:
                    origin = text_area.x + (text_area.width - total_width) * 0.5f;
                    break;
                case TextHAlign::Right:
                    origin = text_area.right() - total_width;
                    break;
            }
        }
    }
    cached_text_origin_ = origin;
    cached_caret_x_ = origin + caret_offset;

    painter.save();
    painter.clipRect(text_area);
    if (state.focused && hasSelection()) {
        const float selection_a = prefix_width(displayIndex(selectionStart()));
        const float selection_b = prefix_width(displayIndex(selectionEnd()));
        const Rect selection_rect{origin + selection_a, line_top, selection_b - selection_a, line_height};
        painter.fillRect(selection_rect, current_theme.palette.selection);
    }

    const Color text_color = enabled ? current_theme.palette.text : current_theme.palette.textDisabled;
    if (!display.empty()) {
        const std::string display_utf8 = wideToUtf8(display);
        const Rect text_bounds{origin, line_top, total_width + 4.0f, line_height};
        painter.drawText(text_bounds, display_utf8, text_font, text_color,
                         TextAlignment{TextHAlign::Left, TextVAlign::Middle}, false, false);
    } else if (!placeholder_.empty()) {
        painter.drawText(text_area, wideToUtf8(placeholder_), text_font, current_theme.palette.textDisabled,
                         TextAlignment{alignment_, TextVAlign::Middle}, false, true);
    }

    if (state.focused && caret_visible_ && enabled) {
        float caret_x = origin + caret_offset;
        if (!composition_.empty()) {
            const std::string composition_utf8 = wideToUtf8(composition_);
            const float composition_width = painter.measureText(composition_utf8, text_font).width;
            const int split = std::clamp(composition_cursor_, 0, static_cast<int>(composition_.size()));
            const float composition_caret =
                split == 0 ? 0.0f
                           : painter
                                 .measureText(wideToUtf8(std::wstring_view(composition_).substr(
                                                 0, static_cast<std::size_t>(split))),
                                              text_font)
                                 .width;
            painter.drawText({caret_x, line_top, composition_width + 4.0f, line_height}, composition_utf8,
                             text_font, text_color, TextAlignment{TextHAlign::Left, TextVAlign::Middle}, false,
                             false);
            painter.drawLine({caret_x, line_top + line_height}, {caret_x + composition_width, line_top + line_height},
                             text_color, 1.0f);
            caret_x += composition_caret;
        }
        painter.drawLine({caret_x, line_top}, {caret_x, line_top + line_height}, current_theme.palette.text,
                         kCaretWidth);
    }
    painter.restore();
}

void TextBox::mousePressEvent(MouseEvent& event) {
    Widget::mousePressEvent(event);
    if (event.button() != MouseButton::Left || !isEnabled()) {
        return;
    }
    const int position = caretForPositionX(event.position().x);
    const bool extend = hasModifier(event.modifiers(), Modifier::Shift);
    if (!extend) {
        anchor_ = position;
    }
    caret_ = position;
    selecting_ = true;
    setPressed(true);
    restartBlink();
    event.accept();
}

void TextBox::mouseReleaseEvent(MouseEvent& event) {
    if (event.button() != MouseButton::Left) {
        return;
    }
    selecting_ = false;
    setPressed(false);
    event.accept();
}

void TextBox::mouseMoveEvent(MouseEvent& event) {
    if (!selecting_ || !isEnabled()) {
        return;
    }
    const int position = caretForPositionX(event.position().x);
    if (position != caret_) {
        caret_ = position;
        restartBlink();
    }
    event.accept();
}

void TextBox::mouseDoubleClickEvent(MouseEvent& event) {
    Widget::mouseDoubleClickEvent(event);
    if (event.button() != MouseButton::Left || !isEnabled()) {
        return;
    }
    anchor_ = 0;
    caret_ = static_cast<int>(text_.size());
    restartBlink();
    event.accept();
}

void TextBox::keyPressEvent(KeyEvent& event) {
    if (!isEnabled()) {
        return;
    }
    const bool shift = hasModifier(event.modifiers(), Modifier::Shift);
    const bool control = hasModifier(event.modifiers(), Modifier::Control);

    switch (event.key()) {
        case Key::Left:
            setCaret(previousCaretPosition(caret_), shift);
            event.accept();
            break;
        case Key::Right:
            setCaret(nextCaretPosition(caret_), shift);
            event.accept();
            break;
        case Key::Home:
            setCaret(0, shift);
            event.accept();
            break;
        case Key::End:
            setCaret(static_cast<int>(text_.size()), shift);
            event.accept();
            break;
        case Key::Backspace:
            if (!read_only_) {
                deleteBackward();
            }
            event.accept();
            break;
        case Key::Delete:
            if (!read_only_) {
                deleteForward();
            }
            event.accept();
            break;
        case Key::A:
            if (control) {
                anchor_ = 0;
                caret_ = static_cast<int>(text_.size());
                restartBlink();
                event.accept();
            }
            break;
        case Key::C:
            if (control) {
                copySelectionToClipboard();
                event.accept();
            }
            break;
        case Key::X:
            if (control) {
                cutSelectionToClipboard();
                event.accept();
            }
            break;
        case Key::V:
            if (control) {
                pasteFromClipboard();
                event.accept();
            }
            break;
        case Key::Enter:
            submitted.emit();
            event.accept();
            break;
        default:
            break;
    }
}

void TextBox::textInputEvent(TextInputEvent& event) {
    if (!isEnabled() || read_only_) {
        return;
    }
    const std::wstring wide = utf8ToWide(event.text());
    if (wide.empty()) {
        return;
    }
    // Defensive filter: never insert C0 control characters even if a platform
    // message slips through (Ctrl+A/C/V/X produce WM_CHAR control codes).
    std::wstring printable;
    printable.reserve(wide.size());
    for (const wchar_t character : wide) {
        if (character >= 0x20 && character != 0x7F) {
            printable.push_back(character);
        }
    }
    if (printable.empty()) {
        return;
    }
    insertWideText(printable);
    event.accept();
}

Rect TextBox::caretRect() const {
    const Rect area = boundsInWindow();
    const float line_height = textLineHeight(font());
    const float text_top =
        area.y + kVerticalPadding + std::max(0.0f, area.height - kVerticalPadding * 2.0f - line_height) * 0.5f;
    const float local_x = cached_caret_x_ > 0.0f ? cached_caret_x_ : kHorizontalPadding;
    return Rect{area.x + local_x, text_top, kCaretWidth, line_height};
}
void TextBox::compositionEvent(CompositionEvent& event) {
    if (!isEnabled() || read_only_) {
        return;
    }
    composition_ = utf8ToWide(event.text());
    const int length = static_cast<int>(composition_.size());
    composition_cursor_ = std::clamp(event.cursor(), 0, length);
    restartBlink();
    update();
}

void TextBox::focusInEvent(FocusEvent& event) {
    Widget::focusInEvent(event);
    caret_visible_ = true;
    blink_timer_.start(kBlinkInterval);
    update();
}

void TextBox::focusOutEvent(FocusEvent& event) {
    Widget::focusOutEvent(event);
    composition_.clear();
    composition_cursor_ = 0;
    blink_timer_.stop();
    caret_visible_ = false;
    selecting_ = false;
    setPressed(false);
    update();
}

void TextBox::cancelInteraction() {
    selecting_ = false;
    setPressed(false);
    update();
}

void TextBox::setCaret(int position, bool extend_selection) {
    const int clamped = std::clamp(position, 0, static_cast<int>(text_.size()));
    caret_ = clamped;
    if (!extend_selection) {
        anchor_ = clamped;
    }
    restartBlink();
}

void TextBox::eraseSelection() {
    const int begin = selectionStart();
    const int end = selectionEnd();
    if (begin == end) {
        return;
    }
    text_.erase(static_cast<std::size_t>(begin), static_cast<std::size_t>(end - begin));
    caret_ = begin;
    anchor_ = begin;
}

void TextBox::insertWideText(std::wstring_view wide_text) {
    bool changed = false;
    if (hasSelection()) {
        eraseSelection();
        changed = true;
    }

    std::wstring inserted(wide_text);
    if (max_length_ > 0) {
        const int remaining = max_length_ - static_cast<int>(text_.size());
        if (remaining <= 0) {
            inserted.clear();
        } else if (static_cast<int>(inserted.size()) > remaining) {
            int cut = remaining;
            if (cut > 0 && cut < static_cast<int>(inserted.size()) &&
                isLowSurrogate(inserted[static_cast<std::size_t>(cut)]) &&
                isHighSurrogate(inserted[static_cast<std::size_t>(cut) - 1])) {
                --cut;
            }
            inserted.resize(static_cast<std::size_t>(cut));
        }
    }

    if (!inserted.empty()) {
        text_.insert(static_cast<std::size_t>(caret_), inserted);
        caret_ += static_cast<int>(inserted.size());
        anchor_ = caret_;
        changed = true;
    }

    if (changed) {
        notifyTextChanged();
    }
}

void TextBox::deleteBackward() {
    bool changed = false;
    if (hasSelection()) {
        eraseSelection();
        changed = true;
    } else if (caret_ > 0) {
        const int begin = previousCaretPosition(caret_);
        text_.erase(static_cast<std::size_t>(begin), static_cast<std::size_t>(caret_ - begin));
        caret_ = begin;
        anchor_ = begin;
        changed = true;
    }
    if (changed) {
        notifyTextChanged();
    }
}

void TextBox::deleteForward() {
    bool changed = false;
    if (hasSelection()) {
        eraseSelection();
        changed = true;
    } else if (caret_ < static_cast<int>(text_.size())) {
        const int end = nextCaretPosition(caret_);
        text_.erase(static_cast<std::size_t>(caret_), static_cast<std::size_t>(end - caret_));
        changed = true;
    }
    if (changed) {
        notifyTextChanged();
    }
}

void TextBox::copySelectionToClipboard() {
    if (password_) {
        // Never leak the plain text of a password field to the clipboard.
        return;
    }
    const bool selected = hasSelection();
    const int begin = selected ? selectionStart() : 0;
    const int end = selected ? selectionEnd() : static_cast<int>(text_.size());
    if (begin >= end) {
        return;
    }
    (void)setClipboardText(wideToUtf8(std::wstring_view(text_).substr(
        static_cast<std::size_t>(begin), static_cast<std::size_t>(end - begin))));
}

void TextBox::cutSelectionToClipboard() {
    if (password_) {
        return;
    }
    copySelectionToClipboard();
    if (read_only_ || !hasSelection()) {
        return;
    }
    eraseSelection();
    notifyTextChanged();
}

void TextBox::pasteFromClipboard() {
    if (read_only_) {
        return;
    }
    const Result<std::string> clipped = clipboardText();
    if (!clipped.has_value() || clipped->empty()) {
        return;
    }
    std::wstring wide = utf8ToWide(*clipped);
    // This is a single-line editor: fold line breaks / tabs into spaces.
    for (wchar_t& character : wide) {
        if (character == L'\r' || character == L'\n' || character == L'\t') {
            character = L' ';
        }
    }
    insertWideText(wide);
}

void TextBox::notifyTextChanged() {
    restartBlink();
    textChanged.emit();
}

void TextBox::restartBlink() {
    caret_visible_ = true;
    if (hasFocus()) {
        blink_timer_.stop();
        blink_timer_.start(kBlinkInterval);
    }
    update();
}

AccessibleInfo TextBox::accessibility() {
    AccessibleInfo info;
    info.role = AccessibleRole::Edit;
    info.text = [this] { return text(); };
    info.value_pattern = true;
    if (!isReadOnly()) info.set_text = [this](std::string next) { setText(std::move(next)); };
    info.selection = [this] { return std::pair{selectionStartIndex(), selectionEndIndex()}; };
    info.select = [this](int start, int end) { selectRange(start, end); };
    return info;
}

}  // namespace aurora
