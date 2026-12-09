// Aurora UI: D2D 1.1 device-context compositor with an effect graph.
module;

#include <windows.h>
#include <d2d1_1.h>
#include <d2d1_1helper.h>
#include <d2d1effects.h>
#include <d3d11.h>
#include <dxgi.h>
#include <gdiplus.h>

module aurora.ui;

import std;
import :internal;

namespace aurora {

namespace {
constexpr GUID kGaussianBlurEffect = {
    0x1feb6d69, 0x2fe6, 0x4ac9, {0x8c, 0x58, 0x1d, 0x7f, 0x93, 0xe7, 0xa6, 0xa5}};
}  // namespace

struct D2DCompositorImpl {
    ID3D11Device* d3d_device = nullptr;
    ID3D11DeviceContext* d3d_context = nullptr;
    ID2D1Factory1* factory = nullptr;
    ID2D1Device* d2d_device = nullptr;
    ID2D1DeviceContext* context = nullptr;
    ID3D11Texture2D* target_texture = nullptr;
    IDXGISurface* target_surface = nullptr;
    ID2D1Bitmap1* target_bitmap = nullptr;
    int width = 0;
    int height = 0;

    void releaseTarget() {
        if (target_bitmap != nullptr) {
            target_bitmap->Release();
            target_bitmap = nullptr;
        }
        if (target_surface != nullptr) {
            target_surface->Release();
            target_surface = nullptr;
        }
        if (target_texture != nullptr) {
            target_texture->Release();
            target_texture = nullptr;
        }
    }

    void release() {
        releaseTarget();
        if (context != nullptr) {
            context->Release();
            context = nullptr;
        }
        if (d2d_device != nullptr) {
            d2d_device->Release();
            d2d_device = nullptr;
        }
        if (factory != nullptr) {
            factory->Release();
            factory = nullptr;
        }
        if (d3d_context != nullptr) {
            d3d_context->Release();
            d3d_context = nullptr;
        }
        if (d3d_device != nullptr) {
            d3d_device->Release();
            d3d_device = nullptr;
        }
        width = 0;
        height = 0;
    }

    bool ensureDevice() {
        if (context != nullptr) {
            return true;
        }
        const D3D_FEATURE_LEVEL levels[] = {D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_1,
                                             D3D_FEATURE_LEVEL_10_0};
        D3D_FEATURE_LEVEL selected = D3D_FEATURE_LEVEL_11_0;
        HRESULT result = ::D3D11CreateDevice(
            nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT, levels,
            static_cast<UINT>(std::size(levels)), D3D11_SDK_VERSION, &d3d_device, &selected,
            &d3d_context);
        if (FAILED(result)) {
            result = ::D3D11CreateDevice(
                nullptr, D3D_DRIVER_TYPE_WARP, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT, levels,
                static_cast<UINT>(std::size(levels)), D3D11_SDK_VERSION, &d3d_device, &selected,
                &d3d_context);
        }
        if (FAILED(result) || d3d_device == nullptr) {
            release();
            return false;
        }
        IDXGIDevice* dxgi_device = nullptr;
        if (FAILED(d3d_device->QueryInterface(IID_PPV_ARGS(&dxgi_device))) ||
            dxgi_device == nullptr) {
            release();
            return false;
        }
        const bool initialized =
            SUCCEEDED(::D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED,
                                          __uuidof(ID2D1Factory1), nullptr,
                                          reinterpret_cast<void**>(&factory))) &&
            factory != nullptr && SUCCEEDED(factory->CreateDevice(dxgi_device, &d2d_device)) &&
            d2d_device != nullptr &&
            SUCCEEDED(d2d_device->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE, &context)) &&
            context != nullptr;
        dxgi_device->Release();
        if (!initialized) {
            release();
            return false;
        }
        return true;
    }

    bool createTarget(UINT width_px, UINT height_px, ID3D11Texture2D** out_texture,
                      IDXGISurface** out_surface, ID2D1Bitmap1** out_bitmap) {
        D3D11_TEXTURE2D_DESC description{};
        description.Width = width_px;
        description.Height = height_px;
        description.MipLevels = 1;
        description.ArraySize = 1;
        description.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        description.SampleDesc.Count = 1;
        description.Usage = D3D11_USAGE_DEFAULT;
        description.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
        ID3D11Texture2D* texture = nullptr;
        if (FAILED(d3d_device->CreateTexture2D(&description, nullptr, &texture)) ||
            texture == nullptr) {
            return false;
        }
        IDXGISurface* surface = nullptr;
        if (FAILED(texture->QueryInterface(IID_PPV_ARGS(&surface))) || surface == nullptr) {
            texture->Release();
            return false;
        }
        const D2D1_BITMAP_PROPERTIES1 properties = D2D1::BitmapProperties1(
            D2D1_BITMAP_OPTIONS_TARGET,
            D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED));
        ID2D1Bitmap1* bitmap = nullptr;
        if (FAILED(context->CreateBitmapFromDxgiSurface(surface, &properties, &bitmap)) ||
            bitmap == nullptr) {
            surface->Release();
            texture->Release();
            return false;
        }
        *out_texture = texture;
        *out_surface = surface;
        *out_bitmap = bitmap;
        return true;
    }
};

