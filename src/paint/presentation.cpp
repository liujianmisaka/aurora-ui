module;

#include <windows.h>
#include <objidl.h>
#include <gdiplus.h>
#include <d3d11.h>
#include <dxgi1_2.h>
#include <d2d1.h>

module aurora.ui;

import std;
import :win_presentation;

namespace aurora::detail {

struct FramePresenter::Device {
    HWND hwnd = nullptr;
    int adapter_index = -1;
    // Optional DXGI presentation resources, created lazily.
    ID3D11Device* d3d_device = nullptr;
    ID3D11DeviceContext* d3d_context = nullptr;
    IDXGISwapChain1* swap_chain = nullptr;
    ID3D11Texture2D* upload_texture = nullptr;
    int swap_width = 0;
    int swap_height = 0;
    ID2D1Factory* d2d_factory = nullptr;
    ID2D1HwndRenderTarget* d2d_target = nullptr;
    ID2D1Bitmap* d2d_bitmap = nullptr;
    int d2d_width = 0;
    int d2d_height = 0;

    ~Device() {
        releaseD2D();
        releaseDxgi();
    }

    static Gdiplus::Rect uploadRect(int width, int height, Rect dirty, float scale, bool fresh) {
        if (!fresh) {
            const auto left = std::clamp(static_cast<int>(std::floor(dirty.x * scale)), 0, width);
            const auto top = std::clamp(static_cast<int>(std::floor(dirty.y * scale)), 0, height);
            const auto right = std::clamp(static_cast<int>(std::ceil(dirty.right() * scale)), left, width);
            const auto bottom = std::clamp(static_cast<int>(std::ceil(dirty.bottom() * scale)), top, height);
            if (right > left && bottom > top) return {left, top, right - left, bottom - top};
        }
        return {0, 0, width, height};
    }

    static void uploaded(PresentationInfo& info, bool fresh, const Gdiplus::Rect& area) {
        const auto bytes = static_cast<std::uint64_t>(area.Width) * area.Height * 4;
        if (fresh) {
            ++info.uploadAllocations;
            info.residentUploadBytes = bytes;
        } else ++info.uploadReuses;
        info.uploadedBytes += bytes;
    }

    void releaseD2D() {
        if (d2d_bitmap != nullptr) {
            d2d_bitmap->Release();
            d2d_bitmap = nullptr;
        }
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

    bool presentWithD2D(Gdiplus::Bitmap* bitmap, int width, int height,
                        Rect dirty, float scale, PresentationInfo& info) {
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
            if (d2d_bitmap) {
                d2d_bitmap->Release();
                d2d_bitmap = nullptr;
            }
            if (FAILED(d2d_target->Resize(D2D1::SizeU(static_cast<UINT32>(width),
                                                       static_cast<UINT32>(height))))) {
                releaseD2D();
                return false;
            }
            d2d_width = width;
            d2d_height = height;
        }
        const bool fresh = d2d_bitmap == nullptr;
        if (fresh && FAILED(d2d_target->CreateBitmap(
            D2D1::SizeU(static_cast<UINT32>(width), static_cast<UINT32>(height)),
            nullptr, 0, D2D1::BitmapProperties(
                D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED)),
            &d2d_bitmap))) return false;
        auto area = uploadRect(width, height, dirty, scale, fresh);
        Gdiplus::BitmapData data{};
        if (bitmap->LockBits(&area, Gdiplus::ImageLockModeRead, PixelFormat32bppPARGB, &data) != Gdiplus::Ok)
            return false;
        const D2D1_RECT_U destination = D2D1::RectU(
            static_cast<UINT32>(area.X), static_cast<UINT32>(area.Y),
            static_cast<UINT32>(area.GetRight()), static_cast<UINT32>(area.GetBottom()));
        const auto copied = data.Stride > 0 ? d2d_bitmap->CopyFromMemory(
            &destination, data.Scan0, static_cast<UINT32>(data.Stride)) : E_FAIL;
        bitmap->UnlockBits(&data);
        if (FAILED(copied)) return false;
        uploaded(info, fresh, area);
        d2d_target->BeginDraw();
        d2d_target->Clear(D2D1::ColorF(0.0f, 0.0f, 0.0f, 0.0f));
        d2d_target->DrawBitmap(
            d2d_bitmap,
            D2D1::RectF(0.0f, 0.0f, static_cast<float>(width), static_cast<float>(height)));
        return SUCCEEDED(d2d_target->EndDraw());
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

