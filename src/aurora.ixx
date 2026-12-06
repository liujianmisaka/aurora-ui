// Aurora UI public module interface (source of truth for the public API).
//
// All public declarations live in module purview. The Win32/GDI+ module
// implementation units in src/**/*.cpp define these exported entities.
// The std module is used for the standard library; the real build is Ninja +
// MSVC (cmake --preset msvc), and IntelliSense uses compile_commands.json.
export module aurora;

import std;

export {
// ===== core/types.hpp =====
// Aurora UI - core value types.
//
// All public geometry is expressed in DIPs (device-independent pixels, 1/96
// inch) with float precision. Win32 physical pixels never leak into the public
// API; the platform layer converts at the boundary.


namespace aurora {

inline constexpr float kPi = 3.14159265358979323846f;
inline constexpr float kEpsilon = 1.0e-4f;

[[nodiscard]] constexpr float clampf(float value, float low, float high) {
    return value < low ? low : (value > high ? high : value);
}

[[nodiscard]] constexpr float lerp(float a, float b, float t) {
    return a + (b - a) * clampf(t, 0.0f, 1.0f);
}

[[nodiscard]] constexpr int roundToInt(float value) {
    return static_cast<int>(value >= 0.0f ? value + 0.5f : value - 0.5f);
}

[[nodiscard]] constexpr bool nearlyEqual(float a, float b, float eps = kEpsilon) {
    // Avoid std::abs(): MSVC's floating-point overload is not constexpr yet.
    const float difference = a >= b ? a - b : b - a;
    return difference <= eps;
}

// ---------------------------------------------------------------------------
// Geometry
// ---------------------------------------------------------------------------

struct Point {
    float x = 0.0f;
    float y = 0.0f;

    constexpr Point() = default;
    constexpr Point(float x_value, float y_value) : x(x_value), y(y_value) {}

    [[nodiscard]] constexpr Point operator+(Point other) const { return {x + other.x, y + other.y}; }
    [[nodiscard]] constexpr Point operator-(Point other) const { return {x - other.x, y - other.y}; }
    [[nodiscard]] constexpr Point operator-() const { return {-x, -y}; }
    [[nodiscard]] constexpr Point operator*(float factor) const { return {x * factor, y * factor}; }
    [[nodiscard]] constexpr Point operator/(float divisor) const { return {x / divisor, y / divisor}; }
    constexpr Point& operator+=(Point other) { x += other.x; y += other.y; return *this; }
    constexpr Point& operator-=(Point other) { x -= other.x; y -= other.y; return *this; }
    [[nodiscard]] constexpr bool operator==(Point other) const { return x == other.x && y == other.y; }
    [[nodiscard]] constexpr bool operator!=(Point other) const { return !(*this == other); }
};

struct Size {
    float width = 0.0f;
    float height = 0.0f;

    constexpr Size() = default;
    constexpr Size(float width_value, float height_value) : width(width_value), height(height_value) {}

    [[nodiscard]] constexpr bool isEmpty() const { return width <= 0.0f || height <= 0.0f; }
    [[nodiscard]] constexpr float area() const { return width * height; }
    [[nodiscard]] constexpr Size expandedTo(Size other) const {
        return {std::max(width, other.width), std::max(height, other.height)};
    }
    [[nodiscard]] constexpr Size boundedTo(Size other) const {
        return {std::min(width, other.width), std::min(height, other.height)};
    }
    [[nodiscard]] constexpr Size scaled(float factor) const { return {width * factor, height * factor}; }
    [[nodiscard]] constexpr Size operator+(Size other) const { return {width + other.width, height + other.height}; }
    [[nodiscard]] constexpr Size operator-(Size other) const { return {width - other.width, height - other.height}; }
    [[nodiscard]] constexpr bool operator==(Size other) const { return width == other.width && height == other.height; }
    [[nodiscard]] constexpr bool operator!=(Size other) const { return !(*this == other); }
};

struct Insets {
    float left = 0.0f;
    float top = 0.0f;
    float right = 0.0f;
    float bottom = 0.0f;

    constexpr Insets() = default;
    constexpr Insets(float left_value, float top_value, float right_value, float bottom_value)
        : left(left_value), top(top_value), right(right_value), bottom(bottom_value) {}

    [[nodiscard]] static constexpr Insets all(float value) { return {value, value, value, value}; }
    [[nodiscard]] static constexpr Insets symmetric(float horizontal, float vertical) {
        return {horizontal, vertical, horizontal, vertical};
    }
    [[nodiscard]] constexpr float horizontal() const { return left + right; }
    [[nodiscard]] constexpr float vertical() const { return top + bottom; }
    [[nodiscard]] constexpr bool isEmpty() const {
        return left == 0.0f && top == 0.0f && right == 0.0f && bottom == 0.0f;
    }
};

struct Rect {
    float x = 0.0f;
    float y = 0.0f;
    float width = 0.0f;
    float height = 0.0f;

    constexpr Rect() = default;
    constexpr Rect(float x_value, float y_value, float width_value, float height_value)
        : x(x_value), y(y_value), width(width_value), height(height_value) {}
    constexpr Rect(Point position, Size size) : x(position.x), y(position.y), width(size.width), height(size.height) {}

    [[nodiscard]] constexpr float left() const { return x; }
    [[nodiscard]] constexpr float top() const { return y; }
    [[nodiscard]] constexpr float right() const { return x + width; }
    [[nodiscard]] constexpr float bottom() const { return y + height; }
    [[nodiscard]] constexpr Point position() const { return {x, y}; }
    [[nodiscard]] constexpr Point center() const { return {x + width * 0.5f, y + height * 0.5f}; }
    [[nodiscard]] constexpr Size size() const { return {width, height}; }
    [[nodiscard]] constexpr bool isEmpty() const { return width <= 0.0f || height <= 0.0f; }

    [[nodiscard]] constexpr bool contains(Point point) const {
        return point.x >= x && point.x < x + width && point.y >= y && point.y < y + height;
    }
    [[nodiscard]] constexpr bool contains(Rect other) const {
        return other.x >= x && other.y >= y && other.right() <= right() && other.bottom() <= bottom();
    }
    [[nodiscard]] constexpr bool intersects(Rect other) const {
        return other.x < right() && x < other.right() && other.y < bottom() && y < other.bottom();
    }
    [[nodiscard]] constexpr Rect intersected(Rect other) const {
        const float x0 = std::max(x, other.x);
        const float y0 = std::max(y, other.y);
        const float x1 = std::min(right(), other.right());
        const float y1 = std::min(bottom(), other.bottom());
        if (x1 <= x0 || y1 <= y0) {
            return {};
        }
        return {x0, y0, x1 - x0, y1 - y0};
    }
    [[nodiscard]] constexpr Rect united(Rect other) const {
        if (isEmpty()) {
            return other;
        }
        if (other.isEmpty()) {
            return *this;
        }
        const float x0 = std::min(x, other.x);
        const float y0 = std::min(y, other.y);
        const float x1 = std::max(right(), other.right());
        const float y1 = std::max(bottom(), other.bottom());
        return {x0, y0, x1 - x0, y1 - y0};
    }
    [[nodiscard]] constexpr Rect adjusted(float dx1, float dy1, float dx2, float dy2) const {
        return {x + dx1, y + dy1, width - dx1 - dx2, height - dy1 - dy2};
    }
    [[nodiscard]] constexpr Rect deflated(Insets insets) const {
        return adjusted(insets.left, insets.top, insets.right, insets.bottom);
    }
    [[nodiscard]] constexpr Rect expanded(Insets insets) const {
        return adjusted(-insets.left, -insets.top, -insets.right, -insets.bottom);
    }
    [[nodiscard]] constexpr Rect translated(float dx, float dy) const { return {x + dx, y + dy, width, height}; }
    [[nodiscard]] constexpr Rect translated(Point offset) const { return translated(offset.x, offset.y); }
    [[nodiscard]] constexpr Rect movedTo(Point position) const { return {position.x, position.y, width, height}; }
    [[nodiscard]] constexpr Rect inflated(float amount) const {
        return adjusted(-amount, -amount, -amount, -amount);
    }
    [[nodiscard]] constexpr bool operator==(Rect other) const {
        return x == other.x && y == other.y && width == other.width && height == other.height;
    }
    [[nodiscard]] constexpr bool operator!=(Rect other) const { return !(*this == other); }
};

// ---------------------------------------------------------------------------
// Color
// ---------------------------------------------------------------------------

struct Color {
    std::uint8_t r = 0;
    std::uint8_t g = 0;
    std::uint8_t b = 0;
    std::uint8_t a = 255;

    constexpr Color() = default;
    constexpr Color(std::uint8_t red, std::uint8_t green, std::uint8_t blue, std::uint8_t alpha = 255)
        : r(red), g(green), b(blue), a(alpha) {}

    [[nodiscard]] static constexpr Color fromRgb(std::uint8_t red, std::uint8_t green, std::uint8_t blue) {
        return {red, green, blue, 255};
    }
    [[nodiscard]] static constexpr Color transparent() { return {0, 0, 0, 0}; }
    // 0xAARRGGBB
    [[nodiscard]] static constexpr Color fromArgb(std::uint32_t argb) {
        return {static_cast<std::uint8_t>((argb >> 16) & 0xFFu),
                static_cast<std::uint8_t>((argb >> 8) & 0xFFu),
                static_cast<std::uint8_t>(argb & 0xFFu),
                static_cast<std::uint8_t>((argb >> 24) & 0xFFu)};
    }
    // Accepts "#RGB", "#RRGGBB", "#AARRGGBB" (case insensitive, '#' optional).
    [[nodiscard]] static std::optional<Color> fromHex(std::string_view text);
    [[nodiscard]] std::string toHex(bool with_alpha = false) const;

    [[nodiscard]] constexpr std::uint32_t argb() const {
        return (static_cast<std::uint32_t>(a) << 24) | (static_cast<std::uint32_t>(r) << 16) |
               (static_cast<std::uint32_t>(g) << 8) | static_cast<std::uint32_t>(b);
    }
    [[nodiscard]] constexpr Color withAlpha(std::uint8_t alpha) const { return {r, g, b, alpha}; }
    [[nodiscard]] constexpr Color withAlphaF(float alpha) const {
        return {r, g, b, static_cast<std::uint8_t>(clampf(alpha, 0.0f, 1.0f) * 255.0f + 0.5f)};
    }
    [[nodiscard]] constexpr bool operator==(Color other) const {
        return r == other.r && g == other.g && b == other.b && a == other.a;
    }
    [[nodiscard]] constexpr bool operator!=(Color other) const { return !(*this == other); }
};

[[nodiscard]] constexpr Color mix(Color first, Color second, float t) {
    const float clamped = clampf(t, 0.0f, 1.0f);
    return {static_cast<std::uint8_t>(lerp(static_cast<float>(first.r), static_cast<float>(second.r), clamped)),
            static_cast<std::uint8_t>(lerp(static_cast<float>(first.g), static_cast<float>(second.g), clamped)),
            static_cast<std::uint8_t>(lerp(static_cast<float>(first.b), static_cast<float>(second.b), clamped)),
            static_cast<std::uint8_t>(lerp(static_cast<float>(first.a), static_cast<float>(second.a), clamped))};
}

// ---------------------------------------------------------------------------
// Enums shared by the public API
// ---------------------------------------------------------------------------

enum class Orientation : std::uint8_t { Horizontal, Vertical };

// Cross/main axis alignment. `Stretch` fills the available extent.
enum class Align : std::uint8_t { Start, Center, End, Stretch };

enum class TextHAlign : std::uint8_t { Left, Center, Right };
enum class TextVAlign : std::uint8_t { Top, Middle, Bottom };

struct TextAlignment {
    TextHAlign horizontal = TextHAlign::Left;
    TextVAlign vertical = TextVAlign::Middle;
};

enum class MouseButton : std::uint8_t { None, Left, Right, Middle, X1, X2 };

enum class Modifier : std::uint8_t {
    None = 0,
    Shift = 1U << 0U,
    Control = 1U << 1U,
    Alt = 1U << 2U,
    Super = 1U << 3U,
    CapsLock = 1U << 4U,
    NumLock = 1U << 5U,
};

[[nodiscard]] constexpr Modifier operator|(Modifier lhs, Modifier rhs) {
    return static_cast<Modifier>(static_cast<std::uint8_t>(lhs) | static_cast<std::uint8_t>(rhs));
}
[[nodiscard]] constexpr Modifier operator&(Modifier lhs, Modifier rhs) {
    return static_cast<Modifier>(static_cast<std::uint8_t>(lhs) & static_cast<std::uint8_t>(rhs));
}
constexpr Modifier& operator|=(Modifier& lhs, Modifier rhs) { return lhs = lhs | rhs; }
[[nodiscard]] constexpr bool hasModifier(Modifier modifiers, Modifier flag) {
    return (modifiers & flag) != Modifier::None;
}

enum class CursorShape : std::uint8_t {
    Arrow,
    IBeam,
    Hand,
    SizeAll,
    SizeWE,
    SizeNS,
    SizeNWSE,
    SizeNESW,
    Wait,
    Cross,
    Forbidden,
};

enum class FocusPolicy : std::uint8_t {
    None = 0,
    Click = 1U << 0U,
    Tab = 1U << 1U,
    Wheel = 1U << 2U,
    StrongFocus = (1U << 0U) | (1U << 1U),
};
[[nodiscard]] constexpr FocusPolicy operator|(FocusPolicy lhs, FocusPolicy rhs) {
    return static_cast<FocusPolicy>(static_cast<std::uint8_t>(lhs) | static_cast<std::uint8_t>(rhs));
}
[[nodiscard]] constexpr bool hasFocusPolicy(FocusPolicy policy, FocusPolicy flag) {
    return (static_cast<std::uint8_t>(policy) & static_cast<std::uint8_t>(flag)) != 0;
}

// Key codes intentionally mirror Win32 virtual-key codes so that the native
// layer can translate without a lookup table. Public API remains platform-free.
enum class Key : std::uint16_t {
    Unknown = 0x00,
    Backspace = 0x08,
    Tab = 0x09,
    Enter = 0x0D,
    Shift = 0x10,
    Control = 0x11,
    Alt = 0x12,
    Pause = 0x13,
    CapsLock = 0x14,
    Escape = 0x1B,
    Space = 0x20,
    PageUp = 0x21,
    PageDown = 0x22,
    End = 0x23,
    Home = 0x24,
    Left = 0x25,
    Up = 0x26,
    Right = 0x27,
    Down = 0x28,
    PrintScreen = 0x2C,
    Insert = 0x2D,
    Delete = 0x2E,
    Digit0 = 0x30,
    Digit1 = 0x31,
    Digit2 = 0x32,
    Digit3 = 0x33,
    Digit4 = 0x34,
    Digit5 = 0x35,
    Digit6 = 0x36,
    Digit7 = 0x37,
    Digit8 = 0x38,
    Digit9 = 0x39,
    A = 0x41,
    B = 0x42,
    C = 0x43,
    D = 0x44,
    E = 0x45,
    F = 0x46,
    G = 0x47,
    H = 0x48,
    I = 0x49,
    J = 0x4A,
    K = 0x4B,
    L = 0x4C,
    M = 0x4D,
    N = 0x4E,
    O = 0x4F,
    P = 0x50,
    Q = 0x51,
    R = 0x52,
    S = 0x53,
    T = 0x54,
    U = 0x55,
    V = 0x56,
    W = 0x57,
    X = 0x58,
    Y = 0x59,
    Z = 0x5A,
    LeftSuper = 0x5B,
    RightSuper = 0x5C,
    Menu = 0x5D,
    Numpad0 = 0x60,
    Numpad1 = 0x61,
    Numpad2 = 0x62,
    Numpad3 = 0x63,
    Numpad4 = 0x64,
    Numpad5 = 0x65,
    Numpad6 = 0x66,
    Numpad7 = 0x67,
    Numpad8 = 0x68,
    Numpad9 = 0x69,
    Multiply = 0x6A,
    Add = 0x6B,
    Separator = 0x6C,
    Subtract = 0x6D,
    Decimal = 0x6E,
    Divide = 0x6F,
    F1 = 0x70,
    F2 = 0x71,
    F3 = 0x72,
    F4 = 0x73,
    F5 = 0x74,
    F6 = 0x75,
    F7 = 0x76,
    F8 = 0x77,
    F9 = 0x78,
    F10 = 0x79,
    F11 = 0x7A,
    F12 = 0x7B,
    NumLock = 0x90,
    ScrollLock = 0x91,
    LeftShift = 0xA0,
    RightShift = 0xA1,
    LeftControl = 0xA2,
    RightControl = 0xA3,
    LeftAlt = 0xA4,
    RightAlt = 0xA5,
    Semicolon = 0xBA,
    Equal = 0xBB,
    Comma = 0xBC,
    Minus = 0xBD,
    Period = 0xBE,
    Slash = 0xBF,
    Backquote = 0xC0,
    LeftBracket = 0xDB,
    Backslash = 0xDC,
    RightBracket = 0xDD,
    Quote = 0xDE,
};

enum class FontWeight : std::uint16_t {
    Thin = 100,
    ExtraLight = 200,
    Light = 300,
    Normal = 400,
    Medium = 500,
    SemiBold = 600,
    Bold = 700,
    ExtraBold = 800,
    Black = 900,
};

enum class DialogResult : std::uint8_t { Rejected = 0, Accepted = 1 };

}  // namespace aurora

// ===== core/error.hpp =====
namespace aurora {

enum class ErrorCode : std::uint8_t {
    Unknown,
    Win32,
    InvalidArgument,
    NotFound,
    InvalidFormat,
    Io,
    Clipboard,
    NotImplemented,
};

[[nodiscard]] std::string_view errorCodeName(ErrorCode code) noexcept;

// Recoverable failure descriptor. Fatal initialization failures throw
// std::runtime_error instead (see Application).
struct Error {
    ErrorCode code = ErrorCode::Unknown;
    std::string message;

    [[nodiscard]] static Error make(ErrorCode code, std::string message);
    [[nodiscard]] static Error fromWin32(std::string_view context);
    [[nodiscard]] std::string toString() const;
};

template <typename T>
using Result = std::expected<T, Error>;

using Status = std::expected<void, Error>;

[[nodiscard]] std::string win32ErrorMessage(unsigned long code);

}  // namespace aurora

// ===== core/strings.hpp =====
namespace aurora {

// UTF-8 is the public string encoding everywhere. Invalid byte sequences are
// replaced with U+FFFD rather than throwing (UI code must never fail on text).
[[nodiscard]] std::wstring utf8ToWide(std::string_view text);
[[nodiscard]] std::string wideToUtf8(std::wstring_view text);

[[nodiscard]] std::string asciiLower(std::string_view text);
[[nodiscard]] bool startsWith(std::string_view text, std::string_view prefix);

}  // namespace aurora

// ===== core/signal.hpp =====
// Lightweight, moc-free signal/slot implementation.
//
// Design notes:
//  - UI code is single threaded; Signal is not thread safe by design.
//  - Slots are std::move_only_function so move-only captures work (C++23).
//  - Connection is an RAII handle. Disconnecting from inside a slot is safe.
//  - Emit uses a snapshot so slots may connect/disconnect during emission.


namespace aurora {

namespace detail {
struct SlotState {
    bool alive = true;
    virtual ~SlotState() = default;
    virtual void deactivate() { alive = false; }
};
}  // namespace detail

template <typename Signature>
class Signal;

// Discardable handle to a signal/slot connection, Qt style: dropping the
// handle does NOT disconnect. Call disconnect() explicitly, let the Signal be
// destroyed, or wrap it in ScopedConnection for RAII semantics.
class Connection {
public:
    Connection() = default;
    Connection(const Connection&) = delete;
    Connection& operator=(const Connection&) = delete;

    Connection(Connection&& other) noexcept : state_(std::move(other.state_)) {}
    Connection& operator=(Connection&& other) noexcept {
        if (this != &other) {
            state_ = std::move(other.state_);
        }
        return *this;
    }
    ~Connection() = default;

    void disconnect() {
        if (auto state = state_.lock()) {
            state->deactivate();
        }
        state_.reset();
    }

    [[nodiscard]] bool connected() const {
        const auto state = state_.lock();
        return state != nullptr && state->alive;
    }

private:
    template <typename Signature>
    friend class Signal;

    explicit Connection(std::weak_ptr<detail::SlotState> state) : state_(std::move(state)) {}

    std::weak_ptr<detail::SlotState> state_;
};

// RAII connection: disconnects on destruction. Move-only.
class ScopedConnection {
public:
    ScopedConnection() = default;
    // Intentionally implicit so `scoped = signal.connect(...)` works.
    ScopedConnection(Connection connection) : connection_(std::move(connection)) {}
    ScopedConnection(const ScopedConnection&) = delete;
    ScopedConnection& operator=(const ScopedConnection&) = delete;
    ScopedConnection(ScopedConnection&& other) noexcept : connection_(std::move(other.connection_)) {}
    ScopedConnection& operator=(ScopedConnection&& other) noexcept {
        if (this != &other) {
            connection_.disconnect();
            connection_ = std::move(other.connection_);
        }
        return *this;
    }
    ~ScopedConnection() { connection_.disconnect(); }

    void disconnect() { connection_.disconnect(); }
    [[nodiscard]] bool connected() const { return connection_.connected(); }

private:
    Connection connection_;
};

template <typename... Args>
class Signal<void(Args...)> {
public:
    Signal() : impl_(std::make_shared<Impl>()) {}
    Signal(const Signal&) = delete;
    Signal& operator=(const Signal&) = delete;
    Signal(Signal&&) noexcept = default;
    Signal& operator=(Signal&&) noexcept = default;
    ~Signal() = default;

    Connection connect(std::move_only_function<void(Args...)> slot) {
        auto state = std::make_shared<Slot>();
        state->callback = std::move(slot);
        impl()->slots.push_back(state);
        return Connection(std::weak_ptr<detail::SlotState>(state));
    }

    void emit(Args... args) const {
        // Keep the implementation alive even if emitting this signal destroys
        // the object that owns it (a slot may destroy its own widget).
        const std::shared_ptr<Impl> state = impl_;
        if (!state || state->slots.empty()) {
            return;
        }
        // Snapshot: a slot may connect or disconnect slots while we iterate.
        const std::vector<std::shared_ptr<Slot>> snapshot = state->slots;
        for (const auto& slot : snapshot) {
            if (slot && slot->alive && slot->callback) {
                slot->callback(args...);
            }
        }
        std::erase_if(state->slots, [](const std::shared_ptr<Slot>& slot) {
            return !slot || !slot->alive || !slot->callback;
        });
    }

    void operator()(Args... args) const { emit(std::forward<Args>(args)...); }

    void disconnectAll() {
        if (!impl_) {
            return;
        }
        for (auto& slot : impl_->slots) {
            if (slot) {
                slot->deactivate();
            }
        }
        impl_->slots.clear();
    }

    [[nodiscard]] std::size_t size() const {
        if (!impl_) {
            return 0;
        }
        std::size_t count = 0;
        for (const auto& slot : impl_->slots) {
            if (slot && slot->alive && slot->callback) {
                ++count;
            }
        }
        return count;
    }

    [[nodiscard]] bool empty() const { return size() == 0; }

private:
    struct Slot final : detail::SlotState {
        std::move_only_function<void(Args...)> callback;

        void deactivate() override {
            // Do NOT destroy the callback here: a slot may call disconnect()
            // on itself while its callable is on the stack. emit() compacts
            // dead slots after the snapshot is released.
            alive = false;
        }
    };

    struct Impl {
        std::vector<std::shared_ptr<Slot>> slots;
    };

    [[nodiscard]] std::shared_ptr<Impl> impl() {
        if (!impl_) {
            impl_ = std::make_shared<Impl>();
        }
        return impl_;
    }

    std::shared_ptr<Impl> impl_;
};

}  // namespace aurora

// ===== core/constraints.hpp =====
namespace aurora {

// Space available to a widget during a measure pass. Lives in core so widget
// headers do not need to include the full layout module.
struct Constraints {
    Size min{0.0f, 0.0f};
    Size max{std::numeric_limits<float>::max(), std::numeric_limits<float>::max()};

    [[nodiscard]] static constexpr float unbounded() { return std::numeric_limits<float>::max(); }

    [[nodiscard]] static constexpr Constraints tight(Size size) { return {size, size}; }
    [[nodiscard]] static constexpr Constraints loose(Size max_size = {unbounded(), unbounded()}) {
        return {Size{0.0f, 0.0f}, max_size};
    }
    [[nodiscard]] static constexpr Constraints fixedWidth(float width, Constraints vertical = loose()) {
        return {{width, vertical.min.height}, {width, vertical.max.height}};
    }
    [[nodiscard]] static constexpr Constraints fixedHeight(float height, Constraints horizontal = loose()) {
        return {{horizontal.min.width, height}, {horizontal.max.width, height}};
    }

    [[nodiscard]] constexpr Size constrain(Size size) const {
        // std::clamp is UB when min > max; normalize by applying max first.
        const auto bound = [](float value, float low, float high) {
            return std::max(low, std::min(value, high));
        };
        return {bound(size.width, min.width, max.width), bound(size.height, min.height, max.height)};
    }
    [[nodiscard]] constexpr bool hasBoundedWidth() const { return max.width < unbounded(); }
    [[nodiscard]] constexpr bool hasBoundedHeight() const { return max.height < unbounded(); }
    [[nodiscard]] constexpr Constraints deflated(Insets insets) const {
        const Size out_min{std::max(0.0f, min.width - insets.horizontal()),
                           std::max(0.0f, min.height - insets.vertical())};
        const Size out_max{std::max(out_min.width, max.width - insets.horizontal()),
                           std::max(out_min.height, max.height - insets.vertical())};
        return {out_min, out_max};
    }
    [[nodiscard]] constexpr Constraints loosen() const { return {{0.0f, 0.0f}, max}; }
};

}  // namespace aurora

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

// ===== paint/font.hpp =====
namespace aurora {

namespace detail {
struct FontData;
}

// A value-type font description. Sizes are in DIPs (1/96 inch). The native
// GDI+ font is created lazily on first use and shared between copies.
class Font {
public:
    Font();
    explicit Font(std::string family, float size_dip = 14.0f, FontWeight weight = FontWeight::Normal,
                  bool italic = false);

    [[nodiscard]] const std::string& family() const noexcept;
    [[nodiscard]] float size() const noexcept;
    [[nodiscard]] FontWeight weight() const noexcept;
    [[nodiscard]] bool italic() const noexcept;

    [[nodiscard]] Font withSize(float size_dip) const;
    [[nodiscard]] Font withWeight(FontWeight weight) const;
    [[nodiscard]] Font withItalic(bool italic) const;

    [[nodiscard]] bool operator==(const Font& other) const noexcept;
    [[nodiscard]] bool operator!=(const Font& other) const noexcept { return !(*this == other); }

    // Default UI font: "Segoe UI" at 14 DIP (falls back through
    // "Microsoft YaHei UI" -> "Arial" when the family is unavailable).
    [[nodiscard]] static Font systemUi(float size_dip = 14.0f);

    // Framework internal: native GDI+ font pointer. Never use from application
    // code; exposed only so the platform painter can stay header-clean.
    [[nodiscard]] void* nativeFontHandle() const;

private:
    friend class Painter;

    std::shared_ptr<detail::FontData> data_;
};

}  // namespace aurora

// ===== paint/image.hpp =====
namespace aurora {

namespace detail {
struct ImageData;
}

// Immutable bitmap. Loading is the only fallible part; drawing never fails.
class Image {
public:
    Image() = default;

    [[nodiscard]] static Result<Image> loadFromFile(const std::filesystem::path& file);
    // Blank transparent image; useful for render targets and tests.
    [[nodiscard]] static Image create(int width, int height);

    [[nodiscard]] bool isNull() const noexcept { return !data_; }
    [[nodiscard]] Size size() const noexcept;
    // Pixel access for tests/inspection. Coordinates are in image pixels.
    [[nodiscard]] Color pixelAt(int x, int y) const;

    [[nodiscard]] Status savePng(const std::filesystem::path& file) const;
    // Framework internal: native GDI+ bitmap pointer (as void*). Never use from
    // application code; exposed so the window backend can render into an Image
    // without leaking <gdiplus.h> into public modules.
    [[nodiscard]] void* nativeBitmapHandle() noexcept;

private:
    friend class Painter;
    friend class Window;
    explicit Image(std::shared_ptr<detail::ImageData> data) : data_(std::move(data)) {}

    std::shared_ptr<detail::ImageData> data_;
};

}  // namespace aurora

// ===== paint/painter.hpp =====
namespace aurora {

// Measures text in DIPs without requiring a Painter. Useful for sizeHint().
// `max_width` triggers word wrapping and returns the wrapped size.
[[nodiscard]] Size measureText(std::string_view text, const Font& font,
                               std::optional<float> max_width = std::nullopt);
// Height of a single text line for the font, in DIPs.
[[nodiscard]] float textLineHeight(const Font& font);

// Vector path used for icons and custom shapes. Coordinates are in DIPs.
class Path {
public:
    struct Impl;

    Path();
    ~Path();
    Path(Path&&) noexcept;
    Path& operator=(Path&&) noexcept;
    Path(const Path&) = delete;
    Path& operator=(const Path&) = delete;

    Path& moveTo(Point point);
    Path& lineTo(Point point);
    Path& quadraticTo(Point control, Point end);
    Path& cubicTo(Point control1, Point control2, Point end);
    Path& addRoundedRect(Rect rect, float radius);
    Path& addCircle(Point center, float radius);
    Path& addEllipse(Rect rect);
    Path& close();

private:
    friend class Painter;
    std::unique_ptr<Impl> impl_;
};

// Immediate-mode drawing surface handed to Widget::paintEvent(). Coordinates
// are in DIPs and relative to the receiving widget. The clip stack is managed
// by the framework; save()/restore() must be balanced.
class Painter {
public:
    Painter(const Painter&) = delete;
    Painter& operator=(const Painter&) = delete;
    Painter(Painter&&) = delete;
    Painter& operator=(Painter&&) = delete;
    ~Painter();

    // State
    void save();
    void restore();
    void translate(Point offset);
    void translate(float dx, float dy);
    void clipRect(Rect rect);
    [[nodiscard]] Rect clipBounds() const;
    [[nodiscard]] float scale() const noexcept;

    // Fills and strokes
    void fillRect(Rect rect, Color color);
    void fillRoundedRect(Rect rect, float radius, Color color);
    void fillLinearGradient(Rect rect, Color from, Color to, Orientation orientation = Orientation::Vertical,
                            float radius = 0.0f);
    void drawRect(Rect rect, Color color, float width = 1.0f);
    void drawRoundedRect(Rect rect, float radius, Color color, float width = 1.0f);
    void drawLine(Point from, Point to, Color color, float width = 1.0f);
    void fillCircle(Point center, float radius, Color color);
    void fillEllipse(Rect rect, Color color);
    void drawEllipse(Rect rect, Color color, float width = 1.0f);
    void fillPath(const Path& path, Color color);
    void drawPath(const Path& path, Color color, float width = 1.0f);

    // Text. `ellipsis` only applies when wrapping is disabled.
    void drawText(Rect bounds, std::string_view text, const Font& font, Color color,
                  TextAlignment alignment = {}, bool wrap = false, bool ellipsis = true);
    [[nodiscard]] Size measureText(std::string_view text, const Font& font,
                                   std::optional<float> max_width = std::nullopt) const;
    [[nodiscard]] float lineHeight(const Font& font) const;

    // Images
    void drawImage(Rect bounds, const Image& image, bool smooth = true);
    void drawImage(Rect bounds, const Image& image, Rect source, bool smooth = true);

private:
    friend class Window;
    struct Impl;

    Painter(void* native_graphics, float scale, bool direct2d_text = false, int target_width = 0,
            int target_height = 0, Rect dirty = {});
    std::unique_ptr<Impl> impl_;
};

}  // namespace aurora

// ===== theme/theme.hpp =====
namespace aurora {

// Colors of every visual role used by the built-in widgets. Custom controls
// should also source their colors here so that light/dark switching works.
struct Palette {
    Color window;        // top-level background
    Color surface;       // cards, popups, menus
    Color surfaceAlt;    // inputs, list rows, headers
    Color surfaceHover;  // hovered rows / ghost buttons
    Color border;
    Color borderStrong;
    Color text;
    Color textSecondary;
    Color textDisabled;
    Color accent;
    Color accentHover;
    Color accentPressed;
    Color onAccent;
    Color danger;
    Color dangerHover;
    Color success;
    Color warning;
    Color hoverOverlay;
    Color pressedOverlay;
    Color selection;      // text selection / active list row
    Color focusRing;
    Color scrollbarThumb;
    Color scrollbarThumbHover;
    Color separator;
};

struct Metrics {
    float cornerRadius = 10.0f;
    float controlRadius = 6.0f;
    float controlHeight = 36.0f;
    float inputHeight = 34.0f;
    float spacing = 8.0f;
    float padding = 16.0f;
    float borderWidth = 1.0f;
    float focusRingWidth = 2.0f;
    float scrollbarWidth = 10.0f;
    float sliderTrackHeight = 4.0f;
    float sliderThumbRadius = 8.0f;
    float titleBarHeight = 40.0f;
    float menuBarHeight = 34.0f;
    float statusBarHeight = 26.0f;
    float listItemHeight = 32.0f;
    float tabHeight = 40.0f;
};

struct Typography {
    Font body;
    Font bodyStrong;
    Font smallText;
    Font title;
    Font heading;
    Font mono;
};

// Stable names for theme colors, so controls (and applications) can store a
// role instead of a resolved color and follow light/dark switches at paint time.
enum class ColorRole : std::uint8_t {
    Window,
    Surface,
    SurfaceAlt,
    SurfaceHover,
    Border,
    BorderStrong,
    Text,
    TextSecondary,
    TextDisabled,
    Accent,
    AccentHover,
    AccentPressed,
    OnAccent,
    Danger,
    DangerHover,
    Success,
    Warning,
    HoverOverlay,
    PressedOverlay,
    Selection,
    FocusRing,
    ScrollbarThumb,
    ScrollbarThumbHover,
    Separator,
};

// Theme is a plain value type; Application::setTheme() swaps it at runtime.
struct Theme {
    std::string name = "light";
    bool dark_mode = false;
    Palette palette;
    Metrics metrics;
    Typography fonts;

    [[nodiscard]] static Theme light();
    [[nodiscard]] static Theme dark();
    // Windows high-contrast palette sourced from GetSysColor().
    [[nodiscard]] static Theme highContrast();

    [[nodiscard]] Color color(ColorRole role) const noexcept;
    [[nodiscard]] bool isDark() const noexcept { return dark_mode; }
};

// Built-in fallback theme used before an Application / Window exists.
[[nodiscard]] const Theme& defaultTheme();

}  // namespace aurora

// ===== layout/layout.hpp =====
namespace aurora {

class Widget;

// Base class for layout managers. Layouts measure a parent's children and
// assign their geometry once the parent's size is known.
class Layout {
public:
    virtual ~Layout() = default;
    Layout(const Layout&) = delete;
    Layout& operator=(const Layout&) = delete;

    void setMargins(Insets margins) noexcept { margins_ = margins; }
    [[nodiscard]] Insets margins() const noexcept { return margins_; }

    // Natural size of the parent's content, including margins.
    [[nodiscard]] virtual Size measure(const Widget& parent, Constraints constraints) const = 0;
    // Arrange children inside `bounds` (the parent's local DIP rect).
    virtual void arrange(Widget& parent, Rect bounds) = 0;

protected:
    Layout() = default;

    [[nodiscard]] Size measureChild(const Widget& child, Constraints constraints) const;
    [[nodiscard]] Rect contentRect(Rect bounds) const { return bounds.deflated(margins_); }

    Insets margins_;
};

}  // namespace aurora

// ===== layout/box_layout.hpp =====
namespace aurora {

// Lays visible children out in a single row (Horizontal) or column (Vertical).
//
// Main axis: every child first receives its natural size (sizeHint(), measured
// through Widget::measure()). The leftover space is then distributed
// proportionally to Widget::layoutStretch(); children with a zero stretch keep
// their natural size. When no child has a positive stretch the leftover space
// stays unused and the children are packed from the start of the content rect.
//
// Cross axis: Widget::layoutAlignment() (default Align::Stretch fills the
// available extent). Margins (Layout::setMargins) surround the whole content;
// `spacing` is inserted between adjacent visible children only.
class BoxLayout final : public Layout {
public:
    explicit BoxLayout(Orientation orientation, float spacing = 8.0f);

    [[nodiscard]] Orientation orientation() const noexcept { return orientation_; }
    [[nodiscard]] float spacing() const noexcept { return spacing_; }

    // These setters cannot invalidate the owner (Layout has no back pointer);
    // call Widget::invalidateLayout() on the owning widget afterwards.
    void setOrientation(Orientation orientation) noexcept { orientation_ = orientation; }
    void setSpacing(float spacing) noexcept { spacing_ = spacing; }

    [[nodiscard]] Size measure(const Widget& parent, Constraints constraints) const override;
    void arrange(Widget& parent, Rect bounds) override;

private:
    Orientation orientation_;
    float spacing_;
};

}  // namespace aurora

// ===== layout/grid_layout.hpp =====
namespace aurora {

// Lays visible children out row-major in a fixed number of columns.
//
// Column widths are the largest child sizeHint width per column, row heights the
// largest sizeHint height per row; a trailing partial row/column simply has
// fewer cells. `spacing` separates columns and rows, margins
// (Layout::setMargins) surround the whole grid.
//
// Expanding policy (deliberately simple): when arrange() gets a content rect
// wider than the natural grid, all leftover width is given to the last used
// column (so a "label + editor" form grows its editor column). Leftover height
// is not distributed and stays below the last row.
//
// Children are aligned inside their cell with Widget::layoutAlignment() on both
// axes (default Align::Stretch fills the cell).
class GridLayout final : public Layout {
public:
    explicit GridLayout(int column_count, float spacing = 8.0f);

    [[nodiscard]] int columnCount() const noexcept { return column_count_; }
    [[nodiscard]] float spacing() const noexcept { return spacing_; }

    // Clamped to at least 1. These setters cannot invalidate the owner (Layout
    // has no back pointer); call Widget::invalidateLayout() afterwards.
    void setColumnCount(int column_count);
    void setSpacing(float spacing) noexcept { spacing_ = spacing; }

    [[nodiscard]] Size measure(const Widget& parent, Constraints constraints) const override;
    void arrange(Widget& parent, Rect bounds) override;

private:
    int column_count_;
    float spacing_;
};

}  // namespace aurora

// ===== layout/flow_layout.hpp =====
namespace aurora {

// Packs visible children left to right and wraps to the next line when the next
// child no longer fits into the available width.
//
// measure(): with a bounded width the natural size is the bounding box of the
// wrapped rows; with an unbounded width all children stay on a single line.
// arrange(): the children are re-flowed using the width of the content rect so
// the result depends on the final parent size. `spacing` is both the horizontal
// and vertical gap; margins (Layout::setMargins) are added around the rows.
//
// A child keeps its natural width. Widget::layoutAlignment() controls the
// vertical placement inside its row (default Align::Stretch fills the row
// height).
class FlowLayout final : public Layout {
public:
    explicit FlowLayout(float spacing = 8.0f);

    [[nodiscard]] float spacing() const noexcept { return spacing_; }

    // Does not invalidate the owner (Layout has no back pointer); call
    // Widget::invalidateLayout() on the owning widget afterwards.
    void setSpacing(float spacing) noexcept { spacing_ = spacing; }

    [[nodiscard]] Size measure(const Widget& parent, Constraints constraints) const override;
    void arrange(Widget& parent, Rect bounds) override;

private:
    float spacing_;
};

}  // namespace aurora

// ===== app/timer.hpp =====
namespace aurora {

// Repeating or single-shot timer bound to the calling thread's message loop.
// The timeout signal fires during message pumping (Application::run or
// Window::showModal); timers used in a manual loop require pumping messages.
class Timer {
public:
    Timer();
    ~Timer();
    Timer(const Timer&) = delete;
    Timer& operator=(const Timer&) = delete;
    Timer(Timer&&) = delete;
    Timer& operator=(Timer&&) = delete;

    void start(std::chrono::milliseconds interval);
    void stop();

    [[nodiscard]] bool isActive() const noexcept { return id_ != 0; }
    [[nodiscard]] std::chrono::milliseconds interval() const noexcept { return interval_; }
    [[nodiscard]] bool isSingleShot() const noexcept { return single_shot_; }
    void setSingleShot(bool single_shot) noexcept { single_shot_ = single_shot; }

    Signal<void()> timeout;

private:
    std::uintptr_t id_ = 0;
    std::chrono::milliseconds interval_{0};
    bool single_shot_ = false;
};

}  // namespace aurora

// ===== app/clipboard.hpp =====
namespace aurora {

[[nodiscard]] Result<std::string> clipboardText();
[[nodiscard]] Status setClipboardText(std::string_view utf8_text);

}  // namespace aurora

// ===== app/application.hpp =====
namespace aurora {

class Window;

namespace detail {
struct ApplicationPrivate;
}

// Owns process-wide UI state: DPI awareness, GDI+, the window class, the active
// theme and the message loop. Exactly one Application may exist at a time.
class Application {
public:
    explicit Application(std::string name = "Aurora UI");
    ~Application();

    Application(const Application&) = delete;
    Application& operator=(const Application&) = delete;
    Application(Application&&) = delete;
    Application& operator=(Application&&) = delete;

    // Runs the message loop until quit() is called (or the last window closes,
    // when quitOnLastWindowClosed() is true). Returns the process exit code.
    [[nodiscard]] int run();
    void quit(int exit_code = 0);
    [[nodiscard]] bool isRunning() const noexcept;
    [[nodiscard]] int exitCode() const noexcept;

    [[nodiscard]] std::string_view name() const noexcept;
    [[nodiscard]] static Application* instance() noexcept;

    void setTheme(Theme theme);
    [[nodiscard]] const Theme& theme() const noexcept;

    void setQuitOnLastWindowClosed(bool enabled) noexcept;
    [[nodiscard]] bool quitOnLastWindowClosed() const noexcept;

    [[nodiscard]] std::span<Window* const> windows() const noexcept;

    // Pumps all currently queued messages without blocking. Returns the number
    // of messages dispatched. Also drives Timer callbacks.
    int processEvents();

    // Queues a callback to run from the event loop, after the current event
    // has been fully dispatched. Use this for deferred widget/tree deletion
    // (deleting a widget from inside its own signal handler is unsupported).
    void post(std::move_only_function<void()> task);

    Signal<void()> aboutToQuit;
    Signal<void()> themeChanged;

private:
    friend class Window;
    friend struct detail::ApplicationPrivate;

    struct Impl;
    std::unique_ptr<Impl> impl_;

    void registerWindow(Window& window);
    void unregisterWindow(Window& window);
    void onLastWindowClosed();
    void applyThemeToAllWindows();
    void processPostedTasks();
};

}  // namespace aurora

// ===== app/window.hpp =====
namespace aurora {

class Application;
class Painter;
struct Theme;
class Widget;

namespace detail {
struct WindowPrivate;
}

enum class WindowFrame : std::uint8_t {
    Standard,    // WS_OVERLAPPEDWINDOW with system title bar
    Borderless,  // WS_POPUP, used by combo boxes, menus and custom chrome
};

struct WindowOptions {
    std::string title = "Aurora UI";
    Size size{960.0f, 640.0f};          // client area, DIPs
    Size minimumSize{320.0f, 240.0f};   // client area, DIPs
    bool resizable = true;
    bool centered = true;
    bool startMaximized = false;
    bool darkTitleBar = true;           // follow the active theme
    WindowFrame frame = WindowFrame::Standard;
    bool topMost = false;
    bool toolWindow = false;            // true: no taskbar button
    // Opt-in Direct2D/DirectWrite text compositing. Off by default because the
    // per-draw DC target has measurable overhead for text-heavy UIs; GDI+ text
    // rendering remains the fast path.
    bool direct2d_text = false;
};

// Top-level native window. A Window owns a Widget tree (see content()) but is
// itself not a Widget: native lifetime and widget lifetime stay decoupled.
class Window {
public:
    explicit Window(WindowOptions options = {});
    virtual ~Window();

    Window(const Window&) = delete;
    Window& operator=(const Window&) = delete;
    Window(Window&&) = delete;
    Window& operator=(Window&&) = delete;

    // -- Native window ------------------------------------------------------
    void show();
    void hide();
    void close();
    [[nodiscard]] bool isVisible() const noexcept;
    // True for tool/popup windows (borderless combo/menu popups). Used by
    // Application to decide when the last "real" window has been closed.
    [[nodiscard]] bool isPopupWindow() const noexcept;
    // Win32 HWND. The public API is platform neutral; this is an escape hatch.
    [[nodiscard]] void* nativeHandle() const noexcept;

    // -- Content ------------------------------------------------------------
    [[nodiscard]] Widget& content();
    [[nodiscard]] const Widget& content() const;
    void setContent(std::unique_ptr<Widget> content);

    // -- Properties ---------------------------------------------------------
    [[nodiscard]] std::string title() const;
    void setTitle(std::string title);
    // Client area in DIPs.
    [[nodiscard]] Size size() const noexcept;
    void setSize(Size size);
    [[nodiscard]] Size minimumSize() const noexcept;
    void setMinimumSize(Size size);
    [[nodiscard]] Rect clientRect() const noexcept;
    void centerOnScreen();
    // Outer top-left corner in screen DIPs (for Borderless windows this is the
    // client origin). Used to place popups / menus.
    void setPosition(Point screen_position);
    [[nodiscard]] Point position() const;
    // Content (DIP) <-> screen (DIP) coordinate conversion.
    [[nodiscard]] Point contentToScreen(Point content_point) const;
    [[nodiscard]] Point screenToContent(Point screen_point) const;

    [[nodiscard]] int dpi() const noexcept;
    [[nodiscard]] float scale() const noexcept;
    [[nodiscard]] const Theme& theme() const;
    // Called by Application when the theme changes.
    void applyTheme();

    // -- Rendering / capture ------------------------------------------------
    // Renders the widget tree into an image. Works whether or not the window
    // is shown. `scale_override` <= 0 uses the window's current DPI scale.
    [[nodiscard]] Image renderToImage(float scale_override = 0.0f);
    // Renders into an existing image. `target` must already have the exact
    // pixel size implied by scale_override (or window scale when 0). This
    // avoids per-frame bitmap allocation for benchmarks/recording.
    [[nodiscard]] Status renderInto(Image& target, float scale_override = 0.0f);
    // Renders only `dirty` (content DIP coordinates) into an existing image.
    // Useful for incremental capture and for benchmarking partial repaints;
    // the target size must match the full window at the given scale.
    [[nodiscard]] Status renderInto(Image& target, Rect dirty, float scale_override = 0.0f);
    [[nodiscard]] Status saveScreenshot(const std::filesystem::path& file, float scale_override = 0.0f);

    // -- Programmatic input (automation, tests, deterministic screenshots) ---
    void dispatchMouseMove(Point position, Modifier modifiers = Modifier::None);
    void dispatchMousePress(Point position, MouseButton button = MouseButton::Left,
                            Modifier modifiers = Modifier::None);
    void dispatchMouseRelease(Point position, MouseButton button = MouseButton::Left,
                              Modifier modifiers = Modifier::None);
    void dispatchMouseDoubleClick(Point position, MouseButton button = MouseButton::Left,
                                  Modifier modifiers = Modifier::None);
    void dispatchWheel(Point position, float delta_y, Modifier modifiers = Modifier::None);
    void dispatchKeyPress(Key key, Modifier modifiers = Modifier::None);
    void dispatchKeyRelease(Key key, Modifier modifiers = Modifier::None);
    void dispatchTextInput(std::string_view utf8_text);
    // IME composition for automation/tests. Empty text ends composition.
    void dispatchComposition(std::string_view utf8_text, int cursor = 0);

    [[nodiscard]] Widget* widgetAt(Point position);
    [[nodiscard]] Widget* focusWidget() const noexcept;

    // -- Repaint requests ---------------------------------------------------
    void update();
    void update(Rect dirty);

    // -- Modal support (Dialogs) --------------------------------------------
    // Shows the window, disables `owner` (defaults to the active window), runs
    // a nested message loop and returns the dialog result. close() without an
    // explicit result reports Rejected.
    [[nodiscard]] DialogResult showModal(Window* owner = nullptr);
    void accept();
    void reject();
    void setDialogResult(DialogResult result) noexcept;
    [[nodiscard]] DialogResult dialogResult() const noexcept;
    [[nodiscard]] bool isModal() const noexcept;

    Signal<void()> closed;
    Signal<void(Size)> resized;
    Signal<void()> activated;
    Signal<void()> deactivated;
    // Unhandled key press; used by popup windows (combo boxes, menus) to close
    // on Escape. Widgets get first chance to consume the key.
    Signal<void(Key, Modifier)> keyPressed;

protected:
    // Called when the user requests a close (WM_CLOSE / close()). Accepting
    // destroys the native window; ignoring keeps it open.
    virtual void closeEvent(CloseEvent& event);

private:
    friend struct detail::WindowPrivate;
    friend class Application;
    friend class Widget;
    friend class Timer;

    struct Impl;
    std::unique_ptr<Impl> impl_;

    // Single native message entrance (Win32 values; see window.cpp).
    std::intptr_t nativeMessage(void* native_window, unsigned int message, std::uintptr_t wparam,
                                std::intptr_t lparam);

    // Paints the widget tree into a Gdiplus::Graphics (passed as void*).
    void paintScene(void* native_graphics, float render_scale, Rect dirty);
    [[nodiscard]] Status renderIntoRegion(Image& target, Rect dirty, float scale_override);
    void updateImeWindows();

    // Widget notifications.
    void requestLayout();
    void invalidateWidget(Rect content_rect);
    void focusWidget(Widget* widget);
    void clearFocusWidget();
    void widgetHidden(Widget& widget);
    void widgetDisabled(Widget& widget);
    // Clears hover/capture/focus references when a widget is being destroyed
    // (no virtual calls / repaints on the dying widget).
    void widgetBeingDestroyed(Widget& widget);

    // Painting / layout.
    void ensureLayout();
    void paintContent(Painter& painter, Rect dirty);
    void paintWidgetTree(Widget& widget, Painter& painter, Rect dirty);
    void paintNative(void* native_dc);
    void ensureBackbuffer(int pixel_width, int pixel_height);
    void updateClientMetrics();
    void resizeWindowToClient(Size client_size);
    void updateHovered(Point position);
    // Overload used by mouse dispatch when the hit-test result is already known.
    void updateHovered(Point position, Widget* hovered);
    void clearHovered();
    void requestFocusTraversal(bool backwards);

    // Input dispatch (shared by native and synthetic paths).
    void mouseMove(Point position, Modifier modifiers);
    void mousePress(Point position, MouseButton button, Modifier modifiers, int click_count);
    void mouseRelease(Point position, MouseButton button, Modifier modifiers);
    void mouseDoubleClick(Point position, MouseButton button, Modifier modifiers);
    void wheel(Point position, float delta_x, float delta_y, Modifier modifiers);
    void keyPress(Key key, Modifier modifiers, bool auto_repeat);
    void keyRelease(Key key, Modifier modifiers);
    void textInput(std::string_view utf8_text);
    void compositionChanged(std::string_view utf8_text, int cursor);

    void setWindowActive(bool active);
    void destroyNative();
    void updateDarkTitleBar();
    [[nodiscard]] bool isActiveWindow() const noexcept;
};
}  // namespace aurora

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

    virtual void paintEvent(PaintEvent& event);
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
    [[nodiscard]] bool hasFocus() const noexcept { return has_focus_; }
    void setFocus();
    void clearFocus();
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
    std::string name_;
    Widget* parent_ = nullptr;
    Window* window_ = nullptr;
    std::vector<std::unique_ptr<Widget>> children_;
    std::vector<Widget*> child_ptrs_;

    Rect geometry_;
    std::unique_ptr<Layout> layout_;
    Size minimum_size_{0.0f, 0.0f};
    Size maximum_size_{Constraints::unbounded(), Constraints::unbounded()};
    int layout_stretch_ = 0;
    Align layout_alignment_ = Align::Stretch;

    FocusPolicy focus_policy_ = FocusPolicy::None;
    CursorShape cursor_ = CursorShape::Arrow;

    bool visible_ = true;
    bool enabled_ = true;
    bool hovered_ = false;
    bool pressed_ = false;
    bool has_focus_ = false;

    std::optional<Font> font_;

    mutable bool size_hint_dirty_ = true;
    mutable Size cached_size_hint_{0.0f, 0.0f};
    // Set when an ancestor/descendant needs arrange; the window layout pass
    // only invokes layoutEvent() on dirty containers.
    bool layout_dirty_ = true;
};

