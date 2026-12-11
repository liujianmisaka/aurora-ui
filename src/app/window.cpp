// Aurora module implementation unit: defines exported entities of module aurora.
module;

#include <windows.h>
#include <objidl.h>
#include <gdiplus.h>
#include <dwmapi.h>
#include <windowsx.h>
#include <shellapi.h>
#include <uxtheme.h>
#include <imm.h>
#include <objbase.h>
#include <uiautomationcore.h>
#include <uiautomationcoreapi.h>
#include <d3d11.h>
#include <dxgi1_2.h>
#include <d2d1.h>

module aurora.ui;

import std;
import :internal;


namespace aurora {

namespace {

constexpr DWORD kDarkModeAttribute = 20;
constexpr DWORD kDarkModeAttributeLegacy = 19;
constexpr DWORD kSystemBackdropAttribute = 38;

void applySystemBackdrop(HWND hwnd, WindowBackdrop backdrop) {
    if (hwnd == nullptr || backdrop == WindowBackdrop::None) {
        return;
    }
    const int type = backdrop == WindowBackdrop::Mica ? 2 : 3;
    (void)::DwmSetWindowAttribute(hwnd, kSystemBackdropAttribute, &type, sizeof(type));
}

void applyBlurBehind(HWND hwnd, bool enabled) {
    if (hwnd == nullptr || !enabled) {
        return;
    }
    DWM_BLURBEHIND blur{};
    blur.dwFlags = DWM_BB_ENABLE;
    blur.fEnable = TRUE;
    (void)::DwmEnableBlurBehindWindow(hwnd, &blur);
}

[[nodiscard]] float scaleForDpi(int dpi) {
    return static_cast<float>(dpi) / 96.0f;
}

[[nodiscard]] int pixelSize(float dip, float scale) {
    return std::max(1, static_cast<int>(std::lround(dip * scale)));
}

[[nodiscard]] RECT windowRectForClient(Size client_dip, DWORD style, DWORD ex_style, int dpi) {
    const auto scaled = [dpi](float dip) {
        return static_cast<LONG>(std::lround(dip * static_cast<float>(dpi) / 96.0f));
    };
    RECT rect{0, 0, scaled(client_dip.width), scaled(client_dip.height)};
    if (!::AdjustWindowRectExForDpi(&rect, style, FALSE, ex_style, static_cast<UINT>(dpi))) {
        ::AdjustWindowRectEx(&rect, style, FALSE, ex_style);
    }
    return rect;
}

[[nodiscard]] Modifier currentModifiers() {
    Modifier modifiers = Modifier::None;
    if ((::GetKeyState(VK_SHIFT) & 0x8000) != 0) {
        modifiers |= Modifier::Shift;
    }
    if ((::GetKeyState(VK_CONTROL) & 0x8000) != 0) {
        modifiers |= Modifier::Control;
    }
    if ((::GetKeyState(VK_MENU) & 0x8000) != 0) {
        modifiers |= Modifier::Alt;
    }
    if ((::GetKeyState(VK_LWIN) & 0x8000) != 0 || (::GetKeyState(VK_RWIN) & 0x8000) != 0) {
        modifiers |= Modifier::Super;
    }
    if ((::GetKeyState(VK_CAPITAL) & 0x0001) != 0) {
        modifiers |= Modifier::CapsLock;
    }
    if ((::GetKeyState(VK_NUMLOCK) & 0x0001) != 0) {
        modifiers |= Modifier::NumLock;
    }
    return modifiers;
}

[[nodiscard]] Point clientPixelsToDip(LPARAM lparam, float scale) {
    return {static_cast<float>(GET_X_LPARAM(lparam)) / scale, static_cast<float>(GET_Y_LPARAM(lparam)) / scale};
}

[[nodiscard]] HCURSOR cursorForShape(CursorShape shape) {
    LPCWSTR identifier = IDC_ARROW;
    switch (shape) {
        case CursorShape::Arrow:
            identifier = IDC_ARROW;
            break;
        case CursorShape::IBeam:
            identifier = IDC_IBEAM;
            break;
        case CursorShape::Hand:
            identifier = IDC_HAND;
            break;
        case CursorShape::SizeAll:
            identifier = IDC_SIZEALL;
            break;
        case CursorShape::SizeWE:
            identifier = IDC_SIZEWE;
            break;
        case CursorShape::SizeNS:
            identifier = IDC_SIZENS;
            break;
        case CursorShape::SizeNWSE:
            identifier = IDC_SIZENWSE;
            break;
        case CursorShape::SizeNESW:
            identifier = IDC_SIZENESW;
            break;
        case CursorShape::Wait:
            identifier = IDC_WAIT;
            break;
        case CursorShape::Cross:
            identifier = IDC_CROSS;
            break;
        case CursorShape::Forbidden:
            identifier = IDC_NO;
            break;
    }
    return ::LoadCursorW(nullptr, identifier);
}

void configureGraphics(Gdiplus::Graphics& graphics) {
    graphics.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    graphics.SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAliasGridFit);
    graphics.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHighQuality);
    graphics.SetCompositingMode(Gdiplus::CompositingModeSourceOver);
    graphics.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
}

}  // namespace

struct Window::Impl {
    WindowOptions options;
    HWND hwnd = nullptr;
    bool shown = false;
    bool active = false;
    bool registered = false;
    bool modal = false;
    bool modal_running = false;
    bool force_close = false;
    float opacity = 1.0f;
    std::string title_key;
    Image overlay_image;
    float overlay_opacity = 1.0f;
    bool layout_requested = true;
    bool layout_busy = false;
    bool dirty_full = true;
    bool tracking_mouse_leave = false;
    // Last dark-title-bar value pushed to DWM; avoids redundant frame changes.
    std::optional<bool> applied_dark_title;
    DialogResult dialog_result = DialogResult::Rejected;
    int dpi = 96;
    float scale = 1.0f;
    Size client_dip{0.0f, 0.0f};
    std::unique_ptr<Widget> content;
    std::unique_ptr<Gdiplus::Bitmap> backbuffer;
    // Bound to backbuffer; must be destroyed before the bitmap.
    std::unique_ptr<Gdiplus::Graphics> backbuffer_graphics;
    int backbuffer_width = 0;
    int backbuffer_height = 0;
    Rect dirty{};
    Widget* hover_widget = nullptr;
    Widget* capture_widget = nullptr;
    Widget* focus_widget = nullptr;
    wchar_t pending_high_surrogate = 0;
    // UI Automation root provider, created lazily on WM_GETOBJECT.
    void* uia_provider = nullptr;
    // Optional DXGI presentation resources, created lazily.
    ID3D11Device* d3d_device = nullptr;
    ID3D11DeviceContext* d3d_context = nullptr;
    IDXGISwapChain1* swap_chain = nullptr;
    ID3D11Texture2D* upload_texture = nullptr;
    int swap_width = 0;
    int swap_height = 0;
    ID2D1Factory* d2d_factory = nullptr;
    ID2D1HwndRenderTarget* d2d_target = nullptr;
    int d2d_width = 0;
    int d2d_height = 0;
    std::vector<ScopedConnection> animation_connections;

    void releaseD2D() {
        if (d2d_target != nullptr) {
            d2d_target->Release();
            d2d_target = nullptr;
        }
        if (d2d_factory != nullptr) {
            d2d_factory->Release();
            d2d_factory = nullptr;
        }
        d2d_width = 0;
        d2d_height = 0;
    }

