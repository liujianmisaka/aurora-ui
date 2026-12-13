export module aurora.ui:basic_controls;

import std;
import aurora.core;
import :events;
import :accessibility;
import :paint;
import :theme;
import :widget;

export {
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

// Radio button: an 18 DIP circle plus a text label. Radio buttons that share the
// same parent are mutually exclusive: checking one unchecks its siblings.
class RadioButton : public Widget {
public:
    [[nodiscard]] AccessibleInfo accessibility() override;
    explicit RadioButton(std::string text = {});
    ~RadioButton() override = default;

    [[nodiscard]] bool isChecked() const noexcept { return checked_; }
    void setGroup(std::string group) { group_ = std::move(group); }
    [[nodiscard]] const std::string& group() const noexcept { return group_; }
    // setChecked(true) unchecks siblings in this group;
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

    std::string group_;
    std::string text_;
    bool checked_ = false;
};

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

// The button retains its command subscription for its lifetime.
void bindCommand(Button& button, std::shared_ptr<CommandRouter> router, std::string id);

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
}  // export