template <typename T>
concept WidgetT = std::derived_from<T, Widget>;

}  // namespace aurora

// ===== widgets/panel.hpp =====
namespace aurora {

enum class ColorRole : std::uint8_t;

// Generic container: optionally paints a rounded card background / border and
// arranges its children through its Layout inside the padding box.
class Panel : public Widget {
public:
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
enum class ColorRole : std::uint8_t;

// Static text label. Optionally wraps at the width passed to heightForWidth();
// an explicit color overrides the theme text color (disabled state included).
class Label : public Widget {
public:
    explicit Label(std::string text = {});
    ~Label() override = default;

    void setText(std::string text);
    [[nodiscard]] const std::string& text() const noexcept { return text_; }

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
    explicit Button(std::string text = {});
    ~Button() override = default;

    void setText(std::string text);
    [[nodiscard]] const std::string& text() const noexcept { return text_; }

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

// ===== widgets/status_bar.hpp =====
namespace aurora {

// Single-row status bar: left-aligned primary text, right-aligned secondary
// text, small font and a 1 DIP separator along the top edge. Never takes focus.
class StatusBar : public Widget {
public:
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
    explicit TextBox(std::string text = {});
    ~TextBox() override;

    [[nodiscard]] std::string text() const;
    void setText(std::string text);
    [[nodiscard]] std::string placeholder() const;
    void setPlaceholder(std::string placeholder);