    bool presentWithD2D(Gdiplus::Bitmap* bitmap, int width, int height) {
        if (hwnd == nullptr || bitmap == nullptr || width <= 0 || height <= 0) {
            return false;
        }
        if (d2d_factory == nullptr &&
            FAILED(::D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, &d2d_factory))) {
            releaseD2D();
            return false;
        }
        if (d2d_target == nullptr) {
            const HRESULT result = d2d_factory->CreateHwndRenderTarget(
                D2D1::RenderTargetProperties(),
                D2D1::HwndRenderTargetProperties(hwnd, D2D1::SizeU(static_cast<UINT32>(width),
                                                                  static_cast<UINT32>(height))),
                &d2d_target);
            if (FAILED(result) || d2d_target == nullptr) {
                releaseD2D();
                return false;
            }
            d2d_width = width;
            d2d_height = height;
        } else if (d2d_width != width || d2d_height != height) {
            if (FAILED(d2d_target->Resize(D2D1::SizeU(static_cast<UINT32>(width),
                                                       static_cast<UINT32>(height))))) {
                releaseD2D();
                return false;
            }
            d2d_width = width;
            d2d_height = height;
        }
        Gdiplus::Rect lock_rect(0, 0, width, height);
        Gdiplus::BitmapData data{};
        if (bitmap->LockBits(&lock_rect, Gdiplus::ImageLockModeRead, PixelFormat32bppPARGB, &data) !=
            Gdiplus::Ok) {
            return false;
        }
        ID2D1Bitmap* d2d_bitmap = nullptr;
        const HRESULT create_result = d2d_target->CreateBitmap(
            D2D1::SizeU(static_cast<UINT32>(width), static_cast<UINT32>(height)), data.Scan0,
            static_cast<UINT32>(data.Stride),
            D2D1::BitmapProperties(
                D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED)),
            &d2d_bitmap);
        bitmap->UnlockBits(&data);
        if (FAILED(create_result) || d2d_bitmap == nullptr) {
            return false;
        }
        d2d_target->BeginDraw();
        d2d_target->Clear(D2D1::ColorF(0.0f, 0.0f, 0.0f, 0.0f));
        d2d_target->DrawBitmap(
            d2d_bitmap,
            D2D1::RectF(0.0f, 0.0f, static_cast<float>(width), static_cast<float>(height)));
        const HRESULT end_result = d2d_target->EndDraw();
        d2d_bitmap->Release();
        if (end_result == D2DERR_RECREATE_TARGET) {
            if (d2d_target != nullptr) {
                d2d_target->Release();
                d2d_target = nullptr;
            }
            d2d_width = 0;
            d2d_height = 0;
            return false;
        }
        return SUCCEEDED(end_result);
    }

    void releaseDxgi() {
        if (upload_texture != nullptr) {
            upload_texture->Release();
            upload_texture = nullptr;
        }
        if (swap_chain != nullptr) {
            swap_chain->Release();
            swap_chain = nullptr;
        }
        if (d3d_context != nullptr) {
            d3d_context->Release();
            d3d_context = nullptr;
        }
        if (d3d_device != nullptr) {
            d3d_device->Release();
            d3d_device = nullptr;
        }
        swap_width = 0;
        swap_height = 0;
    }

    bool presentWithDxgi(Gdiplus::Bitmap* bitmap, int width, int height) {
        if (hwnd == nullptr || bitmap == nullptr || width <= 0 || height <= 0) {
            return false;
        }
        if (d3d_device == nullptr) {
            D3D_FEATURE_LEVEL levels[] = {D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_1,
                                          D3D_FEATURE_LEVEL_10_0};
            D3D_FEATURE_LEVEL selected = D3D_FEATURE_LEVEL_11_0;
            HRESULT result = ::D3D11CreateDevice(
                nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT,
                levels, static_cast<UINT>(std::size(levels)), D3D11_SDK_VERSION, &d3d_device,
                &selected, &d3d_context);
            if (FAILED(result)) {
                result = ::D3D11CreateDevice(
                    nullptr, D3D_DRIVER_TYPE_WARP, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT,
                    levels, static_cast<UINT>(std::size(levels)), D3D11_SDK_VERSION, &d3d_device,
                    &selected, &d3d_context);
            }
            if (FAILED(result) || d3d_device == nullptr) {
                releaseDxgi();
                return false;
            }
        }
        if (swap_chain == nullptr) {
            IDXGIDevice* dxgi_device = nullptr;
            IDXGIAdapter* adapter = nullptr;
            IDXGIFactory2* factory = nullptr;
            HRESULT result = d3d_device->QueryInterface(IID_PPV_ARGS(&dxgi_device));
            if (SUCCEEDED(result) && dxgi_device != nullptr) {
                result = dxgi_device->GetAdapter(&adapter);
            }
            if (SUCCEEDED(result) && adapter != nullptr) {
                result = adapter->GetParent(IID_PPV_ARGS(&factory));
            }
            if (SUCCEEDED(result) && factory != nullptr) {
                DXGI_SWAP_CHAIN_DESC1 description{};
                description.Width = static_cast<UINT>(width);
                description.Height = static_cast<UINT>(height);
                description.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
                description.SampleDesc.Count = 1;
                description.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
                description.BufferCount = 2;
                description.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
                description.AlphaMode = DXGI_ALPHA_MODE_IGNORE;
                result = factory->CreateSwapChainForHwnd(d3d_device, hwnd, &description, nullptr,
                                                         nullptr, &swap_chain);
            }
            if (factory != nullptr) {
                factory->Release();
            }
            if (adapter != nullptr) {
                adapter->Release();
            }
            if (dxgi_device != nullptr) {
                dxgi_device->Release();
            }
            if (FAILED(result) || swap_chain == nullptr) {
                releaseDxgi();
                return false;
            }
            swap_width = width;
            swap_height = height;
        }
        if (swap_width != width || swap_height != height) {
            if (upload_texture != nullptr) {
                upload_texture->Release();
                upload_texture = nullptr;
            }
            if (FAILED(swap_chain->ResizeBuffers(0, static_cast<UINT>(width),
                                                 static_cast<UINT>(height), DXGI_FORMAT_UNKNOWN, 0))) {
                releaseDxgi();
                return false;
            }
            swap_width = width;
            swap_height = height;
        }
        if (upload_texture == nullptr) {
            D3D11_TEXTURE2D_DESC description{};
            description.Width = static_cast<UINT>(width);
            description.Height = static_cast<UINT>(height);
            description.MipLevels = 1;
            description.ArraySize = 1;
            description.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
            description.SampleDesc.Count = 1;
            description.Usage = D3D11_USAGE_STAGING;
            description.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
            if (FAILED(d3d_device->CreateTexture2D(&description, nullptr, &upload_texture))) {
                releaseDxgi();
                return false;
            }
        }
        Gdiplus::Rect lock_rect(0, 0, width, height);
        Gdiplus::BitmapData data{};
        if (bitmap->LockBits(&lock_rect, Gdiplus::ImageLockModeRead, PixelFormat32bppPARGB, &data) !=
            Gdiplus::Ok) {
            return false;
        }
        D3D11_MAPPED_SUBRESOURCE mapped{};
        const bool mapped_ok =
            SUCCEEDED(d3d_context->Map(upload_texture, 0, D3D11_MAP_WRITE, 0, &mapped));
        if (mapped_ok) {
            const auto* source = static_cast<const std::uint8_t*>(data.Scan0);
            auto* destination = static_cast<std::uint8_t*>(mapped.pData);
            const std::size_t row_bytes = static_cast<std::size_t>(width) * 4u;
            for (int row = 0; row < height; ++row) {
                std::memcpy(destination + static_cast<std::size_t>(row) * mapped.RowPitch,
                            source + static_cast<std::size_t>(row) * static_cast<std::size_t>(data.Stride),
                            row_bytes);
            }
            d3d_context->Unmap(upload_texture, 0);
        }
        bitmap->UnlockBits(&data);
        if (!mapped_ok) {
            return false;
        }
        ID3D11Texture2D* swap_buffer = nullptr;
        if (FAILED(swap_chain->GetBuffer(0, IID_PPV_ARGS(&swap_buffer))) || swap_buffer == nullptr) {
            return false;
        }
        d3d_context->CopyResource(swap_buffer, upload_texture);
        swap_buffer->Release();
        return SUCCEEDED(swap_chain->Present(1, 0));
    }
};

