#pragma once

#include <string>

#include "aurora/app/timer.hpp"
#include "aurora/widgets/widget.hpp"

namespace aurora {

// Single-line text editor.
//
// The public API uses UTF-8 (like the rest of Aurora) while editing happens on
// an internal std::wstring (UTF-16, matching Win32). Caret and selection
// indices are UTF-16 code unit offsets; navigation skips surrogate pairs so the
// caret never splits a code point.
class TextBox : public Widget {
public:
    explicit TextBox(std::string text = {});
    ~TextBox() override;

    [[nodiscard]] std::string text() const;
    void setText(std::string text);
    [[nodiscard]] std::string placeholder() const;
    void setPlaceholder(std::string placeholder);

    [[nodiscard]] bool isReadOnly() const noexcept { return read_only_; }
    void setReadOnly(bool read_only);
    [[nodiscard]] bool isPassword() const noexcept { return password_; }
    void setPassword(bool password);

    void setAlignment(TextHAlign alignment);
    [[nodiscard]] TextHAlign alignment() const noexcept { return alignment_; }

    // Zero or negative means "no limit".
    void setMaxLength(int max_length);
    [[nodiscard]] int maxLength() const noexcept { return max_length_; }

    [[nodiscard]] Size sizeHint() const override;
    void paintEvent(PaintEvent& event) override;

    // Emitted after the text changed (user edit or setText()).
    Signal<void()> textChanged;
    // Emitted when Enter is pressed.
    Signal<void()> submitted;

protected:
    void mousePressEvent(MouseEvent& event) override;
    void mouseReleaseEvent(MouseEvent& event) override;
    void mouseMoveEvent(MouseEvent& event) override;
    void mouseDoubleClickEvent(MouseEvent& event) override;
    void keyPressEvent(KeyEvent& event) override;
    void textInputEvent(TextInputEvent& event) override;
    void focusInEvent(FocusEvent& event) override;
    void focusOutEvent(FocusEvent& event) override;
    void cancelInteraction() override;

private:
    [[nodiscard]] std::wstring displayText() const;
    [[nodiscard]] int displayIndex(int caret) const;
    [[nodiscard]] float textOriginX() const;
    [[nodiscard]] int caretForPositionX(float x) const;
    [[nodiscard]] int previousCaretPosition(int from) const;
    [[nodiscard]] int nextCaretPosition(int from) const;
    [[nodiscard]] bool hasSelection() const noexcept { return caret_ != anchor_; }
    [[nodiscard]] int selectionStart() const noexcept { return caret_ < anchor_ ? caret_ : anchor_; }
    [[nodiscard]] int selectionEnd() const noexcept { return caret_ < anchor_ ? anchor_ : caret_; }

    void setCaret(int position, bool extend_selection);
    void eraseSelection();
    void insertWideText(std::wstring_view wide_text);
    void deleteBackward();
    void deleteForward();
    void copySelectionToClipboard();
    void cutSelectionToClipboard();
    void pasteFromClipboard();
    void notifyTextChanged();
    void restartBlink();

    std::wstring text_;
    std::wstring placeholder_;
    TextHAlign alignment_ = TextHAlign::Left;
    int caret_ = 0;
    int anchor_ = 0;
    int max_length_ = 0;
    bool read_only_ = false;
    bool password_ = false;
    bool selecting_ = false;
    bool caret_visible_ = false;
    float scroll_offset_ = 0.0f;
    // Measured during paintEvent and reused by the mouse handlers.
    float cached_text_origin_ = 0.0f;
    float cached_caret_x_ = 0.0f;
    Timer blink_timer_;
    Connection blink_connection_;
};

}  // namespace aurora
