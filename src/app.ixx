// Aurora UI public module partition: Application and Window.
module;
#include <cstddef>
export module aurora.ui:app;

import std;
import :events;
import aurora.core;
import :events;
import aurora.core;
import :events;
import aurora.core;
import :events;
import aurora.core;
import :events;
import aurora.core;
import :paint;
import :theme;
import :widget;

export {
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

    void setLanguage(std::string language);

    [[nodiscard]] std::string language() const;

    void saveSettings(Settings& settings) const;

    [[nodiscard]] bool restoreSettings(Settings& settings);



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



enum class WindowBackdrop : std::uint8_t { None, Mica, Acrylic };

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

    // Opt-in DXGI presentation: upload the GDI+ backbuffer to a D3D11 texture
    // and present through the GPU compositor instead of BitBlt.
    bool dxgi_present = false;

    // DXGI adapter index for the presentation device; -1 = default adapter.
    int gpu_adapter = -1;

    // Opt-in Direct2D widget layer: widgets can override paintD2D() and the
    // framework composites the hardware-drawn result over the GDI+ tree.
    bool d2d_widgets = false;

    // Opt-in Direct2D HwndRenderTarget presentation (GPU composition of the
    // GDI+ backbuffer; mutually exclusive with dxgi_present).
    bool d2d_present = false;

    // Windows 11 DWM system backdrop; ignored on older Windows builds.
    WindowBackdrop backdrop = WindowBackdrop::None;

    // Legacy DWM blur-behind (Windows 7/8 era); harmless no-op on newer builds.
    bool blur_behind = false;

    // Initial whole-window opacity (1.0 = fully opaque).
    float opacity = 1.0f;

};



// Text plugin manifest:
//   name=my-plugin
//   version=1.2.0
//   entry=aurora_plugin_init
//   abi=1
//   dependencies=a,b
struct PluginManifest {
    std::string name;
    std::string version;
    std::string entry = "aurora_plugin_init";
    std::uint32_t abi_version = 1;
    std::vector<std::string> dependencies;
};

[[nodiscard]] Result<PluginManifest> loadPluginManifest(const std::filesystem::path& file);

struct SemanticVersion {
    int major = 0;
    int minor = 0;
    int patch = 0;

    [[nodiscard]] static Result<SemanticVersion> parse(std::string_view text);
    [[nodiscard]] std::string toString() const;
    [[nodiscard]] bool satisfies(std::string_view range) const;

    auto operator<=>(const SemanticVersion&) const = default;
};

// Dependency string syntax: "name", "name>=1.2.0", "name<2.0.0", "name=1.2.3".
struct PluginDependency {
    std::string name;
    std::string version_range;

    [[nodiscard]] static Result<PluginDependency> parse(std::string_view text);
};

// Resolves plugin manifests into a dependency-first load order, validating
// duplicates, missing dependencies, version ranges and cycles.
class PluginResolver {
public:
    void add(PluginManifest manifest);
    void clear();
    [[nodiscard]] std::size_t count() const noexcept { return manifests_.size(); }

    Result<std::vector<std::string>> resolve() const;

private:
    std::vector<PluginManifest> manifests_;
};

// Minimal native plugin boundary: loads a DLL and resolves C symbols through
// the stable aurora.abi-style entry points. The handle is owned.
struct PluginDescriptor {
    std::uint32_t abi_version = 0;
    const char* name = nullptr;
    const char* version = nullptr;
};

static_assert(std::is_standard_layout_v<PluginDescriptor>);
static_assert(std::is_trivially_copyable_v<PluginDescriptor>);
static_assert(offsetof(PluginDescriptor, abi_version) == 0);
static_assert(offsetof(PluginDescriptor, name) == 8);
static_assert(offsetof(PluginDescriptor, version) == 16);

// C entry point a plugin DLL may export:
//   extern "C" AURORA_PLUGIN_API const PluginDescriptor*
//   aurora_plugin_init(uint32_t host_abi_version);
using PluginInitFunction = const PluginDescriptor* (*)(std::uint32_t host_abi_version);

class Plugin {
public:
    Plugin() = default;
    ~Plugin();

    Plugin(const Plugin&) = delete;
    Plugin& operator=(const Plugin&) = delete;
    Plugin(Plugin&& other) noexcept;
    Plugin& operator=(Plugin&& other) noexcept;

    [[nodiscard]] static Result<Plugin> load(const std::filesystem::path& file);

    [[nodiscard]] bool isValid() const noexcept { return handle_ != nullptr; }
    [[nodiscard]] const std::filesystem::path& path() const noexcept { return path_; }
    [[nodiscard]] void* symbol(std::string_view name) const;

    // Resolves aurora_plugin_init and validates the descriptor ABI version.
    [[nodiscard]] Result<PluginDescriptor> initialize(
        std::uint32_t host_abi_version = 1,
        std::string_view entry = "aurora_plugin_init") const;

private:
    void* handle_ = nullptr;
    std::filesystem::path path_;
};