D2DCompositor::D2DCompositor() : impl_(std::make_unique<D2DCompositorImpl>()) {}

D2DCompositor::~D2DCompositor() {
    if (impl_ != nullptr) {
        impl_->release();
    }
}

bool D2DCompositor::begin(Size pixel_size) {
    if (pixel_size.width <= 0.0f || pixel_size.height <= 0.0f || !impl_->ensureDevice()) {
        return false;
    }
    const UINT width = static_cast<UINT>(pixel_size.width);
    const UINT height = static_cast<UINT>(pixel_size.height);
    if (impl_->target_texture == nullptr || impl_->width != static_cast<int>(width) ||
        impl_->height != static_cast<int>(height)) {
        impl_->releaseTarget();
        if (!impl_->createTarget(width, height, &impl_->target_texture, &impl_->target_surface,
                                 &impl_->target_bitmap)) {
            impl_->releaseTarget();
            return false;
        }
        impl_->context->SetTarget(impl_->target_bitmap);
        impl_->width = static_cast<int>(width);
        impl_->height = static_cast<int>(height);
    }
    impl_->context->BeginDraw();
    return true;
}

void D2DCompositor::end() {
    if (impl_->context == nullptr) {
        return;
    }
    (void)impl_->context->EndDraw();
}

bool D2DCompositor::isValid() const noexcept {
    return impl_ != nullptr && impl_->context != nullptr && impl_->target_bitmap != nullptr;
}

void D2DCompositor::clear(Color color) {
    if (impl_->context == nullptr) {
        return;
    }
    impl_->context->Clear(D2D1::ColorF(color.r / 255.0f, color.g / 255.0f, color.b / 255.0f,
                                       color.a / 255.0f));
}

void D2DCompositor::fillRect(Rect rect, Color color) {
    if (impl_->context == nullptr) {
        return;
    }
    ID2D1SolidColorBrush* brush = nullptr;
    impl_->context->CreateSolidColorBrush(
        D2D1::ColorF(color.r / 255.0f, color.g / 255.0f, color.b / 255.0f, color.a / 255.0f),
        &brush);
    if (brush != nullptr) {
        impl_->context->FillRectangle(
            D2D1::RectF(rect.x, rect.y, rect.x + rect.width, rect.y + rect.height), brush);
        brush->Release();
    }
}

void D2DCompositor::drawRect(Rect rect, Color color, float width) {
    if (impl_->context == nullptr) {
        return;
    }
    ID2D1SolidColorBrush* brush = nullptr;
    impl_->context->CreateSolidColorBrush(
        D2D1::ColorF(color.r / 255.0f, color.g / 255.0f, color.b / 255.0f, color.a / 255.0f),
        &brush);
    if (brush != nullptr) {
        impl_->context->DrawRectangle(
            D2D1::RectF(rect.x, rect.y, rect.x + rect.width, rect.y + rect.height), brush,
            std::max(0.5f, width));
        brush->Release();
    }
}

void D2DCompositor::drawImage(Rect bounds, const Image& image, float opacity) {
    if (impl_->context == nullptr || image.isNull() || bounds.isEmpty() || opacity <= 0.0f) {
        return;
    }
    auto* source = static_cast<Gdiplus::Bitmap*>(const_cast<Image&>(image).nativeBitmapHandle());
    if (source == nullptr) {
        return;
    }
    Gdiplus::Rect lock_rect(0, 0, source->GetWidth(), source->GetHeight());
    Gdiplus::BitmapData data{};
    if (source->LockBits(&lock_rect, Gdiplus::ImageLockModeRead, PixelFormat32bppPARGB, &data) !=
        Gdiplus::Ok) {
        return;
    }
    const D2D1_BITMAP_PROPERTIES properties = D2D1::BitmapProperties(
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED));
    ID2D1Bitmap* bitmap = nullptr;
    const HRESULT result = impl_->context->CreateBitmap(
        D2D1::SizeU(data.Width, data.Height), data.Scan0, data.Stride, &properties, &bitmap);
    source->UnlockBits(&data);
    if (FAILED(result) || bitmap == nullptr) {
        return;
    }
    impl_->context->DrawBitmap(bitmap,
                               D2D1::RectF(bounds.x, bounds.y, bounds.x + bounds.width,
                                           bounds.y + bounds.height),
                               std::clamp(opacity, 0.0f, 1.0f),
                               D2D1_BITMAP_INTERPOLATION_MODE_LINEAR, nullptr);
    bitmap->Release();
}