    [[nodiscard]] bool isReadOnly() const noexcept { return read_only_; }
    void setReadOnly(bool read_only);
    [[nodiscard]] bool isComposing() const noexcept { return !composition_.empty(); }
    [[nodiscard]] std::string composition() const;
    [[nodiscard]] int compositionCursor() const noexcept { return composition_cursor_; }
    // Caret rectangle in window DIPs. Updated by the most recent paint; used by
    // IME candidate/composition window positioning.
    [[nodiscard]] Rect caretRect() const;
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

// ===== widgets/model_view.hpp =====
namespace aurora {

// Abstract table model. Implementations notify the view by calling
// TableView::refresh() after data changes.
class TableModel {
public:
    TableModel() = default;
    virtual ~TableModel() = default;
    TableModel(const TableModel&) = delete;
    TableModel& operator=(const TableModel&) = delete;

    [[nodiscard]] virtual int rowCount() const = 0;
    [[nodiscard]] virtual int columnCount() const = 0;
    [[nodiscard]] virtual std::string cellText(int row, int column) const = 0;
    [[nodiscard]] virtual std::string headerText(int column) const { (void)column; return {}; }
    // Optional sorting hook; the default implementation is a no-op.
    virtual void sort(int column, bool ascending) { (void)column; (void)ascending; }
    // Emitted when row/cell data changes; TableView refreshes automatically.
    void notifyChanged() { changed.emit(); }
    Signal<void()> changed;
};

class TableView : public Widget {
public:
    TableView();
    ~TableView() override;

