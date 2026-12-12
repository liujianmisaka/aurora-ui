export module aurora.ui:advanced_controls;

import std;
import aurora.core;
import :events;
import :accessibility;
import :paint;
import :theme;
import :widget;
import :text_controls;

export {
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
    struct EditorContext {
        std::string key;
        std::string value;
        std::function<void(std::string)> commit;
        std::function<void()> cancel;
    };
    using EditorFactory = std::function<std::unique_ptr<Widget>(const EditorContext&)>;
    using Validator = std::function<Status(std::string_view)>;
    void setEditorFactory(std::string key, EditorFactory factory);
    void setValidator(std::string key, Validator validator);
    [[nodiscard]] std::string validationError(std::string_view key) const;
    Signal<void(const std::string&, const std::string&)> editRejected;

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

    std::map<std::string, EditorFactory, std::less<>> editors_;
    std::map<std::string, Validator, std::less<>> validators_;
    std::map<std::string, std::string, std::less<>> errors_;
    Widget* custom_editor_ = nullptr;
    std::shared_ptr<int> session_;
    std::uint64_t revision_ = 0;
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

enum class DockMode : std::uint8_t { Docked, Floating, AutoHide, Hidden };

// Resizable edge panes, optional floating tool windows and auto-hide strips.
// Only explicitly named panes participate in layout persistence.
class DockContainer final : public Widget {
public:
    DockContainer();
    ~DockContainer() override;

    Widget& dock(std::unique_ptr<Widget> widget, DockSide side, float extent = 160.0f);
    bool dockNamed(std::string id, std::unique_ptr<Widget> widget, DockSide side, float extent = 160);
    [[nodiscard]] Widget* dockWidget(std::string_view id) const;
    [[nodiscard]] Window* floatingWindow(std::string_view id) const;
    bool setDockMode(std::string_view id, DockMode mode);
    bool placeDock(std::string_view id, DockSide side, float extent);
    bool reveal(std::string_view id);
    [[nodiscard]] std::string saveLayout() const;
    [[nodiscard]] Status restoreLayout(std::string_view layout);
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
        std::string id;
        DockMode mode = DockMode::Docked;
        Widget* tab = nullptr;
        std::shared_ptr<Window> floating;
        Rect bounds{80, 80, 320, 240};
    };

    Entry* findDock(std::string_view id);
    void dismiss();
    void arrangeDocks();
    ScopedConnection outside_press_;
    ScopedConnection deactivate_;

    std::vector<Entry> entries_;
    int dragging_entry_ = -1;
    Point drag_start_{};
    float drag_start_extent_ = 0.0f;
};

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
}  // export
