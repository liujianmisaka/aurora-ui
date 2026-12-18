export module aurora.ui:text_controls;

import std;
import aurora.core;
import :events;
import :accessibility;
import :paint;
import :theme;
import :widget;

export {
namespace aurora {

// UTF-8 byte offsets including the initial zero and the end of the string.
[[nodiscard]] std::vector<int> graphemeBoundaries(std::string_view text);

struct TextRun {
    std::string text;
    std::optional<Color> color;
    bool bold = false;
    bool italic = false;
    // Inline image payload; text is ignored when set.
    std::optional<Image> image;
    Size image_size{};
};

enum class ListStyle : std::uint8_t { None, Bullet, Numbered };

// Lightweight inline rich-text display: a sequence of styled runs on one line.
// Intended for labels/status text; a full rich-text editor remains future work.
class RichTextLabel final : public Widget {
public:
    [[nodiscard]] AccessibleInfo accessibility() override;
    RichTextLabel();
    ~RichTextLabel() override = default;

    void setRuns(std::vector<TextRun> runs);
    [[nodiscard]] const std::vector<TextRun>& runs() const noexcept { return runs_; }
    void appendRun(TextRun run);

    void appendImage(Image image, Size image_size = {});

    void setTextDirection(TextDirection direction);
    [[nodiscard]] TextDirection textDirection() const noexcept { return direction_; }

    // Multi-paragraph layout: explicit '\n' starts a new paragraph; bullets are
    // rendered for ListStyle::Bullet/Numbered.
    void setLineSpacing(float spacing);
    [[nodiscard]] float lineSpacing() const noexcept { return line_spacing_; }
    void setParagraphSpacing(float spacing);
    [[nodiscard]] float paragraphSpacing() const noexcept { return paragraph_spacing_; }
    void setListStyle(ListStyle style);
    [[nodiscard]] ListStyle listStyle() const noexcept { return list_style_; }
    void setTextAlignment(TextHAlign alignment);
    [[nodiscard]] TextHAlign textAlignment() const noexcept { return alignment_; }

    [[nodiscard]] Size sizeHint() const override;
    void paintEvent(PaintEvent& event) override;
    void paintD2D(D2DRenderer& renderer, Rect pixel_bounds) override;

private:
    std::vector<TextRun> runs_;
    TextDirection direction_ = TextDirection::Auto;
    float line_spacing_ = 0.0f;
    float paragraph_spacing_ = 0.0f;
    ListStyle list_style_ = ListStyle::None;
    TextHAlign alignment_ = TextHAlign::Left;
};

struct ParagraphFormat {
    ListStyle list = ListStyle::None;
    TextDirection direction = TextDirection::Auto;
    TextHAlign alignment = TextHAlign::Left;
    float indent = 0.f;
};

struct RichParagraph {
    std::vector<TextRun> runs;
    ParagraphFormat format;
};

// UTF-8 offsets are normalized to character boundaries across styled runs.
class RichTextEditor final : public Widget {
public:
    [[nodiscard]] AccessibleInfo accessibility() override;
    RichTextEditor();
    ~RichTextEditor() override = default;

    void setParagraphs(std::vector<RichParagraph> paragraphs);
    [[nodiscard]] std::vector<RichParagraph> paragraphs() const;
    bool setParagraphFormat(int index, ParagraphFormat format);
    bool undo() { return history_.undo(); }
    bool redo() { return history_.redo(); }
    [[nodiscard]] bool canUndo() const { return history_.canUndo(); }
    [[nodiscard]] bool canRedo() const { return history_.canRedo(); }

    void setRuns(std::vector<TextRun> runs);
    [[nodiscard]] const std::vector<TextRun>& runs() const noexcept { return runs_; }
    [[nodiscard]] std::string text() const;

    void setBold(bool bold);
    [[nodiscard]] bool isBold() const noexcept { return bold_; }
    void setItalic(bool italic);
    [[nodiscard]] bool isItalic() const noexcept { return italic_; }
    void setColor(std::optional<Color> color);
    [[nodiscard]] std::optional<Color> color() const noexcept { return color_; }

    void insertText(std::string text);
    void insertImage(Image image, Size image_size = {});
    void backspace();
    void clear();

    void setListStyle(ListStyle style);
    [[nodiscard]] ListStyle listStyle() const noexcept { return list_style_; }

    void setTextDirection(TextDirection direction);
    [[nodiscard]] TextDirection textDirection() const noexcept { return direction_; }

    // Selection is expressed in UTF-8 byte offsets over the flattened text.
    [[nodiscard]] bool hasSelection() const;
    [[nodiscard]] std::string selectedText() const;
    [[nodiscard]] int selectionStart() const;
    [[nodiscard]] int selectionEnd() const;
    void setSelectionRange(int start, int end);
    void selectAll();
    void clearSelection();

    void setSelectionBold(bool bold);
    void setSelectionItalic(bool italic);
    void setSelectionColor(std::optional<Color> color);

    [[nodiscard]] bool wantsImeInput() const noexcept override { return true; }
    [[nodiscard]] bool isComposing() const noexcept { return !composition_.empty(); }
    [[nodiscard]] std::string composition() const;

    bool findText(std::string_view needle, bool match_case = false);
    bool findNext(bool match_case = false);
    int replaceAll(std::string_view needle, std::string_view replacement,
                   bool match_case = false);

    [[nodiscard]] Size sizeHint() const override;
    void paintEvent(PaintEvent& event) override;
    [[nodiscard]] Rect caretRect() const override;

    Signal<void()> textChanged;

protected:
    void mousePressEvent(MouseEvent& event) override;
    void mouseMoveEvent(MouseEvent& event) override;
    void mouseReleaseEvent(MouseEvent& event) override;
    void keyPressEvent(KeyEvent& event) override;
    void textInputEvent(TextInputEvent& event) override;
    void compositionEvent(CompositionEvent& event) override;
    void focusInEvent(FocusEvent& event) override;
    void focusOutEvent(FocusEvent& event) override;

private:
    struct Position {
        int run = 0;
        int offset = 0;
    };

    [[nodiscard]] Position clampPosition(Position position) const;
    [[nodiscard]] int absoluteOffset(Position position) const;
    [[nodiscard]] Position positionAt(int absolute_offset) const;
    [[nodiscard]] float caretX() const;
    [[nodiscard]] Position hitPosition(Point local_position) const;
    [[nodiscard]] std::optional<int> hitParagraph(Point point) const;
    bool paintParagraphs(Painter& painter);
    std::optional<int> visualNeighbor(int offset, bool right) const;
    void setCaret(Position position, bool extend_selection);
    void applySelectionStyle(const std::function<void(TextRun&)>& edit);
    struct Snapshot {
        std::vector<TextRun> runs;
        std::vector<ParagraphFormat> formats;
        Position caret, anchor;
    };
    Snapshot snapshot() const;
    void record(Snapshot before);
    void splice(int first, int last, TextRun replacement);
    std::vector<ParagraphFormat> formats_;
    UndoStack history_{100};
    void ensureRun();
    void notifyChanged();

    std::vector<TextRun> runs_;
    Position caret_;
    Position anchor_;
    bool selecting_ = false;
    bool bold_ = false;
    bool italic_ = false;
    std::optional<Color> color_;
    std::wstring composition_;
    int composition_cursor_ = 0;
    ListStyle list_style_ = ListStyle::None;
    TextDirection direction_ = TextDirection::Auto;
    Rect caret_rect_;
};

// Single-line text editor.
//
// The public API uses UTF-8 (like the rest of Aurora) while editing happens on
// an internal std::wstring (UTF-16, matching Win32). Caret and selection
// indices are UTF-16 code unit offsets; navigation skips surrogate pairs so the
// caret never splits a code point.
struct NumericInput {
    double minimum, maximum;
    bool integer = false;
    bool required = true;
    std::string unit;
    [[nodiscard]] Status validate(std::string_view value) const;
};

class TextBox : public Widget {
public:
    [[nodiscard]] AccessibleInfo accessibility() override;
    explicit TextBox(std::string text = {});
    Status setNumericInput(std::optional<NumericInput> rules);
    [[nodiscard]] const std::optional<NumericInput>& numericInput() const noexcept { return numeric_; }
    [[nodiscard]] const std::string& inputError() const noexcept { return input_error_; }
    bool validateInput();
    bool pasteText(std::string_view text);
    Signal<void(const std::string&)> inputErrorChanged;
    ~TextBox() override;

    [[nodiscard]] std::string text() const;
    void setText(std::string text);
    [[nodiscard]] std::string placeholder() const;
    void setPlaceholder(std::string placeholder);

    void setPlaceholderKey(std::string key);

    void retranslate() override;

    [[nodiscard]] bool isReadOnly() const noexcept { return read_only_; }
    void setReadOnly(bool read_only);
    [[nodiscard]] bool isComposing() const noexcept { return !composition_.empty(); }
    [[nodiscard]] std::string composition() const;
    [[nodiscard]] int compositionCursor() const noexcept { return composition_cursor_; }
    // Caret rectangle in window DIPs. Updated by the most recent paint; used by
    // IME candidate/composition window positioning.
    [[nodiscard]] Rect caretRect() const override;
    [[nodiscard]] bool wantsImeInput() const noexcept override { return true; }
    [[nodiscard]] int selectionStartIndex() const noexcept { return selectionStart(); }
    [[nodiscard]] int selectionEndIndex() const noexcept { return selectionEnd(); }
    void selectRange(int start, int end);
    [[nodiscard]] bool isPassword() const noexcept { return password_; }
    void setPassword(bool password);

    void setAlignment(TextHAlign alignment);
    [[nodiscard]] TextHAlign alignment() const noexcept { return alignment_; }

    // Zero or negative means "no limit".
    void setMaxLength(int max_length);
    [[nodiscard]] int maxLength() const noexcept { return max_length_; }

    // Moves the caret to a UTF-16 position and scrolls it into view.
    void setCaretPosition(int position);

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
    void compositionEvent(CompositionEvent& event) override;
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
    std::optional<NumericInput> numeric_;
    std::string input_error_;
    void reportInputError(std::string error);
    float unitWidth() const;
    void pasteFromClipboard();
    void notifyTextChanged();
    void restartBlink();

    std::wstring text_;
    std::wstring placeholder_;
    std::wstring composition_;
    int composition_cursor_ = 0;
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

// Multi-line plain-text editor with a caret, keyboard editing, selection-free
// navigation, vertical scrolling and DirectWrite-backed text painting. Text is
// stored as UTF-16 internally and exposed as UTF-8.
class TextArea : public Widget {
public:
    [[nodiscard]] AccessibleInfo accessibility() override;
    explicit TextArea(std::string text = {});
    ~TextArea() override;

    [[nodiscard]] std::string text() const;
    void setText(std::string text);
    [[nodiscard]] std::string placeholder() const;
    void setPlaceholder(std::string placeholder);
    [[nodiscard]] bool isReadOnly() const noexcept { return read_only_; }
    void setReadOnly(bool read_only);

    [[nodiscard]] int lineCount() const noexcept;
    [[nodiscard]] int cursorLine() const noexcept { return caret_line_; }
    [[nodiscard]] int cursorColumn() const noexcept { return caret_column_; }
    void setCursorPosition(int line, int column);

    void setTextDirection(TextDirection direction);

    [[nodiscard]] TextDirection textDirection() const noexcept { return direction_; }

    void undo();

    void redo();

    [[nodiscard]] bool canUndo() const noexcept { return !undo_stack_.empty(); }

    [[nodiscard]] bool canRedo() const noexcept { return !redo_stack_.empty(); }

    [[nodiscard]] bool isComposing() const noexcept { return !composition_.empty(); }
    [[nodiscard]] std::string composition() const;
    [[nodiscard]] int compositionCursor() const noexcept { return composition_cursor_; }

    // Finds `needle` from the caret (case-insensitive by default) and moves the
    // caret to the match. Wraps to the beginning once.
    bool findText(std::string_view needle, bool match_case = false);
    // Replaces every occurrence and returns the replacement count.
    int replaceAll(std::string_view needle, std::string_view replacement,
                   bool match_case = false);

    [[nodiscard]] Size sizeHint() const override;
    void paintEvent(PaintEvent& event) override;
    [[nodiscard]] Rect caretRect() const override;
    [[nodiscard]] bool wantsImeInput() const noexcept override { return true; }

    Signal<void()> textChanged;

protected:
    void mousePressEvent(MouseEvent& event) override;
    void wheelEvent(WheelEvent& event) override;
    void keyPressEvent(KeyEvent& event) override;
    void textInputEvent(TextInputEvent& event) override;
    void compositionEvent(CompositionEvent& event) override;
    void focusInEvent(FocusEvent& event) override;
    void focusOutEvent(FocusEvent& event) override;

private:
    [[nodiscard]] const std::wstring& lineAt(int index) const;
    [[nodiscard]] std::wstring& lineAt(int index);
    [[nodiscard]] TextDirection effectiveDirection() const;
    void clampCursor();
    void scrollToCursor();
    void notifyTextChanged();

    struct Snapshot {
        std::vector<std::wstring> lines;
        int caret_line = 0;
        int caret_column = 0;
    };

    void pushUndo();
    void restoreSnapshot(const Snapshot& snapshot);

    std::vector<std::wstring> lines_;
    std::wstring placeholder_;
    std::wstring composition_;
    int composition_cursor_ = 0;
    std::vector<Snapshot> undo_stack_;
    std::vector<Snapshot> redo_stack_;
    int caret_line_ = 0;
    int caret_column_ = 0;
    int scroll_line_ = 0;
    bool read_only_ = false;
    TextDirection direction_ = TextDirection::Auto;
    float cached_line_height_ = 0.0f;
};

}  // namespace aurora
}  // export