LRESULT CALLBACK detail::WindowPrivate::wndProc(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam) {
    if (message == WM_NCCREATE) {
        auto* create = reinterpret_cast<CREATESTRUCTW*>(lparam);
        auto* self = static_cast<Window*>(create->lpCreateParams);
        if (self == nullptr) {
            return FALSE;
        }
        ::SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        return static_cast<LRESULT>(
            self->nativeMessage(hwnd, message, static_cast<std::uintptr_t>(wparam), static_cast<std::intptr_t>(lparam)));
    }
    auto* self = reinterpret_cast<Window*>(::GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (self == nullptr) {
        return ::DefWindowProcW(hwnd, message, wparam, lparam);
    }
    return static_cast<LRESULT>(
        self->nativeMessage(hwnd, message, static_cast<std::uintptr_t>(wparam), static_cast<std::intptr_t>(lparam)));
}

Window::Window(WindowOptions options) : impl_(std::make_unique<Impl>()) {
    Application* application = Application::instance();
    if (application == nullptr) {
        throw std::runtime_error("aurora::Window requires a live aurora::Application instance");
    }
    impl_->opacity = std::clamp(options.opacity, 0.0f, 1.0f);
    impl_->options = std::move(options);

    DWORD style = WS_OVERLAPPEDWINDOW;
    DWORD ex_style = WS_EX_APPWINDOW;
    if (impl_->options.frame == WindowFrame::Borderless) {
        style = WS_POPUP;
        ex_style = WS_EX_TOOLWINDOW;
        if (impl_->options.topMost) {
            ex_style |= WS_EX_TOPMOST;
        }
    } else {
        if (!impl_->options.resizable) {
            style &= ~static_cast<DWORD>(WS_THICKFRAME | WS_MAXIMIZEBOX);
        }
        if (impl_->options.toolWindow) {
            ex_style = WS_EX_TOOLWINDOW;
        }
        if (impl_->options.topMost) {
            ex_style |= WS_EX_TOPMOST;
        }
    }

    const UINT system_dpi = ::GetDpiForSystem();
    const RECT initial_rect =
        windowRectForClient(impl_->options.size, style, ex_style, system_dpi > 0 ? static_cast<int>(system_dpi) : 96);
    const std::wstring wide_title = utf8ToWide(impl_->options.title);
    HWND hwnd = ::CreateWindowExW(ex_style, detail::kTopLevelWindowClass, wide_title.c_str(), style, CW_USEDEFAULT,
                                  CW_USEDEFAULT, initial_rect.right - initial_rect.left,
                                  initial_rect.bottom - initial_rect.top, nullptr, nullptr, ::GetModuleHandleW(nullptr),
                                  this);
    if (hwnd == nullptr) {
        throw std::runtime_error(
            std::format("aurora::Window: CreateWindowExW failed: {}", win32ErrorMessage(::GetLastError())));
    }
    impl_->hwnd = hwnd;

    const UINT window_dpi = ::GetDpiForWindow(hwnd);
    impl_->dpi = window_dpi > 0 ? static_cast<int>(window_dpi) : 96;
    impl_->scale = scaleForDpi(impl_->dpi);

    try {
        auto root = std::make_unique<Panel>();
        impl_->content = std::move(root);
        impl_->content->attachToWindow(this);
        impl_->content->setGeometry(
            {0.0f, 0.0f, impl_->options.size.width, impl_->options.size.height});

        application->registerWindow(*this);
        impl_->registered = true;

        updateClientMetrics();
        resizeWindowToClient(impl_->options.size);
        updateDarkTitleBar();
        applySystemBackdrop(impl_->hwnd, impl_->options.backdrop);
        applyBlurBehind(impl_->hwnd, impl_->options.blur_behind);
        if (impl_->options.centered) {
            centerOnScreen();
        }
        impl_->layout_requested = true;
        ensureLayout();
    } catch (...) {
        destroyNative();
        if (impl_->content) {
            impl_->content->detachFromWindow();
            impl_->content.reset();
        }
        impl_->backbuffer_graphics.reset();
        impl_->backbuffer.reset();
        throw;
    }
}

Window::~Window() {
    if (!impl_) {
        return;
    }
    destroyNative();
    impl_->releaseD2D();
    impl_->releaseDxgi();
    if (impl_->content) {
        impl_->content->detachFromWindow();
    }
    impl_->content.reset();
    impl_->backbuffer_graphics.reset();
    impl_->backbuffer.reset();
}

Widget& Window::content() {
    if (!impl_->content) {
        throw std::logic_error("aurora::Window: content widget is missing");
    }
    return *impl_->content;
}

const Widget& Window::content() const {
    if (!impl_->content) {
        throw std::logic_error("aurora::Window: content widget is missing");
    }
    return *impl_->content;
}

void Window::setContent(std::unique_ptr<Widget> new_content) {
    if (!new_content) {
        throw std::invalid_argument("aurora::Window::setContent: content must not be null");
    }
    if (new_content->parent() != nullptr) {
        throw std::invalid_argument("aurora::Window::setContent: content widget must be a root widget");
    }
    if (impl_->content) {
        // Drop all references into the old tree before it is detached and
        // destroyed, otherwise hover/focus/capture pointers would dangle.
        impl_->hover_widget = nullptr;
        impl_->focus_widget = nullptr;
        impl_->capture_widget = nullptr;
        if (impl_->hwnd != nullptr && ::GetCapture() == impl_->hwnd) {
            ::ReleaseCapture();
        }
        impl_->content->detachFromWindow();
    }
    impl_->content = std::move(new_content);
    impl_->content->attachToWindow(this);
    impl_->content->setGeometry({0.0f, 0.0f, impl_->client_dip.width, impl_->client_dip.height});
    impl_->layout_requested = true;
    impl_->dirty_full = true;
    ensureLayout();
    if (impl_->hwnd != nullptr) {
        ::InvalidateRect(impl_->hwnd, nullptr, FALSE);
    }
}

std::string Window::title() const {
    return impl_->options.title;
}

void Window::setTitle(std::string title) {
    impl_->options.title = std::move(title);
    if (impl_->hwnd != nullptr) {
        const std::wstring wide = utf8ToWide(impl_->options.title);
        ::SetWindowTextW(impl_->hwnd, wide.c_str());
    }
}

Size Window::size() const noexcept {
    return impl_->client_dip;
}

Size Window::minimumSize() const noexcept {
    return impl_->options.minimumSize;
}

void Window::setMinimumSize(Size size) {
    impl_->options.minimumSize = size;
    if (impl_->hwnd != nullptr) {
        ::SetWindowPos(impl_->hwnd, nullptr, 0, 0, 0, 0,
                       SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
    }
}

Rect Window::clientRect() const noexcept {
    return {0.0f, 0.0f, impl_->client_dip.width, impl_->client_dip.height};
}

void Window::setSize(Size size) {
    resizeWindowToClient(size);
}

void Window::centerOnScreen() {
    if (impl_->hwnd == nullptr) {
        return;
    }
    RECT window_rect{};
    if (!::GetWindowRect(impl_->hwnd, &window_rect)) {
        return;
    }
    const HMONITOR monitor = ::MonitorFromWindow(impl_->hwnd, MONITOR_DEFAULTTONEAREST);
    MONITORINFO info{};
    info.cbSize = sizeof(info);
    if (!::GetMonitorInfoW(monitor, &info)) {
        return;
    }
    const int width = window_rect.right - window_rect.left;
    const int height = window_rect.bottom - window_rect.top;
    const int x = info.rcWork.left + ((info.rcWork.right - info.rcWork.left) - width) / 2;
    const int y = info.rcWork.top + ((info.rcWork.bottom - info.rcWork.top) - height) / 2;
    ::SetWindowPos(impl_->hwnd, nullptr, x, y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
}

void Window::setPosition(Point screen_position) {
    if (impl_->hwnd == nullptr) {
        return;
    }
    ::SetWindowPos(impl_->hwnd, nullptr, static_cast<int>(std::lround(screen_position.x * impl_->scale)),
                   static_cast<int>(std::lround(screen_position.y * impl_->scale)), 0, 0,
                   SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
}

Point Window::position() const {
    if (impl_->hwnd == nullptr) {
        return {};
    }
    RECT rect{};
    if (!::GetWindowRect(impl_->hwnd, &rect)) {
        return {};
    }
    return {static_cast<float>(rect.left) / impl_->scale, static_cast<float>(rect.top) / impl_->scale};
}

Point Window::contentToScreen(Point content_point) const {
    if (impl_->hwnd == nullptr) {
        return content_point;
    }
    POINT point{static_cast<LONG>(std::lround(content_point.x * impl_->scale)),
                static_cast<LONG>(std::lround(content_point.y * impl_->scale))};
    if (!::ClientToScreen(impl_->hwnd, &point)) {
        return content_point;
    }
    return {static_cast<float>(point.x) / impl_->scale, static_cast<float>(point.y) / impl_->scale};
}

Point Window::screenToContent(Point screen_point) const {
    if (impl_->hwnd == nullptr) {
        return screen_point;
    }
    POINT point{static_cast<LONG>(std::lround(screen_point.x * impl_->scale)),
                static_cast<LONG>(std::lround(screen_point.y * impl_->scale))};
    if (!::ScreenToClient(impl_->hwnd, &point)) {
        return screen_point;
    }
    return {static_cast<float>(point.x) / impl_->scale, static_cast<float>(point.y) / impl_->scale};
}

int Window::dpi() const noexcept {
    return impl_->dpi;
}
float Window::scale() const noexcept {
    return impl_->scale;
}

void Window::setOpacity(float opacity) {
    impl_->opacity = std::clamp(opacity, 0.0f, 1.0f);
    if (impl_->hwnd == nullptr) {
        return;
    }
    LONG_PTR style = ::GetWindowLongPtrW(impl_->hwnd, GWL_EXSTYLE);
    if ((style & WS_EX_LAYERED) == 0) {
        ::SetWindowLongPtrW(impl_->hwnd, GWL_EXSTYLE, style | WS_EX_LAYERED);
    }
    const BYTE alpha = static_cast<BYTE>(std::lround(impl_->opacity * 255.0f));
    ::SetLayeredWindowAttributes(impl_->hwnd, 0, alpha, LWA_ALPHA);
}

float Window::opacity() const noexcept {
    return impl_->opacity;
}

void Window::setOverlayImage(Image image, float opacity) {
    impl_->overlay_image = std::move(image);
    impl_->overlay_opacity = std::clamp(opacity, 0.0f, 1.0f);
    update();
}

void Window::clearOverlayImage() {
    impl_->overlay_image = Image();
    impl_->overlay_opacity = 1.0f;
    update();
}

void Window::setOverlayOpacity(float opacity) {
    impl_->overlay_opacity = std::clamp(opacity, 0.0f, 1.0f);
    update();
}

float Window::overlayOpacity() const noexcept {
    return impl_->overlay_opacity;
}

std::unique_ptr<Animation> Window::fadeTo(float target, std::chrono::milliseconds duration,
                                          Easing easing) {
    auto animation = std::make_unique<Animation>(impl_->opacity, std::clamp(target, 0.0f, 1.0f),
                                                 duration, easing);
    impl_->animation_connections.emplace_back(
        animation->valueChanged.connect([this](float value) { setOpacity(value); }));
    animation->start();
    return animation;
}

const Theme& Window::theme() const {
    if (Application* application = Application::instance(); application != nullptr) {
        return application->theme();
    }
    return defaultTheme();
}

void Window::retranslate() {
    if (!impl_->title_key.empty()) {
        setTitle(tr(impl_->title_key));
    }
    if (impl_->content) {
        impl_->content->forEachPreorder([](Widget& widget) { widget.retranslate(); });
    }
}

void Window::setTitleKey(std::string key) {
    impl_->title_key = std::move(key);
    if (!impl_->title_key.empty()) {
        setTitle(tr(impl_->title_key));
    }
}

const std::string& Window::titleKey() const noexcept {
    return impl_->title_key;
}

void Window::applyTheme() {
    updateDarkTitleBar();
    applySystemBackdrop(impl_->hwnd, impl_->options.backdrop);
    applyBlurBehind(impl_->hwnd, impl_->options.blur_behind);
    if (impl_->content) {
        // Theme changes may alter font sizes / control metrics, so every
        // descendant sizeHint cache has to be invalidated, not just the root's.
        impl_->content->invalidateLayoutTree();
    }
    impl_->layout_requested = true;
    impl_->dirty_full = true;
    ensureLayout();
    if (impl_->hwnd != nullptr) {
        ::InvalidateRect(impl_->hwnd, nullptr, FALSE);
    }
}

void Window::show() {
    if (impl_->hwnd == nullptr) {
        return;
    }
    ensureLayout();
    const int command = impl_->options.startMaximized ? SW_SHOWMAXIMIZED : SW_SHOW;
    impl_->options.startMaximized = false;
    ::ShowWindow(impl_->hwnd, command);
    ::UpdateWindow(impl_->hwnd);
    if (impl_->opacity < 1.0f) {
        setOpacity(impl_->opacity);
    }
    if (impl_->options.frame == WindowFrame::Borderless) {
        ::SetForegroundWindow(impl_->hwnd);
    }
    impl_->shown = true;
}

void Window::hide() {
    if (impl_->hwnd == nullptr) {
        return;
    }
    clearHovered();
    if (impl_->capture_widget != nullptr) {
        impl_->capture_widget->cancelInteraction();
        impl_->capture_widget->setPressed(false);
        impl_->capture_widget = nullptr;
        if (::GetCapture() == impl_->hwnd) {
            ::ReleaseCapture();
        }
    }
    ::ShowWindow(impl_->hwnd, SW_HIDE);
    impl_->shown = false;
}

void Window::close() {
    if (impl_->hwnd != nullptr) {
        ::PostMessageW(impl_->hwnd, WM_CLOSE, 0, 0);
    }
}

bool Window::isVisible() const noexcept {
    return impl_->hwnd != nullptr && ::IsWindowVisible(impl_->hwnd) != FALSE;
}

bool Window::isPopupWindow() const noexcept {
    return impl_->options.frame == WindowFrame::Borderless;
}

void* Window::nativeHandle() const noexcept {
    return impl_->hwnd;
}

void Window::update() {
    impl_->dirty_full = true;
    if (impl_->hwnd != nullptr) {
        ::InvalidateRect(impl_->hwnd, nullptr, FALSE);
    }
}

void Window::update(Rect dirty) {
    if (impl_->dirty_full || impl_->hwnd == nullptr) {
        update();
        return;
    }
    impl_->dirty = impl_->dirty.united(dirty);
    RECT pixel_dirty{
        static_cast<LONG>(std::floor(dirty.x * impl_->scale)),
        static_cast<LONG>(std::floor(dirty.y * impl_->scale)),
        static_cast<LONG>(std::ceil((dirty.x + dirty.width) * impl_->scale)),
        static_cast<LONG>(std::ceil((dirty.y + dirty.height) * impl_->scale))};
    ::InvalidateRect(impl_->hwnd, &pixel_dirty, FALSE);
}

DialogResult Window::showModal(Window* owner) {
    Application* application = Application::instance();
    if (application == nullptr) {
        throw std::runtime_error("aurora::Window::showModal requires a live aurora::Application instance");
    }
    if (impl_->hwnd == nullptr) {
        throw std::runtime_error("aurora::Window::showModal: window has been destroyed");
    }
    HWND owner_hwnd = nullptr;
    if (owner != nullptr && owner != this && owner->impl_->hwnd != nullptr) {
        owner_hwnd = owner->impl_->hwnd;
    }
    if (owner_hwnd == nullptr) {
        owner_hwnd = ::GetActiveWindow();
    }
    if (owner_hwnd == nullptr) {
        for (Window* window : application->windows()) {
            if (window != this && window->isVisible()) {
                owner_hwnd = static_cast<HWND>(window->nativeHandle());
                break;
            }
        }
    }
    if (owner_hwnd == impl_->hwnd) {
        owner_hwnd = nullptr;
    }
    const bool disable_owner = owner_hwnd != nullptr && ::IsWindow(owner_hwnd) != FALSE;

    impl_->dialog_result = DialogResult::Rejected;
    impl_->force_close = false;
    impl_->modal = true;
    impl_->modal_running = true;
    if (disable_owner) {
        ::EnableWindow(owner_hwnd, FALSE);
    }
    show();
    ::SetForegroundWindow(impl_->hwnd);

    MSG message{};
    while (impl_->hwnd != nullptr && impl_->modal_running) {
        const BOOL result = ::GetMessageW(&message, nullptr, 0, 0);
        if (result == 0) {
            application->quit(static_cast<int>(message.wParam));
            break;
        }
        if (result == -1) {
            break;
        }
        if (message.hwnd == nullptr && message.message == WM_APP + 1) {
            application->processPostedTasks();
            continue;
        }
        ::TranslateMessage(&message);
        ::DispatchMessageW(&message);
    }
    impl_->modal = false;
    impl_->force_close = false;
    if (disable_owner && ::IsWindow(owner_hwnd) != FALSE) {
        ::EnableWindow(owner_hwnd, TRUE);
        ::SetActiveWindow(owner_hwnd);
        ::SetForegroundWindow(owner_hwnd);
    }
    return impl_->dialog_result;
}

void Window::accept() {
    impl_->dialog_result = DialogResult::Accepted;
    impl_->force_close = true;
    close();
}

void Window::reject() {
    impl_->dialog_result = DialogResult::Rejected;
    impl_->force_close = true;
    close();
}

void Window::setDialogResult(DialogResult result) noexcept {
    impl_->dialog_result = result;
}

DialogResult Window::dialogResult() const noexcept {
    return impl_->dialog_result;
}

bool Window::isModal() const noexcept {
    return impl_->modal;
}

void Window::closeEvent(CloseEvent& event) {
    event.accept();
}

void Window::updateClientMetrics() {
    if (impl_->hwnd == nullptr) {
        return;
    }
    RECT client_rect{};
    if (!::GetClientRect(impl_->hwnd, &client_rect)) {
        return;
    }
    const UINT window_dpi = ::GetDpiForWindow(impl_->hwnd);
    impl_->dpi = window_dpi > 0 ? static_cast<int>(window_dpi) : 96;
    impl_->scale = scaleForDpi(impl_->dpi);
    impl_->client_dip = {static_cast<float>(client_rect.right) / impl_->scale,
                         static_cast<float>(client_rect.bottom) / impl_->scale};
}

void Window::resizeWindowToClient(Size client_size) {
    if (impl_->hwnd == nullptr) {
        return;
    }
    const DWORD style = static_cast<DWORD>(::GetWindowLongPtrW(impl_->hwnd, GWL_STYLE));
    const DWORD ex_style = static_cast<DWORD>(::GetWindowLongPtrW(impl_->hwnd, GWL_EXSTYLE));
    const RECT rect = windowRectForClient(client_size, style, ex_style, impl_->dpi);
    ::SetWindowPos(impl_->hwnd, nullptr, 0, 0, rect.right - rect.left, rect.bottom - rect.top,
                   SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOOWNERZORDER);
    updateClientMetrics();
}

void Window::ensureLayout() {
    if (!impl_->content || impl_->layout_busy) {
        return;
    }
    if (!impl_->layout_requested) {
        return;
    }
    impl_->layout_busy = true;
    const Size client_size = impl_->client_dip;
    for (int iteration = 0; iteration < 8 && impl_->layout_requested; ++iteration) {
        impl_->layout_requested = false;
        impl_->content->setGeometry({0.0f, 0.0f, client_size.width, client_size.height});
        impl_->content->forEachPreorder([](Widget& widget) {
            if (widget.layout() != nullptr && widget.layout_dirty_) {
                widget.layoutEvent();
                widget.layout_dirty_ = false;
            }
        });
    }
    impl_->layout_busy = false;
}

void Window::requestLayout() {
    impl_->layout_requested = true;
    impl_->dirty_full = true;
    if (impl_->hwnd != nullptr) {
        ::InvalidateRect(impl_->hwnd, nullptr, FALSE);
    }
}

void Window::invalidateWidget(Rect content_rect) {
    if (impl_->hwnd == nullptr) {
        return;
    }
    if (impl_->dirty_full) {
        return;
    }
    impl_->dirty = impl_->dirty.united(content_rect);
    RECT pixel_dirty{
        static_cast<LONG>(std::floor(content_rect.x * impl_->scale)),
        static_cast<LONG>(std::floor(content_rect.y * impl_->scale)),
        static_cast<LONG>(std::ceil((content_rect.x + content_rect.width) * impl_->scale)),
        static_cast<LONG>(std::ceil((content_rect.y + content_rect.height) * impl_->scale))};
    ::InvalidateRect(impl_->hwnd, &pixel_dirty, FALSE);
}

void Window::paintContent(Painter& painter, Rect dirty) {
    if (!impl_->content) {
        return;
    }
    paintWidgetTree(*impl_->content, painter, dirty);
}

void Window::paintWidgetTree(Widget& widget, Painter& painter, Rect dirty) {
    if (!widget.isVisible()) {
        return;
    }
    const Rect local_dirty = dirty.translated(-widget.position());
    const Rect widget_rect = widget.rect();
    const Rect visible_dirty = local_dirty.intersected(widget_rect);
    if (visible_dirty.isEmpty()) {
        return;
    }
    painter.save();
    painter.translate(widget.position());
    // Clip to the dirty intersection as well: a partial repaint must not touch
    // pixels outside the requested region (renderInto(dirty) contract).
    painter.clipRect(visible_dirty);
    PaintEvent event(painter, visible_dirty);
    widget.paintEvent(event);
    for (Widget* child : widget.children()) {
        if (child != nullptr) {
            paintWidgetTree(*child, painter, local_dirty);
        }
    }
    widget.paintOverlayEvent(event);
    painter.restore();
}

void Window::ensureBackbuffer(int pixel_width, int pixel_height) {
    if (impl_->backbuffer && impl_->backbuffer_width == pixel_width && impl_->backbuffer_height == pixel_height) {
        return;
    }
    impl_->backbuffer_graphics.reset();
    impl_->backbuffer = std::make_unique<Gdiplus::Bitmap>(pixel_width, pixel_height, PixelFormat32bppPARGB);
    impl_->backbuffer_width = pixel_width;
    impl_->backbuffer_height = pixel_height;
    impl_->backbuffer_graphics = std::make_unique<Gdiplus::Graphics>(impl_->backbuffer.get());
}

void Window::paintNative(void* native_dc) {
    HDC dc = static_cast<HDC>(native_dc);
    if (!impl_->content || dc == nullptr) {
        return;
    }
    ensureLayout();
    const Size client_size = impl_->client_dip;
    if (client_size.isEmpty()) {
        return;
    }
    const int pixel_width = pixelSize(client_size.width, impl_->scale);
    const int pixel_height = pixelSize(client_size.height, impl_->scale);
    ensureBackbuffer(pixel_width, pixel_height);
    if (!impl_->backbuffer || !impl_->backbuffer_graphics ||
        impl_->backbuffer->GetLastStatus() != Gdiplus::Ok) {
        return;
    }

    const Rect full{0.0f, 0.0f, client_size.width, client_size.height};
    Rect dirty = impl_->dirty_full ? full : impl_->dirty.intersected(full);
    if (dirty.isEmpty()) {
        // A WM_PAINT without a recorded dirty region must still be correct.
        dirty = full;
    }
    impl_->dirty_full = false;
    impl_->dirty = {};
    paintScene(static_cast<void*>(impl_->backbuffer_graphics.get()), impl_->scale, dirty);

    if (impl_->options.d2d_present &&
        impl_->presentWithD2D(impl_->backbuffer.get(), pixel_width, pixel_height)) {
        return;
    }
    if (impl_->options.dxgi_present &&
        impl_->presentWithDxgi(impl_->backbuffer.get(), pixel_width, pixel_height)) {
        return;
    }

    // Blit only the dirty rectangle instead of the whole backbuffer. This is
    // the common case for animations (progress bars, sliders, caret blinking).
    const auto clamp_pixel = [](float value, int maximum) {
        return std::clamp(static_cast<int>(std::floor(value)), 0, maximum);
    };
    const auto clamp_pixel_ceil = [](float value, int maximum) {
        return std::clamp(static_cast<int>(std::ceil(value)), 0, maximum);
    };
    const int left = clamp_pixel(dirty.x * impl_->scale, pixel_width);
    const int top = clamp_pixel(dirty.y * impl_->scale, pixel_height);
    const int right = clamp_pixel_ceil((dirty.x + dirty.width) * impl_->scale, pixel_width);
    const int bottom = clamp_pixel_ceil((dirty.y + dirty.height) * impl_->scale, pixel_height);
    if (right <= left || bottom <= top) {
        return;
    }
    Gdiplus::Graphics screen(dc);
    screen.SetInterpolationMode(Gdiplus::InterpolationModeNearestNeighbor);
    screen.SetCompositingMode(Gdiplus::CompositingModeSourceCopy);
    screen.DrawImage(impl_->backbuffer.get(), Gdiplus::Rect(left, top, right - left, bottom - top), left, top,
                     right - left, bottom - top, Gdiplus::UnitPixel);
}

Image Window::renderToImage(float scale_override) {
    if (!impl_->content) {
        return {};
    }
    ensureLayout();
    const Size client_size = impl_->client_dip;
    if (client_size.isEmpty()) {
        return {};
    }
    const float render_scale = scale_override > 0.0f ? scale_override : impl_->scale;
    const int pixel_width = pixelSize(client_size.width, render_scale);
    const int pixel_height = pixelSize(client_size.height, render_scale);

    Image image = Image::create(pixel_width, pixel_height);
    if (image.isNull()) {
        return {};
    }
    auto* bitmap = static_cast<Gdiplus::Bitmap*>(image.nativeBitmapHandle());
    if (bitmap == nullptr || bitmap->GetLastStatus() != Gdiplus::Ok) {
        return {};
    }
    Gdiplus::Graphics graphics(bitmap);
    paintScene(static_cast<void*>(&graphics), render_scale,
               {0.0f, 0.0f, client_size.width, client_size.height});
    return image;
}

void Window::updateImeWindows() {
    Widget* focused = impl_->focus_widget;
    if (focused == nullptr || impl_->hwnd == nullptr || !focused->wantsImeInput()) {
        return;
    }
    HIMC context = ::ImmGetContext(impl_->hwnd);
    if (context == nullptr) {
        return;
    }
    const Rect caret = focused->caretRect();
    const float current_scale = scale();
    POINT client_point{static_cast<LONG>(std::lround(caret.x * current_scale)),
                       static_cast<LONG>(std::lround((caret.y + caret.height) * current_scale))};
    COMPOSITIONFORM composition{};
    composition.dwStyle = CFS_POINT;
    composition.ptCurrentPos = client_point;
    ::ImmSetCompositionWindow(context, &composition);

    POINT screen_point = client_point;
    ::ClientToScreen(impl_->hwnd, &screen_point);
    CANDIDATEFORM candidate{};
    candidate.dwIndex = 0;
    candidate.dwStyle = CFS_CANDIDATEPOS;
    candidate.ptCurrentPos = screen_point;
    ::ImmSetCandidateWindow(context, &candidate);
    ::ImmReleaseContext(impl_->hwnd, context);
}

namespace {

void paintD2DWidgetTree(Widget& widget, D2DRenderer& renderer, float scale) {
    if (!widget.isVisible()) {
        return;
    }
    const Rect bounds = widget.mapToWindow(widget.rect());
    const Rect pixel_bounds{bounds.x * scale, bounds.y * scale, bounds.width * scale,
                            bounds.height * scale};
    widget.paintD2D(renderer, pixel_bounds);
    for (Widget* child : widget.children()) {
        paintD2DWidgetTree(*child, renderer, scale);
    }
}

}  // namespace

void Window::paintScene(void* native_graphics, float render_scale, Rect dirty) {
    if (native_graphics == nullptr || !impl_->content) {
        return;
    }
    auto& graphics = *static_cast<Gdiplus::Graphics*>(native_graphics);
    graphics.ResetTransform();
    graphics.ResetClip();
    configureGraphics(graphics);
    graphics.ScaleTransform(render_scale, render_scale);
    const Size client_size = impl_->client_dip;
    const int target_width = static_cast<int>(std::lround(client_size.width * render_scale));
    const int target_height = static_cast<int>(std::lround(client_size.height * render_scale));
    const Rect full{0.0f, 0.0f, client_size.width, client_size.height};
    const Rect target = dirty.isEmpty() ? full : dirty.intersected(full);
    if (target.isEmpty()) {
        return;
    }
    Painter painter(static_cast<void*>(&graphics), render_scale, impl_->options.direct2d_text,
                    target_width, target_height, target);
    painter.clipRect({0.0f, 0.0f, client_size.width, client_size.height});
    painter.fillRect(target, theme().palette.window);
    paintContent(painter, target);
    if (impl_->options.d2d_widgets) {
        D2DRenderer renderer;
        if (renderer.beginOffscreen({static_cast<float>(target_width),
                                     static_cast<float>(target_height)})) {
            renderer.clear(Color{0, 0, 0, 0});
            paintD2DWidgetTree(*impl_->content, renderer, render_scale);
            renderer.end();
            const Image layer = renderer.toImage();
            if (!layer.isNull()) {
                painter.drawImage({0.0f, 0.0f, client_size.width, client_size.height}, layer,
                                  true);
            }
        }
    }
    if (!impl_->overlay_image.isNull() && impl_->overlay_opacity > 0.0f) {
        painter.drawImage({0.0f, 0.0f, client_size.width, client_size.height},
                          impl_->overlay_image, impl_->overlay_opacity, true);
    }
}

Status Window::renderInto(Image& target, float scale_override) {
    return renderIntoRegion(target, Rect{0.0f, 0.0f, 0.0f, 0.0f}, scale_override);
}

Status Window::renderInto(Image& target, Rect dirty, float scale_override) {
    return renderIntoRegion(target, dirty, scale_override);
}

Status Window::renderIntoRegion(Image& target, Rect dirty, float scale_override) {
    if (!impl_->content) {
        return std::unexpected(Error::make(ErrorCode::InvalidArgument, "window has no content"));
    }
    if (target.isNull()) {
        return std::unexpected(Error::make(ErrorCode::InvalidArgument, "target image is empty"));
    }
    auto* bitmap = static_cast<Gdiplus::Bitmap*>(target.nativeBitmapHandle());
    if (bitmap == nullptr) {
        return std::unexpected(Error::make(ErrorCode::InvalidArgument, "target image is empty"));
    }
    ensureLayout();
    const Size client_size = impl_->client_dip;
    if (client_size.isEmpty()) {
        return std::unexpected(Error::make(ErrorCode::InvalidArgument, "window has no client area"));
    }
    const float render_scale = scale_override > 0.0f ? scale_override : impl_->scale;
    const int expected_width = pixelSize(client_size.width, render_scale);
    const int expected_height = pixelSize(client_size.height, render_scale);
    if (static_cast<int>(bitmap->GetWidth()) != expected_width ||
        static_cast<int>(bitmap->GetHeight()) != expected_height) {
        return std::unexpected(Error::make(
            ErrorCode::InvalidArgument,
            std::format("target image must be {}x{} pixels for scale {:.2f}", expected_width,
                        expected_height, render_scale)));
    }
    Gdiplus::Graphics graphics(bitmap);
    paintScene(static_cast<void*>(&graphics), render_scale, dirty);
    return {};
}

Status Window::saveScreenshot(const std::filesystem::path& file, float scale_override) {
    Image image = renderToImage(scale_override);
    if (image.isNull()) {
        return std::unexpected(Error::make(ErrorCode::InvalidArgument, "cannot render window to image"));
    }
    return image.savePng(file);
}

void Window::saveState(Settings& settings, std::string_view key) const {
    const Point window_position = position();
    const Size window_size = size();
    const std::string prefix(key);
    settings.setIntValue(prefix + ".x", static_cast<int>(std::lround(window_position.x)));
    settings.setIntValue(prefix + ".y", static_cast<int>(std::lround(window_position.y)));
    settings.setIntValue(prefix + ".width", static_cast<int>(std::lround(window_size.width)));
    settings.setIntValue(prefix + ".height", static_cast<int>(std::lround(window_size.height)));
}

bool Window::restoreState(Settings& settings, std::string_view key) {
    const std::string prefix(key);
    const int width = settings.intValue(prefix + ".width");
    const int height = settings.intValue(prefix + ".height");
    if (width <= 0 || height <= 0) {
        return false;
    }
    setSize(Size{static_cast<float>(width), static_cast<float>(height)});
    const int x = settings.intValue(prefix + ".x");
    const int y = settings.intValue(prefix + ".y");
    setPosition(Point{static_cast<float>(x), static_cast<float>(y)});
    return true;
}

void Window::dispatchMouseMove(Point position, Modifier modifiers) {
    mouseMove(position, modifiers);
}

void Window::dispatchMousePress(Point position, MouseButton button, Modifier modifiers) {
    mousePress(position, button, modifiers, 1);
}

void Window::dispatchMouseRelease(Point position, MouseButton button, Modifier modifiers) {
    mouseRelease(position, button, modifiers);
}

void Window::dispatchMouseDoubleClick(Point position, MouseButton button, Modifier modifiers) {
    mouseDoubleClick(position, button, modifiers);
}

void Window::dispatchWheel(Point position, float delta_y, Modifier modifiers) {
    wheel(position, 0.0f, delta_y, modifiers);
}

void Window::dispatchKeyPress(Key key, Modifier modifiers) {
    keyPress(key, modifiers, false);
}

void Window::dispatchKeyRelease(Key key, Modifier modifiers) {
    keyRelease(key, modifiers);
}

void Window::dispatchTextInput(std::string_view utf8_text) {
    textInput(utf8_text);
}

void Window::dispatchComposition(std::string_view utf8_text, int cursor) {
    compositionChanged(utf8_text, cursor);
}

Widget* Window::widgetAt(Point position) {
    ensureLayout();
    if (!impl_->content) {
        return nullptr;
    }
    return impl_->content->hitTest(position);
}

Widget* Window::focusWidget() const noexcept {
    return impl_->focus_widget;
}

void Window::updateHovered(Point position) {
    if (!impl_->content) {
        return;
    }
    updateHovered(position, impl_->content->hitTest(position));
}

void Window::updateHovered(Point position, Widget* hovered) {
    if (!impl_->content) {
        return;
    }
    if (hovered == impl_->hover_widget) {
        return;
    }
    if (impl_->hover_widget != nullptr) {
        Widget* previous = impl_->hover_widget;
        impl_->hover_widget = nullptr;
        previous->hovered_ = false;
        previous->update();
        MouseEvent event(MouseEvent::Type::MouseLeave, position - previous->boundsInWindow().position(), position,
                         MouseButton::None, Modifier::None);
        previous->mouseLeaveEvent(event);
    }
    if (hovered != nullptr) {
        impl_->hover_widget = hovered;
        hovered->hovered_ = true;
        hovered->update();
        MouseEvent event(MouseEvent::Type::MouseEnter, position - hovered->boundsInWindow().position(), position,
                         MouseButton::None, Modifier::None);
        hovered->mouseEnterEvent(event);
    }
}

void Window::clearHovered() {
    if (!impl_->content) {
        return;
    }
    updateHovered(Point{-100000.0f, -100000.0f});
}

void Window::focusWidget(Widget* widget) {
    if (widget == impl_->focus_widget) {
        return;
    }
    if (widget != nullptr && (!widget->isVisible() || !widget->isEnabled() || widget->window_ != this)) {
        return;
    }
    if (impl_->focus_widget != nullptr) {
        Widget* previous = impl_->focus_widget;
        impl_->focus_widget = nullptr;
        previous->has_focus_ = false;
        previous->update();
        FocusEvent event(Event::Type::FocusOut);
        previous->focusOutEvent(event);
    }
    if (widget != nullptr) {
        impl_->focus_widget = widget;
        widget->has_focus_ = true;
        widget->update();
        FocusEvent event(Event::Type::FocusIn);
        widget->focusInEvent(event);
        if (impl_->uia_provider != nullptr) {
            detail::notifyUiaFocusChanged(impl_->uia_provider, widget);
        }
    }
}

void Window::clearFocusWidget() {
    focusWidget(nullptr);
}

void Window::widgetHidden(Widget& widget) {
    if (impl_->hover_widget != nullptr &&
        (&widget == impl_->hover_widget || widget.isAncestorOf(*impl_->hover_widget))) {
        clearHovered();
    }
    if (impl_->focus_widget != nullptr &&
        (&widget == impl_->focus_widget || widget.isAncestorOf(*impl_->focus_widget))) {
        clearFocusWidget();
    }
    if (impl_->capture_widget != nullptr &&
        (&widget == impl_->capture_widget || widget.isAncestorOf(*impl_->capture_widget))) {
        impl_->capture_widget->cancelInteraction();
        impl_->capture_widget->setPressed(false);
        impl_->capture_widget = nullptr;
        if (impl_->hwnd != nullptr && ::GetCapture() == impl_->hwnd) {
            ::ReleaseCapture();
        }
    }
}

void Window::widgetDisabled(Widget& widget) {
    widgetHidden(widget);
}

void Window::widgetBeingDestroyed(Widget& widget) {
    detail::invalidateWidgetUiaProvider(this, &widget);
    const auto refers_to_widget = [&widget](const Widget* candidate) {
        return candidate != nullptr && (candidate == &widget || widget.isAncestorOf(*candidate));
    };
    if (refers_to_widget(impl_->hover_widget)) {
        impl_->hover_widget = nullptr;
    }
    if (refers_to_widget(impl_->capture_widget)) {
        impl_->capture_widget = nullptr;
        if (impl_->hwnd != nullptr && ::GetCapture() == impl_->hwnd) {
            ::ReleaseCapture();
        }
    }
    if (refers_to_widget(impl_->focus_widget)) {
        impl_->focus_widget = nullptr;
    }
}

void Window::requestFocusTraversal(bool backwards) {
    if (!impl_->content) {
        return;
    }
    std::vector<Widget*> chain;
    impl_->content->forEachPreorder([&chain](Widget& widget) {
        if (hasFocusPolicy(widget.focusPolicy(), FocusPolicy::Tab) && widget.isVisible() && widget.isEnabled()) {
            chain.push_back(&widget);
        }
    });
    if (chain.empty()) {
        return;
    }
    int index = -1;
    if (const auto iterator = std::ranges::find(chain, impl_->focus_widget); iterator != chain.end()) {
        index = static_cast<int>(std::distance(chain.begin(), iterator));
    }
    int next = 0;
    if (backwards) {
        next = index <= 0 ? static_cast<int>(chain.size()) - 1 : index - 1;
    } else {
        next = (index + 1) % static_cast<int>(chain.size());
    }
    chain[static_cast<std::size_t>(next)]->setFocus();
}

void Window::mouseMove(Point position, Modifier modifiers) {
    ensureLayout();
    if (!impl_->content) {
        return;
    }
    Widget* target = impl_->capture_widget;
    if (target == nullptr) {
        Widget* hit = impl_->content->hitTest(position);
        if (hit == impl_->hover_widget) {
            // No hover transition: the hit-test result cannot be invalidated by
            // mouse enter/leave handlers, so reuse it.
            target = hit;
        } else {
            updateHovered(position, hit);
            // Enter/leave handlers may mutate the tree; hit-test again before
            // dispatching the move event.
            target = impl_->content != nullptr ? impl_->content->hitTest(position) : nullptr;
        }
    }
    if (target == nullptr) {
        return;
    }
    MouseEvent event(MouseEvent::Type::MouseMove, position - target->boundsInWindow().position(), position,
                     MouseButton::None, modifiers);
    for (Widget* widget = target; widget != nullptr; widget = widget->parent_) {
        event.setPosition(position - widget->boundsInWindow().position());
        event.setTarget(target);
        widget->mouseMoveEvent(event);
        if (event.isAccepted()) {
            break;
        }
    }
}

void Window::mousePress(Point position, MouseButton button, Modifier modifiers, int click_count) {
    ensureLayout();
    if (!impl_->content) {
        return;
    }
    Widget* target = impl_->content->hitTest(position);
    if (target == nullptr) {
        target = impl_->content.get();
    }
    impl_->capture_widget = target;
    if (impl_->hwnd != nullptr) {
        ::SetCapture(impl_->hwnd);
        ::SetFocus(impl_->hwnd);
    }
    MouseEvent event(MouseEvent::Type::MousePress, position - target->boundsInWindow().position(), position, button,
                     modifiers, click_count);
    for (Widget* widget = target; widget != nullptr; widget = widget->parent_) {
        event.setPosition(position - widget->boundsInWindow().position());
        event.setTarget(target);
        widget->mousePressEvent(event);
        if (event.isAccepted()) {
            break;
        }
    }
    // Re-hit-test after dispatch: handlers may have added/removed widgets.
    updateHovered(position);
}

void Window::mouseRelease(Point position, MouseButton button, Modifier modifiers) {
    ensureLayout();
    if (!impl_->content) {
        return;
    }
    Widget* target = impl_->capture_widget;
    if (target == nullptr) {
        target = impl_->content->hitTest(position);
    }
    impl_->capture_widget = nullptr;
    if (target != nullptr) {
        MouseEvent event(MouseEvent::Type::MouseRelease, position - target->boundsInWindow().position(), position,
                         button, modifiers);
        for (Widget* widget = target; widget != nullptr; widget = widget->parent_) {
            event.setPosition(position - widget->boundsInWindow().position());
            event.setTarget(target);
            widget->mouseReleaseEvent(event);
            if (event.isAccepted()) {
                break;
            }
        }
    }
    if (impl_->hwnd != nullptr && ::GetCapture() == impl_->hwnd) {
        ::ReleaseCapture();
    }
    updateHovered(position);
}

void Window::mouseDoubleClick(Point position, MouseButton button, Modifier modifiers) {
    ensureLayout();
    if (!impl_->content) {
        return;
    }
    Widget* target = impl_->content->hitTest(position);
    if (target == nullptr) {
        target = impl_->content.get();
    }
    impl_->capture_widget = target;
    MouseEvent event(MouseEvent::Type::MouseDoubleClick, position - target->boundsInWindow().position(), position,
                     button, modifiers, 2);
    for (Widget* widget = target; widget != nullptr; widget = widget->parent_) {
        event.setPosition(position - widget->boundsInWindow().position());
        event.setTarget(target);
        widget->mouseDoubleClickEvent(event);
        if (event.isAccepted()) {
            break;
        }
    }
}

void Window::wheel(Point position, float delta_x, float delta_y, Modifier modifiers) {
    ensureLayout();
    if (!impl_->content) {
        return;
    }
    Widget* target = impl_->content->hitTest(position);
    if (target == nullptr) {
        return;
    }
    WheelEvent event(position - target->boundsInWindow().position(), position, delta_x, delta_y, modifiers);
    for (Widget* widget = target; widget != nullptr; widget = widget->parent_) {
        event.setPosition(position - widget->boundsInWindow().position());
        event.setTarget(target);
        widget->wheelEvent(event);
        if (event.isAccepted()) {
            break;
        }
    }
}

void Window::keyPress(Key key, Modifier modifiers, bool auto_repeat) {
    ensureLayout();
    Widget* focus = impl_->focus_widget;
    bool handled = false;
    if (focus != nullptr) {
        KeyEvent event(Event::Type::KeyPress, key, modifiers, auto_repeat);
        for (Widget* widget = focus; widget != nullptr; widget = widget->parent_) {
            event.setTarget(focus);
            widget->keyPressEvent(event);
            if (event.isAccepted()) {
                handled = true;
                break;
            }
        }
    }
    if (handled) {
        return;
    }
    keyPressed.emit(key, modifiers);
    if (key == Key::Tab) {
        requestFocusTraversal(hasModifier(modifiers, Modifier::Shift));
        return;
    }
    if (key == Key::Escape && impl_->modal) {
        reject();
    }
}

void Window::keyRelease(Key key, Modifier modifiers) {
    Widget* focus = impl_->focus_widget;
    if (focus == nullptr) {
        return;
    }
    KeyEvent event(Event::Type::KeyRelease, key, modifiers, false);
    for (Widget* widget = focus; widget != nullptr; widget = widget->parent_) {
        event.setTarget(focus);
        widget->keyReleaseEvent(event);
        if (event.isAccepted()) {
            break;
        }
    }
}

void Window::textInput(std::string_view utf8_text) {
    if (utf8_text.empty()) {
        return;
    }
    Widget* focus = impl_->focus_widget;
    if (focus == nullptr) {
        return;
    }
    TextInputEvent event{std::string(utf8_text)};
    for (Widget* widget = focus; widget != nullptr; widget = widget->parent_) {
        event.setTarget(focus);
        widget->textInputEvent(event);
        if (event.isAccepted()) {
            break;
        }
    }
}

void Window::compositionChanged(std::string_view utf8_text, int cursor) {
    Widget* focus = impl_->focus_widget;
    if (focus == nullptr) {
        return;
    }
    CompositionEvent event{std::string(utf8_text), cursor};
    for (Widget* widget = focus; widget != nullptr; widget = widget->parent_) {
        event.setTarget(focus);
        widget->compositionEvent(event);
        if (event.isAccepted()) {
            break;
        }
    }
    updateImeWindows();
}

void Window::setWindowActive(bool active) {
    impl_->active = active;
}

bool Window::isActiveWindow() const noexcept {
    return impl_->active;
}

void Window::updateDarkTitleBar() {
    if (impl_->hwnd == nullptr) {
        return;
    }
    const BOOL dark = (impl_->options.darkTitleBar && theme().isDark()) ? TRUE : FALSE;
    if (impl_->applied_dark_title.has_value() && *impl_->applied_dark_title == (dark != FALSE)) {
        return;  // Avoid a DWM call + SetWindowPos(FRAMECHANGED) per theme switch.
    }
    if (FAILED(::DwmSetWindowAttribute(impl_->hwnd, kDarkModeAttribute, &dark, sizeof(dark)))) {
        ::DwmSetWindowAttribute(impl_->hwnd, kDarkModeAttributeLegacy, &dark, sizeof(dark));
    }
    impl_->applied_dark_title = dark != FALSE;
    ::SetWindowPos(impl_->hwnd, nullptr, 0, 0, 0, 0,
                   SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
}

void Window::destroyNative() {
    if (impl_->hwnd != nullptr) {
        impl_->modal_running = false;
        ::DestroyWindow(impl_->hwnd);
        impl_->hwnd = nullptr;
    }
}

std::intptr_t Window::nativeMessage(void* native_window, unsigned int message, std::uintptr_t wparam, std::intptr_t lparam) {
    HWND hwnd = impl_->hwnd;
    switch (message) {
        case WM_NCCREATE: {
            impl_->hwnd = static_cast<HWND>(native_window);
            return TRUE;
        }
        case WM_CREATE:
            return 0;
        case WM_GETOBJECT:
            if (static_cast<LONG>(lparam) == UiaRootObjectId) {
                if (impl_->uia_provider == nullptr) {
                    impl_->uia_provider = detail::createWindowUiaProvider(*this);
                }
                return detail::returnWindowUiaProvider(static_cast<void*>(impl_->hwnd),
                                                       static_cast<unsigned int>(wparam), lparam,
                                                       impl_->uia_provider);
            }
            break;
        case WM_DESTROY: {
            if (impl_->uia_provider != nullptr) {
                detail::disconnectWindowUiaProvider(impl_->uia_provider);
                impl_->uia_provider = nullptr;
            }
            if (impl_->registered) {
                if (Application* application = Application::instance(); application != nullptr) {
                    application->unregisterWindow(*this);
                }
                impl_->registered = false;
            }
            impl_->modal_running = false;
            impl_->hover_widget = nullptr;
            impl_->capture_widget = nullptr;
            impl_->focus_widget = nullptr;
            impl_->backbuffer_graphics.reset();
            impl_->backbuffer.reset();
            impl_->releaseD2D();
    impl_->releaseDxgi();
            impl_->backbuffer_width = 0;
            impl_->backbuffer_height = 0;
            impl_->dirty_full = true;
            closed.emit();
            return 0;
        }
        case WM_NCDESTROY: {
            const LRESULT result = ::DefWindowProcW(hwnd, message, wparam, lparam);
            impl_->hwnd = nullptr;
            impl_->shown = false;
            return result;
        }
        case WM_PAINT: {
            PAINTSTRUCT paint{};
            HDC dc = ::BeginPaint(hwnd, &paint);
            // The system can invalidate regions independently of Widget::update()
            // (occlusion, restore). It must be merged into the tracked dirty
            // region or the blit below would leave stale pixels in the
            // already-cleared area.
            if (!impl_->dirty_full && paint.rcPaint.right > paint.rcPaint.left &&
                paint.rcPaint.bottom > paint.rcPaint.top) {
                const Rect system_dirty{
                    static_cast<float>(paint.rcPaint.left) / impl_->scale,
                    static_cast<float>(paint.rcPaint.top) / impl_->scale,
                    static_cast<float>(paint.rcPaint.right - paint.rcPaint.left) / impl_->scale,
                    static_cast<float>(paint.rcPaint.bottom - paint.rcPaint.top) / impl_->scale};
                impl_->dirty = impl_->dirty.united(system_dirty);
            }
            paintNative(dc);
            ::EndPaint(hwnd, &paint);
            return 0;
        }
        case WM_ERASEBKGND:
            return 1;
        case WM_SIZE: {
            updateClientMetrics();
            impl_->layout_requested = true;
            impl_->dirty_full = true;
            ensureLayout();
            ::InvalidateRect(hwnd, nullptr, FALSE);
            if (impl_->content) {
                resized.emit(impl_->client_dip);
            }
            return 0;
        }
        case WM_DPICHANGED: {
            const UINT new_dpi = HIWORD(wparam);
            if (new_dpi > 0) {
                impl_->dpi = static_cast<int>(new_dpi);
                impl_->scale = scaleForDpi(impl_->dpi);
            }
            auto* suggested = reinterpret_cast<RECT*>(lparam);
            if (suggested != nullptr) {
                ::SetWindowPos(hwnd, nullptr, suggested->left, suggested->top, suggested->right - suggested->left,
                               suggested->bottom - suggested->top, SWP_NOZORDER | SWP_NOACTIVATE);
            }
            updateClientMetrics();
            impl_->layout_requested = true;
            impl_->dirty_full = true;
            ::InvalidateRect(hwnd, nullptr, FALSE);
            updateDarkTitleBar();
            return 0;
        }
        case WM_GETMINMAXINFO: {
            if (impl_->options.frame == WindowFrame::Borderless) {
                break;
            }
            auto* info = reinterpret_cast<MINMAXINFO*>(lparam);
            if (info != nullptr) {
                const DWORD style = static_cast<DWORD>(::GetWindowLongPtrW(hwnd, GWL_STYLE));
                const DWORD ex_style = static_cast<DWORD>(::GetWindowLongPtrW(hwnd, GWL_EXSTYLE));
                const RECT rect = windowRectForClient(impl_->options.minimumSize, style, ex_style, impl_->dpi);
                info->ptMinTrackSize.x = std::max<LONG>(info->ptMinTrackSize.x, rect.right - rect.left);
                info->ptMinTrackSize.y = std::max<LONG>(info->ptMinTrackSize.y, rect.bottom - rect.top);
            }
            return 0;
        }
        case WM_MOUSEMOVE: {
            const Point position = clientPixelsToDip(lparam, impl_->scale);
            mouseMove(position, currentModifiers());
            if (!impl_->tracking_mouse_leave) {
                TRACKMOUSEEVENT track{};
                track.cbSize = sizeof(track);
                track.dwFlags = TME_LEAVE;
                track.hwndTrack = hwnd;
                ::TrackMouseEvent(&track);
                impl_->tracking_mouse_leave = true;
            }
            return 0;
        }
        case WM_MOUSELEAVE: {
            impl_->tracking_mouse_leave = false;
            clearHovered();
            return 0;
        }
        case WM_LBUTTONDOWN:
        case WM_RBUTTONDOWN:
        case WM_MBUTTONDOWN:
        case WM_XBUTTONDOWN: {
            const MouseButton button = message == WM_LBUTTONDOWN   ? MouseButton::Left
                                       : message == WM_RBUTTONDOWN ? MouseButton::Right
                                       : message == WM_MBUTTONDOWN ? MouseButton::Middle
                                                                    : MouseButton::X1;
            mousePress(clientPixelsToDip(lparam, impl_->scale), button, currentModifiers(), 1);
            return 0;
        }
        case WM_LBUTTONUP:
        case WM_RBUTTONUP:
        case WM_MBUTTONUP:
        case WM_XBUTTONUP: {
            const MouseButton button = message == WM_LBUTTONUP   ? MouseButton::Left
                                       : message == WM_RBUTTONUP ? MouseButton::Right
                                       : message == WM_MBUTTONUP ? MouseButton::Middle
                                                                  : MouseButton::X1;
            mouseRelease(clientPixelsToDip(lparam, impl_->scale), button, currentModifiers());
            return 0;
        }
        case WM_LBUTTONDBLCLK:
        case WM_RBUTTONDBLCLK:
        case WM_MBUTTONDBLCLK: {
            const MouseButton button = message == WM_LBUTTONDBLCLK   ? MouseButton::Left
                                       : message == WM_RBUTTONDBLCLK ? MouseButton::Right
                                                                      : MouseButton::Middle;
            mouseDoubleClick(clientPixelsToDip(lparam, impl_->scale), button, currentModifiers());
            return 0;
        }
        case WM_MOUSEWHEEL:
        case WM_MOUSEHWHEEL: {
            POINT point{GET_X_LPARAM(lparam), GET_Y_LPARAM(lparam)};
            ::ScreenToClient(hwnd, &point);
            const float delta = static_cast<float>(GET_WHEEL_DELTA_WPARAM(wparam)) / static_cast<float>(WHEEL_DELTA);
            const Point position{static_cast<float>(point.x) / impl_->scale, static_cast<float>(point.y) / impl_->scale};
            if (message == WM_MOUSEWHEEL) {
                wheel(position, 0.0f, delta, currentModifiers());
            } else {
                wheel(position, delta, 0.0f, currentModifiers());
            }
            return 0;
        }
        case WM_KEYDOWN: {
            const Key key = detail::keyFromVirtualKey(wparam);
            const bool auto_repeat = (lparam & (1LL << 30)) != 0;
            keyPress(key, currentModifiers(), auto_repeat);
            return 0;
        }
        case WM_SYSKEYDOWN: {
            // Let DefWindowProc handle system keys (Alt+F4 => SC_CLOSE,
            // Alt+Space => system menu) after app-level dispatch.
            const Key key = detail::keyFromVirtualKey(wparam);
            const bool auto_repeat = (lparam & (1LL << 30)) != 0;
            keyPress(key, currentModifiers(), auto_repeat);
            return ::DefWindowProcW(hwnd, message, wparam, lparam);
        }
        case WM_KEYUP: {
            keyRelease(detail::keyFromVirtualKey(wparam), currentModifiers());
            return 0;
        }
        case WM_SYSKEYUP: {
            keyRelease(detail::keyFromVirtualKey(wparam), currentModifiers());
            return ::DefWindowProcW(hwnd, message, wparam, lparam);
        }
        case WM_SYSCHAR:
            // Alt+key combinations must not be inserted as text.
            return 0;
        case WM_IME_STARTCOMPOSITION:
            compositionChanged({}, 0);
            return 0;
        case WM_IME_COMPOSITION: {
            HIMC input_context = ::ImmGetContext(hwnd);
            if (input_context != nullptr) {
                const auto composition_string = [&](DWORD kind) {
                    const LONG bytes = ::ImmGetCompositionStringW(input_context, kind, nullptr, 0);
                    if (bytes <= 0) {
                        return std::wstring();
                    }
                    std::wstring text(static_cast<std::size_t>(bytes) / sizeof(wchar_t), L'\0');
                    ::ImmGetCompositionStringW(input_context, kind, text.data(), bytes);
                    return text;
                };
                if ((lparam & GCS_RESULTSTR) != 0) {
                    const std::wstring result = composition_string(GCS_RESULTSTR);
                    compositionChanged({}, 0);
                    textInput(wideToUtf8(result));
                } else if ((lparam & GCS_COMPSTR) != 0) {
                    const std::wstring composing = composition_string(GCS_COMPSTR);
                    const LONG cursor = ::ImmGetCompositionStringW(input_context, GCS_CURSORPOS, nullptr, 0);
                    compositionChanged(wideToUtf8(composing), static_cast<int>(std::max<LONG>(cursor, 0)));
                }
                ::ImmReleaseContext(hwnd, input_context);
            }
            return 0;
        }
        case WM_IME_ENDCOMPOSITION:
            compositionChanged({}, 0);
            return 0;
        case WM_CHAR: {
            const wchar_t character = static_cast<wchar_t>(wparam);
            // Filter C0 control characters. TranslateMessage turns Ctrl+A,
            // Ctrl+C, Ctrl+V, ... into WM_CHAR with control codes; those must
            // be handled by keyPressEvent, never inserted into an editor.
            if (character < 0x20 || character == 0x7F) {
                return 0;
            }
            std::wstring wide;
            if (character >= 0xD800 && character <= 0xDBFF) {
                impl_->pending_high_surrogate = character;
                return 0;
            }
            if (character >= 0xDC00 && character <= 0xDFFF) {
                if (impl_->pending_high_surrogate != 0) {
                    wide.push_back(impl_->pending_high_surrogate);
                }
                impl_->pending_high_surrogate = 0;
                wide.push_back(character);
            } else {
                impl_->pending_high_surrogate = 0;
                wide.push_back(character);
            }
            textInput(wideToUtf8(wide));
            return 0;
        }
        case WM_SETFOCUS: {
            setWindowActive(true);
            if (impl_->focus_widget != nullptr) {
                FocusEvent event(Event::Type::FocusIn);
                impl_->focus_widget->focusInEvent(event);
                impl_->focus_widget->update();
            }
            return 0;
        }
        case WM_KILLFOCUS: {
            setWindowActive(false);
            if (impl_->focus_widget != nullptr) {
                FocusEvent event(Event::Type::FocusOut);
                impl_->focus_widget->focusOutEvent(event);
                impl_->focus_widget->update();
            }
            return 0;
        }
        case WM_ACTIVATE: {
            const bool now_active = LOWORD(wparam) != WA_INACTIVE;
            const bool was_active = impl_->active;
            setWindowActive(now_active);
            if (!now_active) {
                clearHovered();
                if (was_active) {
                    deactivated.emit();
                }
            } else if (!was_active) {
                activated.emit();
            }
            return 0;
        }
        case WM_SETCURSOR: {
            if (LOWORD(lparam) == HTCLIENT) {
                POINT point{};
                ::GetCursorPos(&point);
                ::ScreenToClient(hwnd, &point);
                const Point position{static_cast<float>(point.x) / impl_->scale,
                                     static_cast<float>(point.y) / impl_->scale};
                Widget* target = widgetAt(position);
                const CursorShape shape = target != nullptr ? target->cursor() : CursorShape::Arrow;
                ::SetCursor(cursorForShape(shape));
                return TRUE;
            }
            break;
        }
        case WM_CLOSE: {
            CloseEvent event;
            closeEvent(event);
            if (event.isAccepted() || impl_->force_close) {
                impl_->force_close = false;
                ::DestroyWindow(hwnd);
            }
            return 0;
        }
        case WM_CONTEXTMENU: {
            POINT point{GET_X_LPARAM(lparam), GET_Y_LPARAM(lparam)};
            if (point.x == -1 && point.y == -1) {
                ::GetCursorPos(&point);
            }
            const Point global{static_cast<float>(point.x), static_cast<float>(point.y)};
            ::ScreenToClient(hwnd, &point);
            const Point position{static_cast<float>(point.x) / impl_->scale,
                                 static_cast<float>(point.y) / impl_->scale};
            Widget* target = widgetAt(position);
            if (target == nullptr) {
                target = impl_->content.get();
            }
            if (target != nullptr) {
                ContextMenuEvent event(position - target->boundsInWindow().position(), global);
                target->contextMenuEvent(event);
            }
            return 0;
        }
        case WM_CAPTURECHANGED: {
            if (impl_->capture_widget != nullptr && reinterpret_cast<HWND>(lparam) != hwnd) {
                Widget* target = impl_->capture_widget;
                impl_->capture_widget = nullptr;
                target->cancelInteraction();
                target->setPressed(false);
                target->update();
            }
            return 0;
        }
        default:
            break;
    }
    return ::DefWindowProcW(hwnd, message, wparam, lparam);
}

}  // namespace aurora





















