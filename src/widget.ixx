// Aurora UI public module partition: Widget base class.
export module aurora.ui:widget;

import std;
import :events;
import :accessibility;
import aurora.core;
import :paint;
import :theme;
import :layout;

export {
// ===== widgets/widget.hpp =====

namespace aurora {



class Layout;

class Painter;

struct Theme;

class Window;



namespace detail {

struct WindowPrivate;

}



// Base class of every control in the tree. Widgets are always owned by their

// parent (or by a Window for the root content widget). Coordinates are DIPs.

class Widget {

public:

    Widget();

    virtual ~Widget();
    [[nodiscard]] virtual AccessibleInfo accessibility() { return {}; }



    Widget(const Widget&) = delete;

    Widget& operator=(const Widget&) = delete;

    Widget(Widget&&) = delete;

    Widget& operator=(Widget&&) = delete;



    // C++23 deducing-this helper: preserves constness/value category of the

    // concrete widget type (e.g. `button.self()` in generic helpers).

    [[nodiscard]] auto&& self(this auto&& self) noexcept { return self; }



    // -- Identity -----------------------------------------------------------

    [[nodiscard]] std::string_view className() const noexcept { return type_name_; }

    // User assigned name, or className() when no name was set.

    [[nodiscard]] std::string_view name() const noexcept;

    void setName(std::string name);
    void setNameScope(bool scoped) noexcept { name_scope_ = scoped; }

    // e.g. "Button[name=ok] pos=(10,20) size=(80,36)".

    [[nodiscard]] std::string debugString() const;



    // -- Tree ---------------------------------------------------------------

    [[nodiscard]] Widget* parent() const noexcept { return parent_; }

    [[nodiscard]] std::span<Widget* const> children() const noexcept;

    [[nodiscard]] std::size_t childCount() const noexcept { return children_.size(); }

    [[nodiscard]] bool hasChildren() const noexcept { return !children_.empty(); }



    // Takes ownership; child must not already have a parent.

    Widget& addChild(std::unique_ptr<Widget> child);



    template <typename T, typename... Args>

        requires std::derived_from<T, Widget>

    T& emplaceChild(Args&&... args) {

        auto owned = std::make_unique<T>(std::forward<Args>(args)...);

        T& reference = *owned;

        addChild(std::move(owned));

        return reference;

    }



    // Removes without destroying; caller receives ownership.

    [[nodiscard]] std::unique_ptr<Widget> takeChild(Widget& child);

    // Removes and destroys. Returns false when `child` is not our child.

    bool removeChild(Widget& child);

    void clearChildren();



    void raise();

    void lower();

    [[nodiscard]] int indexOfChild(const Widget& child) const;



    [[nodiscard]] bool isAncestorOf(const Widget& other) const noexcept;

    // Depth-first (pre-order) traversal including *this. Callback receives

    // Widget& (or const Widget& for a const tree). No coroutine allocation.

    template <typename Function>

    void forEachPreorder(Function&& function) {

        std::invoke(function, *this);

        for (Widget* child : children()) {

            child->forEachPreorder(function);

        }

    }

    template <typename Function>

    void forEachPreorder(Function&& function) const {

        std::invoke(function, *this);

        for (Widget* child : children()) {

            std::as_const(*child).forEachPreorder(function);

        }

    }

    [[nodiscard]] Widget* findByName(std::string_view name);



    // -- Geometry (DIP) -----------------------------------------------------

    [[nodiscard]] Point position() const noexcept { return geometry_.position(); }

    [[nodiscard]] Size size() const noexcept { return geometry_.size(); }

    [[nodiscard]] Rect geometry() const noexcept { return geometry_; }

    [[nodiscard]] Rect rect() const noexcept { return {0.0f, 0.0f, size().width, size().height}; }



    void setPosition(Point position);

    void setSize(Size size);

    void setGeometry(Rect geometry);

    // Animates geometry from the current rect to target. The returned animation
    // must outlive the widget; it advances with the Application timer.
    [[nodiscard]] std::unique_ptr<Animation> animateGeometry(
        Rect target, std::chrono::milliseconds duration = std::chrono::milliseconds{200},
        Easing easing = Easing::OutQuad);



    [[nodiscard]] Point mapToWindow(Point point) const noexcept;

    [[nodiscard]] Rect mapToWindow(Rect rect) const noexcept;

    [[nodiscard]] Point mapFromWindow(Point point) const noexcept;

    [[nodiscard]] Rect boundsInWindow() const noexcept;



    // Returns the deepest visible+enabled descendant containing a point given

    // in this widget's parent coordinate space (pass content coords for root).

    [[nodiscard]] Widget* hitTest(Point point_in_parent_space);



    // -- Painting -----------------------------------------------------------

    // Schedules a repaint of this widget.

    void update();

    // `dirty` is in local coordinates; clipped to rect().

    void update(Rect dirty);

    // Safe "delete from inside its own event/signal callback": the widget is
    // detached and destroyed after the outer dispatch returns. takeChild cancels it.
    // Safe if called more than once. A parentless widget has no effect.
    void deleteLater();



    virtual void paintEvent(PaintEvent& event);

    // Optional Direct2D layer. When WindowOptions::d2d_widgets is enabled the
    // framework renders this into an offscreen D2D target and composites it
    // over the normal GDI+ widget tree. Bounds are physical pixels.
    virtual void paintD2D(D2DRenderer& renderer, Rect pixel_bounds);

    // Called after all children are painted; used for scrollbars and overlays.

    virtual void paintOverlayEvent(PaintEvent& event);



    // -- Visibility / enabled state ----------------------------------------

    [[nodiscard]] bool isVisible() const;

    void setVisible(bool visible);

    void show();

    void hide();



    [[nodiscard]] bool isEnabled() const;

    void setEnabled(bool enabled);



    // -- Focus --------------------------------------------------------------

    [[nodiscard]] FocusPolicy focusPolicy() const noexcept { return focus_policy_; }

    void setFocusPolicy(FocusPolicy policy);
    void setTabIndex(int value) noexcept { tab_index_ = value; }
    [[nodiscard]] int tabIndex() const noexcept { return tab_index_; }

    [[nodiscard]] bool hasFocus() const noexcept { return has_focus_; }

    void setFocus();

    void clearFocus();

    // IME integration: text controls opt in and report the caret in window DIPs
    // so Window can position the composition/candidate windows.
    [[nodiscard]] virtual bool wantsImeInput() const noexcept { return false; }
    [[nodiscard]] virtual Rect caretRect() const;

    [[nodiscard]] bool isFocusWithin() const;



    // -- Mouse state / cursor ----------------------------------------------

    [[nodiscard]] bool isHovered() const noexcept { return hovered_; }

    [[nodiscard]] bool isPressed() const noexcept { return pressed_; }

    [[nodiscard]] CursorShape cursor() const noexcept { return cursor_; }

    void setCursor(CursorShape cursor) { cursor_ = cursor; }



    // -- Layout -------------------------------------------------------------

    [[nodiscard]] virtual Size sizeHint() const;

    // Height required at the given width; widgets with wrapping text override.

    [[nodiscard]] virtual float heightForWidth(float width) const;

    // True only for widgets whose height depends on the assigned width.

    // Layouts use this to avoid calling sizeHint() again for every child.

    [[nodiscard]] virtual bool hasHeightForWidth() const noexcept { return false; }

    // Framework API: cached sizeHint() clamped to min/max and constraints.

    [[nodiscard]] Size measure(Constraints constraints) const;



    [[nodiscard]] Size minimumSize() const noexcept { return minimum_size_; }

    [[nodiscard]] Size maximumSize() const noexcept { return maximum_size_; }

    void setMinimumSize(Size size);

    void setMaximumSize(Size size);

    void setFixedSize(Size size);



    // Hints used by the parent layout.

    [[nodiscard]] int layoutStretch() const noexcept { return layout_stretch_; }

    void setLayoutStretch(int stretch);

    [[nodiscard]] Align layoutAlignment() const noexcept { return layout_alignment_; }

    void setLayoutAlignment(Align alignment);



    [[nodiscard]] const Layout* layout() const noexcept { return layout_.get(); }

    [[nodiscard]] Layout* layout() noexcept { return layout_.get(); }

    void setLayout(std::unique_ptr<Layout> layout);



    template <typename T, typename... Args>

        requires std::derived_from<T, Layout>

    T* setLayout(Args&&... args) {

        auto owned = std::make_unique<T>(std::forward<Args>(args)...);

        T* raw = owned.get();

        setLayout(std::move(owned));

        return raw;

    }



    void invalidateLayout();

    // Invalidates sizeHint caches for this widget and every descendant, then

    // requests one relayout. Used for theme swaps (font/metrics changes).

    void invalidateLayoutTree();



    // -- Window / theme -----------------------------------------------------

    [[nodiscard]] Window* window() const noexcept { return window_; }

    [[nodiscard]] const Theme& theme() const;

    [[nodiscard]] float scale() const noexcept;

    [[nodiscard]] const Font& font() const;

    void setFont(const Font& font);

    // Optional translation key; retranslate() re-resolves it through the
    // global Translator when the application language changes.
    void setTextKey(std::string key);
    [[nodiscard]] const std::string& textKey() const noexcept { return text_key_; }

    // Strongly typed per-widget style override; empty properties fall back to
    // the global StyleSheet and then to the widget's theme defaults.
    void setStyle(StyleProperties style);

    void clearStyle();

    [[nodiscard]] std::optional<StyleProperties> style() const noexcept { return style_; }

    [[nodiscard]] StyleProperties resolvedStyle() const;

    virtual void retranslate();



    // -- Signals ------------------------------------------------------------

    // Emitted at the start of destruction (before children are destroyed).

    Signal<void()> destroyed;



protected:

    // Type name for debugging/inspection, e.g. "Button".

    explicit Widget(std::string_view type_name);



    // -- Event handlers -----------------------------------------------------

    // Calling event.accept() marks the event as handled; unhandled events keep

    // bubbling to the parent.

    virtual void mousePressEvent(MouseEvent& event);

    virtual void mouseReleaseEvent(MouseEvent& event);

    virtual void mouseMoveEvent(MouseEvent& event);

    virtual void mouseDoubleClickEvent(MouseEvent& event);

    virtual void mouseEnterEvent(MouseEvent& event);

    virtual void mouseLeaveEvent(MouseEvent& event);

    virtual void wheelEvent(WheelEvent& event);

    virtual void keyPressEvent(KeyEvent& event);

    virtual void keyReleaseEvent(KeyEvent& event);

    virtual void textInputEvent(TextInputEvent& event);

    virtual void compositionEvent(CompositionEvent& event);

    virtual void focusInEvent(FocusEvent& event);

    virtual void focusOutEvent(FocusEvent& event);

    virtual void resizeEvent(ResizeEvent& event);

    virtual void contextMenuEvent(ContextMenuEvent& event);



    // Performs layout of this widget's own children. Called by the window's

    // layout pass and on resize. Containers with padding override it.

    virtual void layoutEvent();



    // Controls maintaining their own pressed state (buttons, check boxes, ...)

    // call this instead of touching the private flag directly.

    void setPressed(bool pressed);



    // Applies an event-driven repaint without changing geometry.

    void scheduleRepaint();



    // Called when mouse capture is lost (focus switch, widget hidden/disabled)

    // so that controls can reset drag/selection state. Default: no-op.

    virtual void cancelInteraction();



private:

    friend class Window;

    friend class Application;

    friend struct detail::WindowPrivate;



    void attachToWindow(Window* window);

    void detachFromWindow();

    void invalidateSizeHintChain();

    void rebuildChildPointers();



    std::string type_name_;

    bool name_scope_ = false;
    std::string name_;

    Widget* parent_ = nullptr;

    Window* window_ = nullptr;

    // One request per attachment. Detaching cancels the old request even
    // when the very same object is later returned to the very same parent.
    std::shared_ptr<int> pending_delete_;
    // UI Automation references expire on detach, even if takeChild retains this widget.
    std::shared_ptr<int> uia_attachment_;

    std::vector<std::unique_ptr<Widget>> children_;

    std::vector<Widget*> child_ptrs_;

    std::vector<ScopedConnection> animation_connections_;



    Rect geometry_;

    std::unique_ptr<Layout> layout_;

    Size minimum_size_{0.0f, 0.0f};

    Size maximum_size_{Constraints::unbounded(), Constraints::unbounded()};

    int layout_stretch_ = 0;

    Align layout_alignment_ = Align::Stretch;



    int tab_index_ = std::numeric_limits<int>::max();
    FocusPolicy focus_policy_ = FocusPolicy::None;

    CursorShape cursor_ = CursorShape::Arrow;



    bool visible_ = true;

    bool enabled_ = true;

    bool hovered_ = false;

    bool pressed_ = false;

    bool has_focus_ = false;



    std::optional<Font> font_;

    std::optional<StyleProperties> style_;

    std::string text_key_;



    mutable bool size_hint_dirty_ = true;

    mutable Size cached_size_hint_{0.0f, 0.0f};

    // Set when an ancestor/descendant needs arrange; the window layout pass

    // only invokes layoutEvent() on dirty containers.

    bool layout_dirty_ = true;

};



template <typename T>

concept WidgetT = std::derived_from<T, Widget>;



}  // namespace aurora



}  // export