    void setModel(std::shared_ptr<TableModel> model);
    [[nodiscard]] std::shared_ptr<TableModel> model() const noexcept { return model_; }
    void refresh();

    [[nodiscard]] int currentRow() const noexcept { return current_row_; }
    void setCurrentRow(int row);
    void setRowHeight(float row_height);
    [[nodiscard]] float rowHeight() const noexcept { return row_height_; }

    [[nodiscard]] Size sizeHint() const override;
    void paintEvent(PaintEvent& event) override;

    Signal<void(int)> currentChanged;
    Signal<void(int)> rowActivated;

protected:
    void mousePressEvent(MouseEvent& event) override;
    void mouseDoubleClickEvent(MouseEvent& event) override;
    void wheelEvent(WheelEvent& event) override;
    void keyPressEvent(KeyEvent& event) override;

private:
    [[nodiscard]] int rowAt(Point position) const;
    void clampCurrentRow();
    void scrollToCurrent();

    std::shared_ptr<TableModel> model_;
    ScopedConnection model_changed_connection_;
    int current_row_ = -1;
    int first_visible_row_ = 0;
    float row_height_ = 30.0f;
};

class TreeNode {
public:
    explicit TreeNode(std::string text = {}, bool expanded = false);
    ~TreeNode();
    TreeNode(const TreeNode&) = delete;
    TreeNode& operator=(const TreeNode&) = delete;

