// Aurora UI module partition: events.
export module aurora.ui:events;

import std;
import aurora.core;

export {
// ===== core/event.hpp =====

namespace aurora {



class Painter;

class Widget;



class Event {

public:

    enum class Type : std::uint8_t {

        None,

        MousePress,

        MouseRelease,

        MouseMove,

        MouseDoubleClick,

        MouseEnter,

        MouseLeave,

        Wheel,

        KeyPress,

        KeyRelease,

        TextInput,

        Paint,

        Resize,

        FocusIn,

        FocusOut,

        Close,

        ContextMenu,

        Composition,

    };



    explicit Event(Type type) : type_(type) {}

    Event(const Event&) = delete;

    Event& operator=(const Event&) = delete;

    virtual ~Event() = default;



    [[nodiscard]] Type type() const noexcept { return type_; }

    [[nodiscard]] bool isAccepted() const noexcept { return accepted_; }

    void accept() noexcept { accepted_ = true; }

    void ignore() noexcept { accepted_ = false; }



    // Widget that the event was targeted at (set by the dispatcher).

    [[nodiscard]] Widget* target() const noexcept { return target_; }

    void setTarget(Widget* target) noexcept { target_ = target; }



private:

    Type type_;

    bool accepted_ = false;

    Widget* target_ = nullptr;

};



class MouseEvent : public Event {

public:

    MouseEvent(Type type, Point position, Point global_position, MouseButton button = MouseButton::None,

               Modifier modifiers = Modifier::None, int click_count = 1)

        : Event(type),

          position_(position),

          global_position_(global_position),

          button_(button),

          modifiers_(modifiers),

          click_count_(click_count) {}



    // Position in the coordinate space of the widget currently receiving the

    // event; translated automatically while bubbling.

    [[nodiscard]] Point position() const noexcept { return position_; }

    [[nodiscard]] Point globalPosition() const noexcept { return global_position_; }

    [[nodiscard]] MouseButton button() const noexcept { return button_; }

    [[nodiscard]] Modifier modifiers() const noexcept { return modifiers_; }

    [[nodiscard]] int clickCount() const noexcept { return click_count_; }



    void setPosition(Point position) noexcept { position_ = position; }



private:

    Point position_;

    Point global_position_;

    MouseButton button_;

    Modifier modifiers_;

    int click_count_;

};



class WheelEvent : public Event {

public:

    WheelEvent(Point position, Point global_position, float delta_x, float delta_y, Modifier modifiers)

        : Event(Type::Wheel),

          position_(position),

          global_position_(global_position),

          delta_x_(delta_x),

          delta_y_(delta_y),

          modifiers_(modifiers) {}



    [[nodiscard]] Point position() const noexcept { return position_; }

    [[nodiscard]] Point globalPosition() const noexcept { return global_position_; }

    // One notch of a classic wheel is 1.0; positive y scrolls up.

    [[nodiscard]] float deltaX() const noexcept { return delta_x_; }

    [[nodiscard]] float deltaY() const noexcept { return delta_y_; }

    [[nodiscard]] Modifier modifiers() const noexcept { return modifiers_; }



    void setPosition(Point position) noexcept { position_ = position; }



private:

    Point position_;

    Point global_position_;

    float delta_x_;

    float delta_y_;

    Modifier modifiers_;

};



class KeyEvent : public Event {

public:

    KeyEvent(Type type, Key key, Modifier modifiers, bool auto_repeat)

        : Event(type), key_(key), modifiers_(modifiers), auto_repeat_(auto_repeat) {}



    [[nodiscard]] Key key() const noexcept { return key_; }

    [[nodiscard]] Modifier modifiers() const noexcept { return modifiers_; }

    [[nodiscard]] bool isAutoRepeat() const noexcept { return auto_repeat_; }



private:

    Key key_;

    Modifier modifiers_;

    bool auto_repeat_;

};



class TextInputEvent : public Event {

public:

    explicit TextInputEvent(std::string text) : Event(Type::TextInput), text_(std::move(text)) {}



    [[nodiscard]] const std::string& text() const noexcept { return text_; }



private:

    std::string text_;

};



// IME composition update. `text` is the current composition string (UTF-8),

// `cursor` is the caret offset inside it in UTF-16 code units. Empty text means

// composition ended/cancelled.

class CompositionEvent : public Event {

public:

    CompositionEvent(std::string text, int cursor)

        : Event(Type::Composition), text_(std::move(text)), cursor_(cursor) {}



    [[nodiscard]] const std::string& text() const noexcept { return text_; }

    [[nodiscard]] int cursor() const noexcept { return cursor_; }



private:

    std::string text_;

    int cursor_ = 0;

};



class PaintEvent : public Event {

public:

    PaintEvent(Painter& painter, Rect dirty) : Event(Type::Paint), painter_(painter), dirty_(dirty) {}



    [[nodiscard]] Painter& painter() const noexcept { return painter_; }

    [[nodiscard]] Rect dirtyRect() const noexcept { return dirty_; }



private:

    Painter& painter_;

    Rect dirty_;

};



class ResizeEvent : public Event {

public:

    ResizeEvent(Size old_size, Size new_size) : Event(Type::Resize), old_size_(old_size), new_size_(new_size) {}



    [[nodiscard]] Size oldSize() const noexcept { return old_size_; }

    [[nodiscard]] Size newSize() const noexcept { return new_size_; }



private:

    Size old_size_;

    Size new_size_;

};



class FocusEvent : public Event {

public:

    explicit FocusEvent(Type type) : Event(type) {}

};



class CloseEvent : public Event {

public:

    CloseEvent() : Event(Type::Close) {}

};



class ContextMenuEvent : public Event {

public:

    ContextMenuEvent(Point position, Point global_position)

        : Event(Type::ContextMenu), position_(position), global_position_(global_position) {}



    [[nodiscard]] Point position() const noexcept { return position_; }

    [[nodiscard]] Point globalPosition() const noexcept { return global_position_; }



    void setPosition(Point position) noexcept { position_ = position; }



private:

    Point position_;

    Point global_position_;

};



}  // namespace aurora



}  // export




