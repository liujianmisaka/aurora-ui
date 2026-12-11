// Aurora UI public module partition: core value types, errors, signals and constraints.
export module aurora.core:core;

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

#ifndef AURORA_CXX_API_VERSION
#define AURORA_CXX_API_VERSION 400
#endif

// Source-level C++ API version (MAJOR*10000 + MINOR*100 + PATCH). This is not a
// binary ABI guarantee; see docs/12-C++-ABI策略.md.
inline constexpr std::uint32_t kCxxApiVersion = AURORA_CXX_API_VERSION;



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

enum class TextDirection : std::uint8_t { Auto, LeftToRight, RightToLeft };



struct TextAlignment {

    TextHAlign horizontal = TextHAlign::Left;

    TextVAlign vertical = TextVAlign::Middle;

    // Auto keeps the legacy LTR path. RightToLeft requests a right-to-left
    // paragraph format (basic BiDi support).
    TextDirection direction = TextDirection::Auto;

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

// Optional UI-thread dispatcher installed by Application. Background workers
// can use postToUiThread(); it returns false when no dispatcher is installed
// (for example in a headless test process), in which case the caller may run
// the task directly.
using UiTask = std::function<void()>;
void setUiTaskDispatcher(std::function<void(UiTask)> dispatcher);
[[nodiscard]] bool postToUiThread(UiTask task);

// Scans the first strong character and returns RTL for Hebrew/Arabic blocks,
// LTR for Latin/CJK, and Auto when the string has no strong direction.
[[nodiscard]] TextDirection detectTextDirection(std::string_view utf8_text);

// Simplified UBA run-level reordering: returns logical run indices in visual
// left-to-right order. Runs are classified by their first strong character.
[[nodiscard]] std::vector<int> bidiRunOrder(std::span<const std::string_view> runs,
                                           TextDirection base_direction = TextDirection::Auto);

// Simplified character-level UBA reorder: returns UTF-8 byte offsets in visual
// left-to-right order (strong/neutral levels + L2 reversal).
[[nodiscard]] std::vector<int> bidiCharOrder(std::string_view utf8_text,
                                             TextDirection base_direction = TextDirection::Auto);

// UBA-style character order with weak/neutral/implicit and ASCII bracket-pair
// rules. Returns UTF-8 byte offsets in visual order.
[[nodiscard]] std::vector<int> bidiCharOrderUba(std::string_view utf8_text,
                                                TextDirection base_direction = TextDirection::Auto);

// Mirrors a bracket/punctuation codepoint for RTL visual order. Returns the
// unchanged codepoint when no mirrored counterpart exists.
[[nodiscard]] char32_t bidiMirrorCodepoint(char32_t codepoint) noexcept;

// Applies bracket mirroring to every codepoint of a UTF-8 string.
[[nodiscard]] std::string bidiMirrorText(std::string_view utf8_text);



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



}  // export