    [[nodiscard]] const std::string& text() const noexcept { return text_; }
    void setText(std::string text);
    [[nodiscard]] bool isExpanded() const noexcept { return expanded_; }
    void setExpanded(bool expanded);
    [[nodiscard]] TreeNode* parent() const noexcept { return parent_; }
    [[nodiscard]] std::span<TreeNode* const> children() const noexcept;
    [[nodiscard]] TreeNode& addChild(std::string text, bool expanded = false);

private:
    friend class TreeView;
    std::string text_;
    bool expanded_ = false;
    TreeNode* parent_ = nullptr;
    std::vector<std::unique_ptr<TreeNode>> owned_children_;
    mutable std::vector<TreeNode*> child_view_;
};

class TreeView : public Widget {
public:
    TreeView();
    ~TreeView() override;

    [[nodiscard]] TreeNode& root();
    [[nodiscard]] const TreeNode& root() const;
    void refresh();

    [[nodiscard]] TreeNode* currentNode() const noexcept { return current_node_; }
    void setCurrentNode(TreeNode* node);
    void setRowHeight(float row_height);
    [[nodiscard]] float rowHeight() const noexcept { return row_height_; }

    [[nodiscard]] Size sizeHint() const override;
    void paintEvent(PaintEvent& event) override;

    Signal<void(TreeNode*)> currentChanged;

protected:
    void mousePressEvent(MouseEvent& event) override;
    void wheelEvent(WheelEvent& event) override;
    void keyPressEvent(KeyEvent& event) override;

private:
    struct VisibleRow {
        TreeNode* node = nullptr;
        int depth = 0;
    };

