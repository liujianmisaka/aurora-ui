// Aurora UI public module partition: standard controls.
export module aurora.ui:controls;

import std;
import :events;
import :accessibility;
import aurora.core;
import :paint;
import :theme;
import :widget;

export {
// ===== widgets/panel.hpp =====
namespace aurora {


// Generic container: optionally paints a rounded card background / border and
// arranges its children through its Layout inside the padding box.
class Panel : public Widget {
public:
    [[nodiscard]] AccessibleInfo accessibility() override {
        AccessibleInfo info;
        info.role = AccessibleRole::Group;
        return info;
    }
    Panel();
    ~Panel() override = default;

    // Subclass-friendly constructor that records the real class name for
    // debugging (`GroupBox` uses this).
    explicit Panel(std::string_view type_name);

    void setPadding(Insets padding);
    [[nodiscard]] Insets padding() const noexcept { return padding_; }

    void setBackgroundColor(Color color);
    void clearBackgroundColor();
    [[nodiscard]] bool hasBackgroundColor() const noexcept { return background_.has_value(); }

    void setBorderColor(Color color);
    void clearBorderColor();
    [[nodiscard]] bool hasBorderColor() const noexcept { return border_.has_value(); }

    // Role-based colors are resolved at paint time, so cards follow light/dark
    // theme switches without rebuilding the UI. They take precedence over the
    // explicit colors above.
    void setBackgroundRole(std::optional<ColorRole> role);
    void setBorderRole(std::optional<ColorRole> role);

    void setCornerRadius(float radius);
    [[nodiscard]] float cornerRadius() const noexcept { return corner_radius_; }

    [[nodiscard]] Size sizeHint() const override;
    void paintEvent(PaintEvent& event) override;

private:
    void layoutEvent() override;

    Insets padding_;
    std::optional<Color> background_;
    std::optional<Color> border_;
    std::optional<ColorRole> background_role_;
    std::optional<ColorRole> border_role_;
    float corner_radius_ = 0.0f;
};

}  // namespace aurora

// ===== widgets/label.hpp =====
namespace aurora {

// Resolved at paint time against Theme::color(); declared here to keep the
// theme header out of every label translation unit.

// Static text label. Optionally wraps at the width passed to heightForWidth();
// an explicit color overrides the theme text color (disabled state included).
class Label : public Widget {
public:
    [[nodiscard]] AccessibleInfo accessibility() override {
        AccessibleInfo info;
        info.role = AccessibleRole::Text;
        return info;
    }
    explicit Label(std::string text = {});
    ~Label() override = default;

    void setText(std::string text);
    [[nodiscard]] const std::string& text() const noexcept { return text_; }

    void retranslate() override;

    void setWrap(bool wrap);
    [[nodiscard]] bool wrap() const noexcept { return wrap_; }

    void setTextAlignment(TextAlignment alignment);
    [[nodiscard]] TextAlignment textAlignment() const noexcept { return alignment_; }

    // std::nullopt restores the automatic theme color.
    void setColor(std::optional<Color> color);
    [[nodiscard]] std::optional<Color> color() const noexcept { return color_; }

    // Resolved at paint time so the label follows theme switches; takes
    // precedence over setColor().
    void setColorRole(std::optional<ColorRole> role);

    [[nodiscard]] Size sizeHint() const override;
    [[nodiscard]] float heightForWidth(float width) const override;
    [[nodiscard]] bool hasHeightForWidth() const noexcept override { return wrap_; }
    void paintEvent(PaintEvent& event) override;

private:
    [[nodiscard]] static Insets contentInsets() noexcept;

    std::string text_;
    bool wrap_ = false;
    TextAlignment alignment_{};
    std::optional<Color> color_;
    std::optional<ColorRole> color_role_;
};

// Simple image display widget used by print preview and image viewers.
class ImageView final : public Widget {
public:
    ImageView();
    ~ImageView() override = default;

    void setImage(Image image);
    [[nodiscard]] const Image& image() const noexcept { return image_; }

    void setStretch(bool stretch);
    [[nodiscard]] bool stretch() const noexcept { return stretch_; }

    [[nodiscard]] Size sizeHint() const override;
    void paintEvent(PaintEvent& event) override;

private:
    Image image_;
    bool stretch_ = true;
};

}  // namespace aurora

// ===== widgets/rich_text.hpp =====
namespace aurora {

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

// Minimal editable rich-text field: runs are edited as a single paragraph and
// new text inherits the current bold/italic/color style. Full selection-based
// formatting is intentionally out of scope for this first editor.
class RichTextEditor final : public Widget {
public:
    [[nodiscard]] AccessibleInfo accessibility() override;
    RichTextEditor();
    ~RichTextEditor() override = default;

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
    void setCaret(Position position, bool extend_selection);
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

}  // namespace aurora

// ===== widgets/button.hpp =====
namespace aurora {

enum class ButtonVariant : std::uint8_t {
    Default,
    Primary,
    Ghost,
    Danger,
};

// Push button. Clicked by mouse (press + release inside) or by Space/Enter while
// focused. Colors follow the active theme for each variant and visual state.
class Button : public Widget {
public:
    [[nodiscard]] AccessibleInfo accessibility() override;
    explicit Button(std::string text = {});
    ~Button() override = default;

    void setText(std::string text);
    [[nodiscard]] const std::string& text() const noexcept { return text_; }

    void retranslate() override;

    void setVariant(ButtonVariant variant);
    [[nodiscard]] ButtonVariant variant() const noexcept { return variant_; }

    // Marks the dialog default button (stronger border while not focused).
    void setDefault(bool is_default);
    [[nodiscard]] bool isDefault() const noexcept { return default_; }

    Signal<void()> clicked;

    [[nodiscard]] Size sizeHint() const override;
    void paintEvent(PaintEvent& event) override;

protected:
    void mousePressEvent(MouseEvent& event) override;
    void mouseReleaseEvent(MouseEvent& event) override;
    void keyPressEvent(KeyEvent& event) override;

private:
    void activate();

    std::string text_;
    ButtonVariant variant_ = ButtonVariant::Default;
    bool default_ = false;
};

}  // namespace aurora

// ===== widgets/checkbox.hpp =====
namespace aurora {

// Two-state check box: an 18 DIP rounded square plus a text label. Clicking
// anywhere on the widget or pressing Space while focused toggles it.
class CheckBox : public Widget {
public:
    [[nodiscard]] AccessibleInfo accessibility() override;
    explicit CheckBox(std::string text = {});
    ~CheckBox() override = default;

    [[nodiscard]] bool isChecked() const noexcept { return checked_; }
    void setChecked(bool checked);
    void toggle();

    void setText(std::string text);
    [[nodiscard]] const std::string& text() const noexcept { return text_; }

    // Emitted after the checked state changes (user or programmatic).
    Signal<void(bool)> toggled;
    // Emitted when the user activates the check box (mouse release or Space).
    Signal<void()> clicked;

    [[nodiscard]] Size sizeHint() const override;
    void paintEvent(PaintEvent& event) override;

protected:
    void mousePressEvent(MouseEvent& event) override;
    void mouseReleaseEvent(MouseEvent& event) override;
    void keyPressEvent(KeyEvent& event) override;

private:
    void activate();

    std::string text_;
    bool checked_ = false;
};

}  // namespace aurora

// ===== widgets/radio_button.hpp =====
namespace aurora {

// Radio button: an 18 DIP circle plus a text label. Radio buttons that share the
// same parent are mutually exclusive: checking one unchecks its siblings.
class RadioButton : public Widget {
public:
    [[nodiscard]] AccessibleInfo accessibility() override;
    explicit RadioButton(std::string text = {});
    ~RadioButton() override = default;

    [[nodiscard]] bool isChecked() const noexcept { return checked_; }
    // setChecked(true) unchecks every sibling RadioButton under the same parent;
    // those siblings emit toggled(false).
    void setChecked(bool checked);

    void setText(std::string text);
    [[nodiscard]] const std::string& text() const noexcept { return text_; }

    Signal<void(bool)> toggled;

    [[nodiscard]] Size sizeHint() const override;
    void paintEvent(PaintEvent& event) override;

protected:
    void mousePressEvent(MouseEvent& event) override;
    void mouseReleaseEvent(MouseEvent& event) override;
    void keyPressEvent(KeyEvent& event) override;

private:
    void activate();

    std::string text_;
    bool checked_ = false;
};

}  // namespace aurora

// ===== widgets/progress_bar.hpp =====
namespace aurora {

// Read-only progress indicator. Value is normalized to [0, 1]. A short bar
// (8 DIP high) by default; enabling the text label grows it to 20 DIP.
class ProgressBar : public Widget {
public:
    [[nodiscard]] AccessibleInfo accessibility() override;
    ProgressBar();
    ~ProgressBar() override = default;

    void setValue(float value);  // clamped to [0, 1]
    [[nodiscard]] float value() const noexcept { return value_; }

    void setShowText(bool show);
    [[nodiscard]] bool showText() const noexcept { return show_text_; }

    [[nodiscard]] Size sizeHint() const override;
    void paintEvent(PaintEvent& event) override;

private:
    float value_ = 0.0f;
    bool show_text_ = false;
};

}  // namespace aurora

// ===== widgets/slider.hpp =====
namespace aurora {

// Single-value slider. Horizontal sliders grow to the right, vertical sliders
// grow upwards (minimum at the bottom). The thumb follows the mouse while the
// button is held; arrows/Home/End/PageUp/PageDown and the wheel step the value.
class Slider : public Widget {
public:
    [[nodiscard]] AccessibleInfo accessibility() override;
    explicit Slider(Orientation orientation = Orientation::Horizontal);
    ~Slider() override = default;

    // `minimum` > `maximum` is normalized by swapping the two bounds.
    void setRange(float minimum, float maximum);
    [[nodiscard]] float minimum() const noexcept { return minimum_; }
    [[nodiscard]] float maximum() const noexcept { return maximum_; }

    // Clamped to [minimum(), maximum()]; emits valueChanged() when it changes.
    void setValue(float value);
    [[nodiscard]] float value() const noexcept { return value_; }

    // Granularity used by mouse dragging, the keyboard and the wheel. <= 0 means
    // continuous (keyboard/wheel use 1/100 of the range per step).
    void setStep(float step);
    [[nodiscard]] float step() const noexcept { return step_; }

    [[nodiscard]] Size sizeHint() const override;
    void paintEvent(PaintEvent& event) override;

    Signal<void(float)> valueChanged;

protected:
    void mousePressEvent(MouseEvent& event) override;
    void mouseMoveEvent(MouseEvent& event) override;
    void mouseReleaseEvent(MouseEvent& event) override;
    void keyPressEvent(KeyEvent& event) override;
    void wheelEvent(WheelEvent& event) override;

private:
    [[nodiscard]] float valueRatio() const;
    [[nodiscard]] Rect trackRect() const;
    [[nodiscard]] Point thumbCenter() const;
    [[nodiscard]] float positionToValue(Point position) const;
    void updateValue(float value);

    Orientation orientation_ = Orientation::Horizontal;
    float minimum_ = 0.0f;
    float maximum_ = 100.0f;
    float value_ = 0.0f;
    float step_ = 1.0f;
};

}  // namespace aurora

// ===== widgets/group_box.hpp =====
namespace aurora {

// Titled container. Inherits Panel's background/border/padding support and adds
// a rounded frame whose top border is interrupted by the title text. The top
// padding is always at least the title line height + 8 DIP.
class GroupBox : public Panel {
public:
    explicit GroupBox(std::string title = {});
    ~GroupBox() override = default;

    void setTitle(std::string title);
    [[nodiscard]] const std::string& title() const noexcept { return title_; }

    // Enforces padding.top >= title height + 8 before delegating to Panel.
    void setPadding(Insets padding);

    [[nodiscard]] Size sizeHint() const override;
    void paintEvent(PaintEvent& event) override;

private:
    void layoutEvent() override;
    [[nodiscard]] float titleHeight() const;
    [[nodiscard]] Insets effectivePadding() const;

    std::string title_;
};

}  // namespace aurora

// ===== widgets/separator.hpp =====
namespace aurora {

// Thin divider line. Horizontal separators are 1 DIP tall (and vice versa);
// they stretch along their length when the layout gives them extra space.
class Separator : public Widget {
public:
    explicit Separator(Orientation orientation = Orientation::Horizontal);
    ~Separator() override = default;

    void setOrientation(Orientation orientation);
    [[nodiscard]] Orientation orientation() const noexcept { return orientation_; }

    [[nodiscard]] Size sizeHint() const override;
    void paintEvent(PaintEvent& event) override;

private:
    Orientation orientation_ = Orientation::Horizontal;
};

}  // namespace aurora

// ===== widgets/spacer.hpp =====
namespace aurora {

// Empty flexible placeholder. Its sizeHint() is the preferred size passed to
// the constructor; give it a layout stretch to absorb remaining space.
class Spacer : public Widget {
public:
    explicit Spacer(Size preferred = {});
    ~Spacer() override = default;

    void setPreferredSize(Size size);
    [[nodiscard]] Size preferredSize() const noexcept { return preferred_; }

    [[nodiscard]] Size sizeHint() const override;

private:
    Size preferred_;
};

}  // namespace aurora

// ===== widgets/tool_bar.hpp =====
namespace aurora {

// Compact horizontal command bar. It is a Panel with a horizontal BoxLayout;
// callers add buttons, separators and a stretch spacer.
class ToolBar final : public Panel {
public:
    ToolBar();
    ~ToolBar() override = default;

    Button& addButton(std::string text);
    void addSeparator();
    void addSpacer();
};

}  // namespace aurora

// ===== widgets/status_bar.hpp =====
namespace aurora {

// Single-row status bar: left-aligned primary text, right-aligned secondary
// text, small font and a 1 DIP separator along the top edge. Never takes focus.
class StatusBar : public Widget {
public:
    [[nodiscard]] AccessibleInfo accessibility() override {
        AccessibleInfo info;
        info.role = AccessibleRole::StatusBar;
        return info;
    }
    StatusBar();
    ~StatusBar() override = default;

    void setText(std::string text);
    [[nodiscard]] const std::string& text() const noexcept { return text_; }

    void setRightText(std::string text);
    [[nodiscard]] const std::string& rightText() const noexcept { return right_text_; }

    [[nodiscard]] Size sizeHint() const override;
    void paintEvent(PaintEvent& event) override;

private:
    std::string text_;
    std::string right_text_;
};

}  // namespace aurora

// ===== widgets/scroll_bar.hpp =====
namespace aurora {

// Thin scroll bar with a rounded thumb. Usually created by ScrollView but it
// can also be used standalone (e.g. next to a custom scrolling area).
//
// The scrollable content is modelled as `range() + pageSize()`: the value is a
// scroll offset in [0, range()] and pageSize() is the viewport extent used to
// size the thumb. Both are plain DIP values; the widget never talks to Win32.
class ScrollBar : public Widget {
public:
    explicit ScrollBar(Orientation orientation = Orientation::Vertical);
    ~ScrollBar() override;

    [[nodiscard]] Orientation orientation() const noexcept { return orientation_; }
    void setOrientation(Orientation orientation);

    // Maximum scroll offset; the valid value range is [0, range()].
    [[nodiscard]] float range() const noexcept { return range_; }
    void setRange(float maximum);

    // Viewport extent, used for the thumb-to-track ratio.
    [[nodiscard]] float pageSize() const noexcept { return page_size_; }
    void setPageSize(float page_size);

    [[nodiscard]] float value() const noexcept { return value_; }
    void setValue(float value);

    [[nodiscard]] Size sizeHint() const override;
    void paintEvent(PaintEvent& event) override;

    // Emitted whenever value() changes (user interaction and setValue()).
    Signal<void(float)> valueChanged;

protected:
    void mousePressEvent(MouseEvent& event) override;
    void mouseReleaseEvent(MouseEvent& event) override;
    void mouseMoveEvent(MouseEvent& event) override;
    void wheelEvent(WheelEvent& event) override;
    void cancelInteraction() override;

private:
    [[nodiscard]] float trackLength() const;
    [[nodiscard]] float thumbLength(float track_length) const;
    [[nodiscard]] Rect thumbRect() const;
    void applyValue(float new_value, bool emit_signal);

    Orientation orientation_;
    float range_ = 1.0f;
    float page_size_ = 1.0f;
    float value_ = 0.0f;
    float drag_offset_ = 0.0f;
    bool dragging_ = false;
};

}  // namespace aurora

// ===== widgets/text_box.hpp =====
namespace aurora {

// Single-line text editor.
//
// The public API uses UTF-8 (like the rest of Aurora) while editing happens on
// an internal std::wstring (UTF-16, matching Win32). Caret and selection
// indices are UTF-16 code unit offsets; navigation skips surrogate pairs so the
// caret never splits a code point.
class TextBox : public Widget {
public:
    [[nodiscard]] AccessibleInfo accessibility() override;
    explicit TextBox(std::string text = {});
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

}  // namespace aurora

// ===== widgets/text_area.hpp =====
namespace aurora {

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

// ===== widgets/date_picker.hpp =====
namespace aurora {

class Window;

struct Date {
    int year = 1970;
    int month = 1;
    int day = 1;

    [[nodiscard]] bool operator==(const Date&) const noexcept = default;
};

// Date field with a borderless month-grid popup. The popup is created lazily and
// reused; choosing a day emits dateChanged and closes the popup.
class DatePicker final : public Widget {
public:
    explicit DatePicker(Date date = Date{0, 1, 1});
    ~DatePicker() override;

    [[nodiscard]] Date date() const noexcept { return date_; }
    void setDate(Date date);

    [[nodiscard]] bool isPopupOpen() const noexcept;

    void openPopup();
    void closePopup();

    [[nodiscard]] Size sizeHint() const override;
    void paintEvent(PaintEvent& event) override;

    Signal<void(Date)> dateChanged;

protected:
    void mousePressEvent(MouseEvent& event) override;
    void keyPressEvent(KeyEvent& event) override;

private:
    class CalendarPopup;
    friend class CalendarPopup;

    void changeMonth(int delta);
    void changeDay(int delta);

    Date date_;
    std::unique_ptr<Window> popup_;
    CalendarPopup* calendar_ = nullptr;
};

// Two DatePicker fields arranged side by side (start / end).
class DateRangePicker final : public Widget {
public:
    DateRangePicker();
    ~DateRangePicker() override;

    void setRange(Date start, Date end);
    [[nodiscard]] std::pair<Date, Date> range() const noexcept { return {start_, end_}; }
    void setStartDate(Date date);
    void setEndDate(Date date);

    [[nodiscard]] Size sizeHint() const override;
    void paintEvent(PaintEvent& event) override;

    Signal<void(Date, Date)> rangeChanged;

protected:
    void resizeEvent(ResizeEvent& event) override;

private:
    void applyDateChange();

    Date start_{2026, 1, 1};
    Date end_{2026, 1, 31};
    DatePicker* start_picker_ = nullptr;
    DatePicker* end_picker_ = nullptr;
};

// Grid color picker with keyboard navigation and a colorChanged signal.
class ColorPicker final : public Widget {
public:
    ColorPicker();
    ~ColorPicker() override;

    void setPalette(std::vector<Color> colors);
    [[nodiscard]] const std::vector<Color>& palette() const noexcept { return palette_; }

    void setColor(Color color);
    [[nodiscard]] Color color() const noexcept;

    void setColumns(int columns);
    [[nodiscard]] int columns() const noexcept { return columns_; }

    [[nodiscard]] Size sizeHint() const override;
    void paintEvent(PaintEvent& event) override;

    Signal<void(Color)> colorChanged;

protected:
    void mousePressEvent(MouseEvent& event) override;
    void keyPressEvent(KeyEvent& event) override;

private:
    [[nodiscard]] Rect cellRect(int index) const;
    void selectIndex(int index);

    std::vector<Color> palette_;
    int columns_ = 8;
    int selected_ = 0;
    Color current_;
};

// Drop-down color button: opens a ColorPicker in a borderless popup.
class ColorPickerButton final : public Widget {
public:
    ColorPickerButton();
    ~ColorPickerButton() override;

    void setColor(Color color);
    [[nodiscard]] Color color() const noexcept { return color_; }

    [[nodiscard]] bool isPopupOpen() const noexcept;
    void openPopup();
    void closePopup();

    [[nodiscard]] Size sizeHint() const override;
    void paintEvent(PaintEvent& event) override;

    Signal<void(Color)> colorChanged;

protected:
    void mousePressEvent(MouseEvent& event) override;

private:
    Color color_{255, 255, 255};
    std::unique_ptr<Window> popup_;
    ColorPicker* picker_ = nullptr;
};

enum class ChartType : std::uint8_t { Line, Bar };

// Lightweight chart for dashboards: single data series, line or bar.
class Chart final : public Widget {
public:
    Chart();
    ~Chart() override;

    void setValues(std::vector<double> values);
    [[nodiscard]] const std::vector<double>& values() const noexcept { return values_; }
    [[nodiscard]] double maximum() const noexcept;

    void setChartType(ChartType type);
    [[nodiscard]] ChartType chartType() const noexcept { return type_; }

    [[nodiscard]] Size sizeHint() const override;
    void paintEvent(PaintEvent& event) override;

    Signal<void()> valuesChanged;

private:
    std::vector<double> values_;
    ChartType type_ = ChartType::Bar;
};

struct WizardPage {
    std::string title;
    std::string description;
};

// Minimal wizard container: page indicator, Back/Next/Finish buttons.
class Wizard final : public Widget {
public:
    Wizard();
    ~Wizard() override;

    void setPages(std::vector<WizardPage> pages);
    [[nodiscard]] const std::vector<WizardPage>& pages() const noexcept { return pages_; }
    [[nodiscard]] int currentIndex() const noexcept { return current_; }
    void setCurrentIndex(int index);

    [[nodiscard]] bool isLastPage() const noexcept;
    bool next();
    bool back();
    void finish();

    [[nodiscard]] Size sizeHint() const override;
    void paintEvent(PaintEvent& event) override;

    Signal<void(int)> pageChanged;
    Signal<void()> finished;

protected:
    void mousePressEvent(MouseEvent& event) override;
    void keyPressEvent(KeyEvent& event) override;

private:
    [[nodiscard]] Rect backButtonRect() const;
    [[nodiscard]] Rect nextButtonRect() const;
    void notifyPage();

    std::vector<WizardPage> pages_;
    int current_ = 0;
};

struct PropertyEntry {
    std::string category;
    std::string name;
    std::string value;
    // Optional stable lookup key; falls back to name.
    std::string key;
    bool read_only = false;
    // Non-empty turns the row into a cycling choice editor.
    std::vector<std::string> choices;
};

// Editable property grid without reflection or code generation: category
// headers plus name/value rows. Bool and choice rows activate on click; text
// rows open an inline TextBox.
class PropertyGrid final : public Widget {
public:
    [[nodiscard]] AccessibleInfo accessibility() override {
        AccessibleInfo info;
        info.role = AccessibleRole::Table;
        return info;
    }
    PropertyGrid();
    ~PropertyGrid() override;

    void setProperties(std::vector<PropertyEntry> properties);
    [[nodiscard]] const std::vector<PropertyEntry>& properties() const noexcept {
        return properties_;
    }
    [[nodiscard]] int propertyCount() const noexcept {
        return static_cast<int>(properties_.size());
    }

    [[nodiscard]] std::string value(std::string_view key) const;
    bool setValue(std::string_view key, std::string value, bool emit_change = true);

    [[nodiscard]] int selectedIndex() const noexcept { return selected_; }
    void setSelectedIndex(int index);

    // Activates the editor for a row: bool/choice toggles, text starts editing.
    void activate(int index);
    void beginEdit(int index);
    void commitEdit();
    void cancelEdit();

    void setRowHeight(float height);
    [[nodiscard]] float rowHeight() const noexcept { return row_height_; }

    [[nodiscard]] Size sizeHint() const override;
    void paintEvent(PaintEvent& event) override;

    Signal<void(int)> selectionChanged;
    Signal<void(const std::string&, const std::string&)> valueChanged;

protected:
    void mousePressEvent(MouseEvent& event) override;
    void mouseDoubleClickEvent(MouseEvent& event) override;
    void keyPressEvent(KeyEvent& event) override;

private:
    friend struct detail::WindowPrivate;
    [[nodiscard]] int rowAt(Point point) const;
    [[nodiscard]] Rect rowRect(int item_index) const;
    [[nodiscard]] int nextSelected(int direction) const;
    void finishEdit(bool commit);

    std::vector<PropertyEntry> properties_;
    int selected_ = -1;
    float row_height_ = 30.0f;
    TextBox* editor_ = nullptr;
    int editing_index_ = -1;
    Connection editor_submitted_;
};

enum class NotificationSeverity : std::uint8_t { Info, Success, Warning, Error };

// In-app notification banner (title + message + severity accent).
class Notification final : public Widget {
public:
    [[nodiscard]] AccessibleInfo accessibility() override {
        AccessibleInfo info;
        info.role = AccessibleRole::Text;
        return info;
    }
    Notification();
    ~Notification() override;

    void setTitle(std::string title);
    [[nodiscard]] const std::string& title() const noexcept { return title_; }
    void setMessage(std::string message);
    [[nodiscard]] const std::string& message() const noexcept { return message_; }
    void setSeverity(NotificationSeverity severity);
    [[nodiscard]] NotificationSeverity severity() const noexcept { return severity_; }

    [[nodiscard]] Size sizeHint() const override;
    void paintEvent(PaintEvent& event) override;

private:
    std::string title_;
    std::string message_;
    NotificationSeverity severity_ = NotificationSeverity::Info;
};

enum class DockSide : std::uint8_t { Left, Top, Right, Bottom, Fill };

// Fixed-extent docking container: children are arranged into edge docks or a
// remaining fill area. Extents are DIPs; no splitter yet.
class DockContainer final : public Widget {
public:
    DockContainer();
    ~DockContainer() override;

    Widget& dock(std::unique_ptr<Widget> widget, DockSide side, float extent = 160.0f);
    void clearDocks();
    [[nodiscard]] std::size_t dockCount() const noexcept { return entries_.size(); }

    template <typename T, typename... Args>
    T& emplaceDock(DockSide side, float extent = 160.0f, Args&&... args) {
        auto owned = std::make_unique<T>(std::forward<Args>(args)...);
        T& reference = *owned;
        dock(std::move(owned), side, extent);
        return reference;
    }

    [[nodiscard]] Size sizeHint() const override;
    void paintEvent(PaintEvent& event) override;

protected:
    void mousePressEvent(MouseEvent& event) override;
    void mouseMoveEvent(MouseEvent& event) override;
    void mouseReleaseEvent(MouseEvent& event) override;
    void resizeEvent(ResizeEvent& event) override;

private:
    struct Entry {
        Widget* widget = nullptr;
        DockSide side = DockSide::Fill;
        float extent = 160.0f;
    };

    void arrangeDocks();

    std::vector<Entry> entries_;
    int dragging_entry_ = -1;
    Point drag_start_{};
    float drag_start_extent_ = 0.0f;
};

}  // namespace aurora

// ===== widgets/list_box.hpp =====
namespace aurora {

// Single-column list with internal vertical scrolling.
//
// The scroll bar is painted by the control itself (no child ScrollBar) so the
// hit-testing and z-order stay trivial; it only appears when the items are
// taller than the viewport. Selection follows click / keyboard; a double click
// or Enter emits itemActivated().
class ListBox : public Widget {
public:
    [[nodiscard]] AccessibleInfo accessibility() override {
        AccessibleInfo info;
        info.role = AccessibleRole::List;
        return info;
    }
    ListBox();
    ~ListBox() override;

    void addItem(std::string item);
    void insertItem(int index, std::string item);
    bool removeItem(int index);
    void clearItems();

    [[nodiscard]] std::span<const std::string> items() const noexcept;
    [[nodiscard]] int count() const noexcept;

    // -1 clears the selection; values outside [-1, count) are treated as -1.
    [[nodiscard]] int currentIndex() const noexcept { return current_index_; }
    void setCurrentIndex(int index);
    [[nodiscard]] std::string currentText() const;

    [[nodiscard]] Size sizeHint() const override;
    void paintEvent(PaintEvent& event) override;

    // Geometry of one row in local coordinates; used by UI Automation. Returns
    // an empty rect for out-of-range indices.
    [[nodiscard]] Rect itemRect(int index) const;

    Signal<void(int)> currentChanged;
    // Emitted on a left click that selects a row (single click commit).
    Signal<void(int)> itemClicked;
    Signal<void(int)> itemActivated;

protected:
    void mousePressEvent(MouseEvent& event) override;
    void mouseReleaseEvent(MouseEvent& event) override;
    void mouseMoveEvent(MouseEvent& event) override;
    void mouseDoubleClickEvent(MouseEvent& event) override;
    void mouseLeaveEvent(MouseEvent& event) override;
    void wheelEvent(WheelEvent& event) override;
    void keyPressEvent(KeyEvent& event) override;
    void focusInEvent(FocusEvent& event) override;
    void focusOutEvent(FocusEvent& event) override;
    void layoutEvent() override;
    void cancelInteraction() override;

private:
    [[nodiscard]] float rowHeight() const;
    [[nodiscard]] float viewportHeight() const;
    [[nodiscard]] float contentHeight() const;
    [[nodiscard]] float maximumScroll() const;
    [[nodiscard]] bool scrollbarVisible() const;
    [[nodiscard]] float scrollbarWidth() const;
    [[nodiscard]] Rect scrollbarThumbRect() const;
    [[nodiscard]] int rowAt(float y) const;
    [[nodiscard]] int pageStep() const;

    void setCurrentIndexInternal(int index, bool emit_signal);
    void setScrollOffset(float offset);
    void ensureVisible(int index);
    void clampScrollOffset();

    std::vector<std::string> items_;
    int current_index_ = -1;
    int hover_index_ = -1;
    int pressed_row_ = -1;
    float scroll_offset_ = 0.0f;
    bool dragging_scrollbar_ = false;
    float scrollbar_drag_offset_ = 0.0f;
};

}  // namespace aurora


// ===== widgets/scroll_view.hpp =====
namespace aurora {

class ScrollBar;

// Clipping container with overlay scroll bars.
//
// The content widget is laid out at its sizeHint() (expanded to at least the
// viewport) and shifted by -scrollOffset(); the ScrollBar children are drawn on
// top and only appear when the content overflows. Wheel scrolling is consumed
// when it actually changes the offset, so a ScrollView nested in another one
// still bubbles at its edges.
class ScrollView : public Widget {
public:
    ScrollView();
    ~ScrollView() override;

    // Takes ownership; replacing the content destroys the previous one.
    void setContent(std::unique_ptr<Widget> content);
    [[nodiscard]] Widget* content() noexcept { return content_; }
    [[nodiscard]] const Widget* content() const noexcept { return content_; }

    void setScrollOffset(Point offset);
    [[nodiscard]] Point scrollOffset() const noexcept { return offset_; }

    [[nodiscard]] Size sizeHint() const override;
    void paintEvent(PaintEvent& event) override;

protected:
    void wheelEvent(WheelEvent& event) override;
    void layoutEvent() override;

private:
    void applyOffset(Point offset);
    void updateScrollBars();
    void onBarValueChanged(Orientation orientation, float value);

    Widget* content_ = nullptr;
    ScrollBar* vertical_bar_ = nullptr;
    ScrollBar* horizontal_bar_ = nullptr;
    Point offset_;
    bool syncing_bars_ = false;
    Connection vertical_bar_connection_;
    Connection horizontal_bar_connection_;
    // The content child is destroyed after ScrollView members; a ScopedConnection
    // prevents a dangling [this] callback during base-class destruction.
    ScopedConnection content_connection_;
};

}  // namespace aurora

// ===== widgets/combo_box.hpp =====
namespace aurora {

class ListBox;
class Window;

// Drop-down selection control.
//
// The closed state paints like a text field with a chevron. Opening creates a
// borderless top-most popup Window whose content is a ListBox; the popup closes
// itself on selection, Escape or deactivation. Popup destruction is deferred by
// one millisecond (Timer) so the Window is never deleted from inside its own
// event dispatch.
class ComboBox : public Widget {
public:
    [[nodiscard]] AccessibleInfo accessibility() override;
    ComboBox();
    ~ComboBox() override;

    void addItem(std::string item);
    void clearItems();
    [[nodiscard]] int count() const noexcept;
    [[nodiscard]] int currentIndex() const noexcept { return current_index_; }
    // -1 clears the selection; values outside [-1, count) are treated as -1.
    void setCurrentIndex(int index);
    [[nodiscard]] std::string currentText() const;

    [[nodiscard]] std::string placeholder() const;
    void setPlaceholder(std::string placeholder);

    [[nodiscard]] bool isPopupOpen() const noexcept { return popup_ != nullptr; }
    // Open/close the drop-down programmatically (also used by UI Automation).
    void openPopup();
    void closePopup();

    [[nodiscard]] Size sizeHint() const override;
    void paintEvent(PaintEvent& event) override;

    Signal<void(int)> currentChanged;

protected:
    void mousePressEvent(MouseEvent& event) override;
    void mouseReleaseEvent(MouseEvent& event) override;
    void keyPressEvent(KeyEvent& event) override;

private:
    void showPopup();
    void requestClosePopup();
    void finishClosePopup();
    void moveCurrent(int delta);
    void commitFromPopup(int index);

    std::vector<std::string> items_;
    int current_index_ = -1;
    std::string placeholder_;
    std::unique_ptr<Window> popup_;
    ListBox* popup_list_ = nullptr;
    Timer popup_close_timer_;
    Connection close_timer_connection_;
    Connection popup_deactivated_connection_;
    Connection popup_key_connection_;
    Connection popup_current_connection_;
    Connection popup_activated_connection_;
    ScopedConnection owner_closed_connection_;
    bool closing_ = false;
    bool syncing_popup_ = false;
};

}  // namespace aurora

// ===== widgets/tab_view.hpp =====
namespace aurora {

// Tabbed page container. Pages are ordinary widgets owned by the TabView; only
// the current page is visible. The tab strip is self-painted and can be aligned
// to the start, the center or the end of the widget (or stretched to fill it).
//
// Interaction:
//  - Left click on a tab activates it.
//  - Mouse hover highlights the tab under the cursor.
//  - With keyboard focus: Left/Right/Home/End change the current tab and
//    Ctrl+Tab / Ctrl+Shift+Tab cycle through the pages.
class TabView : public Widget {
public:
    [[nodiscard]] AccessibleInfo accessibility() override {
        AccessibleInfo info;
        info.role = AccessibleRole::Tab;
        return info;
    }
    TabView();
    ~TabView() override;

    // Appends a page, takes ownership and returns its index. The first page
    // becomes current automatically.
    int addTab(std::string title, std::unique_ptr<Widget> page);

    // Adds a translated tab; the title is re-resolved on language changes.
    int addTabKey(std::string title_key, std::unique_ptr<Widget> page);

    void retranslate() override;
    // Removes the tab at `index` (the page is destroyed). Returns false when the
    // index is out of range.
    bool removeTab(int index);
    // Removes and destroys every tab.
    void clearTabs();

    [[nodiscard]] int tabCount() const noexcept;
    [[nodiscard]] std::string_view tabTitle(int index) const;
    void setTabTitle(int index, std::string title);

    // -1 means "no page"; values above the last index clamp to the last page.
    void setCurrentIndex(int index);
    [[nodiscard]] int currentIndex() const noexcept;
    [[nodiscard]] Widget* currentPage() const noexcept;
    // Page widget at `index`, or nullptr when the index is out of range.
    [[nodiscard]] Widget* page(int index) const noexcept;

    void setTabAlignment(Align alignment);
    [[nodiscard]] Align tabAlignment() const noexcept { return alignment_; }

    // Height of the tab strip in DIPs (theme.metrics.tabHeight).
    [[nodiscard]] float tabHeaderHeight() const;

    // Emitted whenever the current index changes (including -1 when the last
    // tab is removed). The argument is the new current index.
    Signal<void(int)> currentChanged;

    [[nodiscard]] Size sizeHint() const override;
    void paintEvent(PaintEvent& event) override;

protected:
    void mousePressEvent(MouseEvent& event) override;
    void mouseMoveEvent(MouseEvent& event) override;
    void mouseLeaveEvent(MouseEvent& event) override;
    void keyPressEvent(KeyEvent& event) override;
    void layoutEvent() override;

private:
    struct Tab {
        std::string title;
        Widget* page = nullptr;
        std::string translation_key;
    };

    // Recomputes the cached tab rectangles for the current geometry/alignment.
    void ensureTabRects() const;
    void markTabRectsDirty();
    void layoutPages();
    void updatePageVisibility();
    void synchronizeCurrentIndex(bool emit_change);
    [[nodiscard]] int tabIndexAt(Point point) const;
    [[nodiscard]] Rect headerRect() const;
    [[nodiscard]] Rect pageRect() const;

    std::vector<Tab> tabs_;
    int current_index_ = -1;
    int hover_index_ = -1;
    Align alignment_ = Align::Start;

    // Cached tab strip layout; mutable so painting and hit testing can refresh
    // it without logical state changes.
    mutable std::vector<Rect> tab_rects_;
    mutable bool tab_rects_dirty_ = true;
};

}  // namespace aurora

// ===== widgets/toast.hpp =====
namespace aurora {

// Lightweight transient notification card. Parent owns the widget; present()
// shows it and starts the auto-dismiss timer. It never deletes itself so the
// caller keeps full ownership.
class Toast final : public Widget {
public:
    [[nodiscard]] AccessibleInfo accessibility() override;
    explicit Toast(std::string message, std::chrono::milliseconds duration = std::chrono::milliseconds{4000});
    ~Toast() override = default;

    void setTitle(std::string title);
    [[nodiscard]] const std::string& title() const noexcept { return title_; }

    void setMessage(std::string message);
    [[nodiscard]] const std::string& message() const noexcept { return message_; }

    void setActionText(std::string text);
    [[nodiscard]] const std::string& actionText() const noexcept { return action_text_; }

    void setDuration(std::chrono::milliseconds duration) noexcept { duration_ = duration; }

    // Shows the toast and starts the auto-dismiss timer when duration > 0.
    void present();
    // Hides the toast (idempotent) and emits dismissed once.
    void dismiss();
    // Programmatic equivalent of clicking the action text.
    void activateAction();

    [[nodiscard]] bool isPresented() const noexcept { return presented_; }

    Signal<void()> actionTriggered;
    Signal<void()> dismissed;

    [[nodiscard]] Size sizeHint() const override;
    void paintEvent(PaintEvent& event) override;

protected:
    void mousePressEvent(MouseEvent& event) override;

    void mouseReleaseEvent(MouseEvent& event) override;
    void keyPressEvent(KeyEvent& event) override;

private:
    [[nodiscard]] Rect actionRect() const noexcept;
    [[nodiscard]] bool hasAction() const noexcept { return !action_text_.empty(); }

    std::string title_;
    std::string message_;
    std::string action_text_;
    std::chrono::milliseconds duration_{4000};
    bool presented_ = false;
    bool activating_ = false;
    Timer timer_;
    Connection timer_connection_;
};

}  // namespace aurora

// ===== widgets/ribbon.hpp =====
namespace aurora {

// Tabbed command ribbon: each tab is a ToolBar page. A compact stand-in for
// the MFC/Qt ribbon/toolbar pattern.
class Ribbon final : public TabView {
public:
    Ribbon();
    ~Ribbon() override = default;

    ToolBar& addTab(std::string title);
};

}  // namespace aurora

// ===== widgets/menu_bar.hpp =====
namespace aurora {

class MenuBar;
class Window;

namespace detail {
class MenuPanel;
}

// A single drop-down menu owned by a MenuBar. Items are plain label/action/
// shortcut triples; separators are horizontal dividers.
class Menu {
public:
    Menu(const Menu&) = delete;
    Menu& operator=(const Menu&) = delete;
    Menu(Menu&&) = delete;
    Menu& operator=(Menu&&) = delete;

    void setTitle(std::string title);
    [[nodiscard]] const std::string& title() const noexcept { return title_; }

    Menu& addItem(std::string label, std::function<void()> action = {}, std::string shortcut = {});
    Menu& addSeparator();
    void clear();

    [[nodiscard]] std::size_t itemCount() const noexcept { return items_.size(); }
    [[nodiscard]] bool isEmpty() const noexcept { return items_.empty(); }

private:
    struct Item {
        bool separator = false;
        std::string label;
        std::string shortcut;
        std::function<void()> action;
    };

    friend class MenuBar;

    Menu(MenuBar* owner, std::string title);

    MenuBar* owner_ = nullptr;
    std::string title_;
    std::vector<Item> items_;
};

// A horizontal menu bar: self-painted titles that open a borderless popup
// window containing the menu items. Clicking a title opens its menu; while a
// menu is open moving over another title switches to it. The popup closes on
// item activation, on Escape and when it loses activation (click elsewhere).
class MenuBar : public Widget {
public:
    [[nodiscard]] AccessibleInfo accessibility() override {
        AccessibleInfo info;
        info.role = AccessibleRole::MenuBar;
        return info;
    }
    MenuBar();
    ~MenuBar() override;

    // Appends a menu and returns it. The MenuBar owns the Menu.
    Menu& addMenu(std::string title);
    void clearMenus();
    [[nodiscard]] int menuCount() const noexcept;
    [[nodiscard]] Menu* menuAt(int index) noexcept;
    [[nodiscard]] const Menu* menuAt(int index) const noexcept;

    [[nodiscard]] Size sizeHint() const override;
    void paintEvent(PaintEvent& event) override;

protected:
    void mousePressEvent(MouseEvent& event) override;
    void mouseMoveEvent(MouseEvent& event) override;
    void mouseLeaveEvent(MouseEvent& event) override;
    void keyPressEvent(KeyEvent& event) override;
    void layoutEvent() override;

private:
    friend class Menu;

    void ensurePopup();
    void openMenu(int index);
    void closePopup();
    void handlePopupDeactivated();
    void handlePopupKey(Key key);
    void handleItemActivated(std::function<void()> action);

    void markTitleRectsDirty();
    void ensureTitleRects() const;
    [[nodiscard]] Rect titleRect(int index) const;
    [[nodiscard]] int menuIndexAt(Point point) const;

    void suppressNextOpen(int index);
    [[nodiscard]] bool consumeSuppressedOpen(int index);

    std::vector<std::unique_ptr<Menu>> menus_;
    mutable std::vector<Rect> title_rects_;
    mutable bool title_rects_dirty_ = true;

    int hover_index_ = -1;
    int open_index_ = -1;
    int suppressed_index_ = -1;
    std::chrono::steady_clock::time_point suppressed_until_{};
    bool closing_ = false;

    std::unique_ptr<Window> popup_;
    detail::MenuPanel* panel_ = nullptr;
    Connection popup_deactivated_;
    Connection popup_key_pressed_;
    // Disconnects automatically if this MenuBar is destroyed while the owner
    // window is still alive (content replacement / tab removal).
    ScopedConnection window_closed_;
};

}  // namespace aurora


}  // export

















