module aurora.ui;

import std;
import :editing;

namespace aurora {

using detail::isHighSurrogate;
using detail::isLowSurrogate;

namespace {

constexpr auto kBlinkInterval = std::chrono::milliseconds(600);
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
    // Withhold text even from a pattern obtained before password mode changed.
    info.password = isPassword();
    if (info.password) return info;
    info.text = [this] { return isPassword() ? std::string{} : text(); };
    info.value_pattern = true;
    if (!isReadOnly()) info.set_text = [this](std::string next) { setText(std::move(next)); };
    info.selection = [this] { return std::pair{selectionStartIndex(), selectionEndIndex()}; };
    info.select = [this](int start, int end) { selectRange(start, end); };
    return info;
}

}  // namespace aurora