    [[nodiscard]] std::vector<VisibleRow> visibleRows() const;
    [[nodiscard]] int rowAt(Point position) const;
    void toggleNode(TreeNode& node);
    void scrollToCurrent();

    std::unique_ptr<TreeNode> root_;
    TreeNode* current_node_ = nullptr;
    int first_visible_row_ = 0;
    float row_height_ = 28.0f;
    mutable std::vector<VisibleRow> rows_cache_;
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
    TabView();
    ~TabView() override;

    // Appends a page, takes ownership and returns its index. The first page
    // becomes current automatically.
    int addTab(std::string title, std::unique_ptr<Widget> page);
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

// ===== widgets/dialog.hpp =====
namespace aurora {

class Button;

namespace detail {
class DialogRoot;
}

// Modal dialog window: a normal top-level Window with a themed content area, an
// optional body widget and a bottom-right button row. exec() shows the window
// modally against an owner window and returns the DialogResult.
//
// A button added with DialogResult::Accepted becomes the default button (Enter
// activates it, rendered as the primary variant). Escape rejects through the
// standard Window modal handling.
class Dialog : public Window {
public:
    explicit Dialog(std::string title, Size size = {420.0f, 260.0f});
    ~Dialog() override;

    // Replaces the body content (owned by the dialog). A Label with wrapping is
    // the typical body for message boxes.
    void setBodyWidget(std::unique_ptr<Widget> body);
    [[nodiscard]] Widget* bodyWidget() const noexcept;

    // Appends a button to the bottom-right row. The dialog owns the button;
    // clicking it stores `result` and closes the dialog.
    Button& addButton(std::string text, DialogResult result);

    // Shows the dialog modally (disables `owner` or the active window) and pumps
    // a nested message loop until the dialog closes. The result defaults to
    // Rejected when the window is closed without an explicit result.
    [[nodiscard]] DialogResult exec(Window* owner = nullptr);

private:
    void activateDefaultButton();

    detail::DialogRoot* root_ = nullptr;
    ScopedConnection key_pressed_;
};

enum class MessageBoxButtons : std::uint8_t {
    Ok,
    OkCancel,
};

// Alias kept for callers that use the singular name.
using MessageBoxButton = MessageBoxButtons;

// Static convenience dialogs built on top of Dialog.
class MessageDialog {
public:
    MessageDialog() = delete;

    [[nodiscard]] static DialogResult show(Window* owner, std::string title, std::string text,
                                           MessageBoxButtons buttons = MessageBoxButtons::Ok);
};

}  // namespace aurora

}  // export