// Small service registry used for plugin dependency injection. Factories are
// invoked on resolve; lifetime is owned by the service implementation.
class ServiceRegistry {
public:
    using Factory = std::move_only_function<void*()>;

    void registerService(std::string name, Factory factory);

    [[nodiscard]] void* resolve(std::string_view name) const;

    [[nodiscard]] bool contains(std::string_view name) const;

    void clear();

    [[nodiscard]] std::size_t size() const noexcept { return services_.size(); }

private:
    mutable std::unordered_map<std::string, Factory> services_;
};

// Owns loaded plugin DLLs and provides simple hot-reload orchestration.
class PluginManager {
public:
    [[nodiscard]] Result<Plugin*> load(const std::filesystem::path& file);

    [[nodiscard]] bool unload(const std::filesystem::path& file);

    [[nodiscard]] Result<Plugin*> reload(const std::filesystem::path& file);

    void clear();

    [[nodiscard]] std::size_t count() const noexcept { return plugins_.size(); }
    [[nodiscard]] Plugin* at(std::size_t index) noexcept;
    [[nodiscard]] const Plugin* at(std::size_t index) const noexcept;

private:
    std::vector<Plugin> plugins_;
};

// Directory-based plugin host: scans `*.plugin.json` manifests, resolves
// dependencies/versions and loads the matching DLLs in dependency order.
class PluginHost {
public:
    explicit PluginHost(std::filesystem::path directory);

    Result<std::vector<std::string>> loadAll();
    Result<std::vector<std::string>> reloadAll();

    // Resolves manifest dependency order without loading DLLs.
    Result<std::vector<std::string>> resolveAll() const;

    [[nodiscard]] const std::filesystem::path& directory() const noexcept { return directory_; }
    [[nodiscard]] std::size_t count() const noexcept { return manager_.count(); }
    [[nodiscard]] Plugin* at(std::size_t index) noexcept { return manager_.at(index); }

private:
    std::filesystem::path directory_;
    PluginManager manager_;
};

// Page geometry for print pagination/preview (pixels at 96 DPI).
struct PrintPageSettings {
    Size page_size{794.0f, 1123.0f};  // A4 portrait at 96 DPI
    Insets margins{48.0f, 48.0f, 48.0f, 48.0f};
    // 0-based inclusive page range; last_page < 0 means "to the end".
    int first_page = 0;
    int last_page = -1;
    int copies = 1;
};

struct PrinterInfo {
    std::string name;
    bool is_default = false;
};

// Installed Windows printers (Win32 spooler enumeration).
std::vector<PrinterInfo> enumeratePrinters();

struct DeploymentCheck {
    std::string name;
    bool required = true;
    bool present = false;
    std::string detail;
};

struct DeploymentReport {
    std::vector<DeploymentCheck> checks;
    [[nodiscard]] bool ready() const {
        return std::all_of(checks.begin(), checks.end(),
                           [](const DeploymentCheck& check) {
                               return !check.required || check.present;
                           });
    }
};

// Deployment dependency inspection for portable/MSIX installs.
class Deployment {
public:
    static DeploymentReport inspect();
    static std::vector<std::string> missingRequiredDependencies();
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

    void setTitleKey(std::string key);
    [[nodiscard]] const std::string& titleKey() const noexcept;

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

    void retranslate();

    // Whole-window opacity in [0, 1] using a layered window. Useful for
    // fade-in/out transitions driven by an Animation.
    void setOpacity(float opacity);

    [[nodiscard]] float opacity() const noexcept;

    // Draws an image above the widget tree with a uniform opacity; useful for
    // snapshot cross-fades/window-level composition.
    void setOverlayImage(Image image, float opacity = 1.0f);
    void clearOverlayImage();
    void setOverlayOpacity(float opacity);
    [[nodiscard]] float overlayOpacity() const noexcept;

    // Animates opacity to target. The returned animation must not outlive the
    // window; its callback connection is owned by the window and disconnects.
    [[nodiscard]] std::unique_ptr<Animation> fadeTo(
        float target, std::chrono::milliseconds duration = std::chrono::milliseconds{200},
        Easing easing = Easing::OutQuad);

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

    // Persists/restores window position and size through Settings.
    void saveState(Settings& settings, std::string_view key = "window") const;

    [[nodiscard]] bool restoreState(Settings& settings, std::string_view key = "window");

    // Opens the system print dialog and prints the current window content at
    // 96-DPI pixel size. Cancel is a successful no-op.
    [[nodiscard]] Status print(std::string document_name = "Aurora UI");

    // Prints the window split into pages using the supplied geometry/margins.
    [[nodiscard]] Status printPages(const PrintPageSettings& settings,
                                    std::string document_name = "Aurora UI");

    // Splits the rendered window into page images using the supplied page
    // geometry/margins; used by print preview.
    [[nodiscard]] std::vector<Image> renderPrintPages(const PrintPageSettings& settings,
                                                      float scale_override = 1.0f);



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



}  // export

