    bool presentWithDxgi(Gdiplus::Bitmap* bitmap, int width, int height,
                        Rect dirty, float scale, PresentationInfo& info) {
        if (hwnd == nullptr || bitmap == nullptr || width <= 0 || height <= 0) {
            return false;
        }
        if (d3d_device == nullptr) {
            D3D_FEATURE_LEVEL levels[] = {D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_1,
                                          D3D_FEATURE_LEVEL_10_0};
            D3D_FEATURE_LEVEL selected = D3D_FEATURE_LEVEL_11_0;
            IDXGIAdapter1* preferred = nullptr;
            if (adapter_index >= 0) {
                IDXGIFactory1* factory = nullptr;
                if (FAILED(::CreateDXGIFactory1(IID_PPV_ARGS(&factory)))) return false;
                const HRESULT found = factory->EnumAdapters1(static_cast<UINT>(adapter_index), &preferred);
                factory->Release();
                if (FAILED(found) || !preferred) return false;
            }
            HRESULT result = ::D3D11CreateDevice(
                preferred, preferred ? D3D_DRIVER_TYPE_UNKNOWN : D3D_DRIVER_TYPE_HARDWARE, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT,
                levels, static_cast<UINT>(std::size(levels)), D3D11_SDK_VERSION, &d3d_device,
                &selected, &d3d_context);
            if (preferred) preferred->Release();
            if (FAILED(result) && adapter_index < 0) {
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
        const bool fresh = upload_texture == nullptr;
        if (fresh) {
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
        auto lock_rect = uploadRect(width, height, dirty, scale, fresh);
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
            const auto row_bytes = static_cast<std::size_t>(lock_rect.Width) * 4;
            for (int row = 0; row < lock_rect.Height; ++row) {
                const auto offset = static_cast<std::size_t>(row + lock_rect.Y) * mapped.RowPitch +
                                    static_cast<std::size_t>(lock_rect.X) * 4;
                std::memcpy(destination + offset, source + static_cast<std::ptrdiff_t>(row) * data.Stride,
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
        uploaded(info, fresh, lock_rect);
        // FLIP_DISCARD cannot rely on old swap buffer contents. Keep the complete staging image.
        d3d_context->CopyResource(swap_buffer, upload_texture);
        swap_buffer->Release();
        return SUCCEEDED(swap_chain->Present(1, 0));
    }
};

FramePresenter::FramePresenter() = default;
FramePresenter::~FramePresenter() = default;

void FramePresenter::select(PresentationBackend requested, int adapter) {
    if (info_.requested == requested && adapter_ == adapter) return;
    if (device_) reset();
    info_.requested = requested;
    adapter_ = adapter;
}

void FramePresenter::reset() noexcept {
    device_.reset();
    info_.residentUploadBytes = 0;
    ++info_.resets;
}

namespace {
bool blit(HDC dc, Gdiplus::Bitmap* bitmap, int pixel_width, int pixel_height, Rect dirty, float scale) {
    // Blit only the dirty rectangle instead of the whole backbuffer. This is
    // the common case for animations (progress bars, sliders, caret blinking).
    const auto clamp_pixel = [](float value, int maximum) {
        return std::clamp(static_cast<int>(std::floor(value)), 0, maximum);
    };
    const auto clamp_pixel_ceil = [](float value, int maximum) {
        return std::clamp(static_cast<int>(std::ceil(value)), 0, maximum);
    };
    const int left = clamp_pixel(dirty.x * scale, pixel_width);
    const int top = clamp_pixel(dirty.y * scale, pixel_height);
    const int right = clamp_pixel_ceil((dirty.x + dirty.width) * scale, pixel_width);
    const int bottom = clamp_pixel_ceil((dirty.y + dirty.height) * scale, pixel_height);
    if (right <= left || bottom <= top) {
        return false;
    }
    Gdiplus::Graphics screen(dc);
    screen.SetInterpolationMode(Gdiplus::InterpolationModeNearestNeighbor);
    screen.SetCompositingMode(Gdiplus::CompositingModeSourceCopy);
    return screen.DrawImage(bitmap, Gdiplus::Rect(left, top, right - left, bottom - top), left, top,
                     right - left, bottom - top, Gdiplus::UnitPixel) == Gdiplus::Ok;
}
}  // namespace

void FramePresenter::present(HWND hwnd, HDC dc, Gdiplus::Bitmap* bitmap, int width, int height,
                             Rect dirty, float scale) {
    if (info_.requested != PresentationBackend::GdiPlus) {
        if (!device_) {
            device_ = std::make_unique<Device>();
            device_->hwnd = hwnd;
            device_->adapter_index = adapter_;
        }
        const bool presented = info_.requested == PresentationBackend::Direct2D
            ? device_->presentWithD2D(bitmap, width, height, dirty, scale, info_)
            : device_->presentWithDxgi(bitmap, width, height, dirty, scale, info_);
        if (presented) {
            info_.actual = info_.requested;
            ++info_.frames;
            return;
        }
        // Invalidate a lost device and repaint the full software surface.
        // The next frame retries the requested backend with fresh resources.
        reset();
        dirty = {0, 0, static_cast<float>(width) / scale, static_cast<float>(height) / scale};
    }
    if (blit(dc, bitmap, width, height, dirty, scale)) {
        if (info_.requested != PresentationBackend::GdiPlus) ++info_.fallbacks;
        info_.actual = PresentationBackend::GdiPlus;
        ++info_.frames;
    }
}

}  // namespace aurora::detail