bool D2DCompositor::applyGaussianBlur(float standard_deviation) {
    if (impl_->context == nullptr || impl_->target_bitmap == nullptr ||
        impl_->target_texture == nullptr) {
        return false;
    }
    (void)impl_->context->EndDraw();
    ID2D1Effect* blur = nullptr;
    if (FAILED(impl_->context->CreateEffect(kGaussianBlurEffect, &blur)) || blur == nullptr) {
        return false;
    }
    ID3D11Texture2D* output_texture = nullptr;
    IDXGISurface* output_surface = nullptr;
    ID2D1Bitmap1* output_bitmap = nullptr;
    if (!impl_->createTarget(static_cast<UINT>(impl_->width), static_cast<UINT>(impl_->height),
                             &output_texture, &output_surface, &output_bitmap)) {
        blur->Release();
        return false;
    }
    blur->SetInput(0, impl_->target_bitmap);
    blur->SetValue(D2D1_GAUSSIANBLUR_PROP_STANDARD_DEVIATION, standard_deviation);
    impl_->context->SetTarget(output_bitmap);
    impl_->context->BeginDraw();
    impl_->context->DrawImage(blur);
    (void)impl_->context->EndDraw();
    blur->Release();

    impl_->target_bitmap->Release();
    impl_->target_surface->Release();
    impl_->target_texture->Release();
    impl_->target_texture = output_texture;
    impl_->target_surface = output_surface;
    impl_->target_bitmap = output_bitmap;
    impl_->context->SetTarget(impl_->target_bitmap);
    impl_->context->BeginDraw();
    return true;
}

Image D2DCompositor::toImage() {
    if (impl_->target_texture == nullptr || impl_->width <= 0 || impl_->height <= 0) {
        return {};
    }
    D3D11_TEXTURE2D_DESC description{};
    impl_->target_texture->GetDesc(&description);
    description.Usage = D3D11_USAGE_STAGING;
    description.BindFlags = 0;
    description.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    description.MiscFlags = 0;
    ID3D11Texture2D* staging = nullptr;
    if (FAILED(impl_->d3d_device->CreateTexture2D(&description, nullptr, &staging)) ||
        staging == nullptr) {
        return {};
    }
    impl_->d3d_context->CopyResource(staging, impl_->target_texture);
    D3D11_MAPPED_SUBRESOURCE mapped{};
    if (FAILED(impl_->d3d_context->Map(staging, 0, D3D11_MAP_READ, 0, &mapped))) {
        staging->Release();
        return {};
    }
    Image image = Image::create(impl_->width, impl_->height);
    auto* bitmap = static_cast<Gdiplus::Bitmap*>(const_cast<Image&>(image).nativeBitmapHandle());
    if (bitmap == nullptr) {
        impl_->d3d_context->Unmap(staging, 0);
        staging->Release();
        return {};
    }
    Gdiplus::Rect lock_rect(0, 0, impl_->width, impl_->height);
    Gdiplus::BitmapData destination{};
    if (bitmap->LockBits(&lock_rect, Gdiplus::ImageLockModeWrite, PixelFormat32bppPARGB,
                         &destination) != Gdiplus::Ok) {
        impl_->d3d_context->Unmap(staging, 0);
        staging->Release();
        return {};
    }
    for (int row = 0; row < impl_->height; ++row) {
        std::memcpy(static_cast<BYTE*>(destination.Scan0) +
                        static_cast<std::size_t>(row) * destination.Stride,
                    static_cast<const BYTE*>(mapped.pData) +
                        static_cast<std::size_t>(row) * mapped.RowPitch,
                    std::min<std::size_t>(static_cast<std::size_t>(impl_->width) * 4U,
                                          mapped.RowPitch));
    }
    bitmap->UnlockBits(&destination);
    impl_->d3d_context->Unmap(staging, 0);
    staging->Release();
    return image;
}

}  // namespace aurora

