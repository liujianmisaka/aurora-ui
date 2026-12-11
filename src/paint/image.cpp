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

module aurora.ui;

import std;
import :internal;


namespace aurora {

Result<Image> Image::loadFromFile(const std::filesystem::path& file) {
    auto bitmap = std::make_unique<Gdiplus::Bitmap>(file.wstring().c_str());
    if (bitmap->GetLastStatus() != Gdiplus::Ok || bitmap->GetWidth() == 0 || bitmap->GetHeight() == 0) {
        return std::unexpected(Error::make(ErrorCode::Io, std::format("cannot load image '{}'", file.string())));
    }
    auto data = std::make_shared<detail::ImageData>();
    data->bitmap = std::move(bitmap);
    return Image(std::move(data));
}

Image Image::create(int width, int height) {
    if (width <= 0 || height <= 0) {
        return {};
    }
    auto data = std::make_shared<detail::ImageData>();
    data->bitmap = std::make_unique<Gdiplus::Bitmap>(width, height, PixelFormat32bppPARGB);
    if (data->bitmap->GetLastStatus() != Gdiplus::Ok) {
        return {};
    }
    return Image(std::move(data));
}

void* Image::nativeBitmapHandle() noexcept {
    return data_ && data_->bitmap ? static_cast<void*>(data_->bitmap.get()) : nullptr;
}

Size Image::size() const noexcept {
    if (!data_ || !data_->bitmap) {
        return {};
    }
    return {static_cast<float>(data_->bitmap->GetWidth()), static_cast<float>(data_->bitmap->GetHeight())};
}

Color Image::pixelAt(int x, int y) const {
    if (!data_ || !data_->bitmap) {
        return Color::transparent();
    }
    if (x < 0 || y < 0 || x >= static_cast<int>(data_->bitmap->GetWidth()) ||
        y >= static_cast<int>(data_->bitmap->GetHeight())) {
        return Color::transparent();
    }
    Gdiplus::Color pixel;
    if (data_->bitmap->GetPixel(x, y, &pixel) != Gdiplus::Ok) {
        return Color::transparent();
    }
    return Color{pixel.GetR(), pixel.GetG(), pixel.GetB(), pixel.GetA()};
}

Result<std::vector<std::uint8_t>> Image::copyRgbPixels() const {
    if (!data_ || !data_->bitmap) {
        return std::unexpected(Error::make(ErrorCode::InvalidArgument, "empty image"));
    }
    const int width = static_cast<int>(data_->bitmap->GetWidth());
    const int height = static_cast<int>(data_->bitmap->GetHeight());
    if (width <= 0 || height <= 0) {
        return std::unexpected(Error::make(ErrorCode::InvalidFormat, "empty image size"));
    }
    Gdiplus::BitmapData locked{};
    const Gdiplus::Rect bounds(0, 0, width, height);
    if (data_->bitmap->LockBits(&bounds, Gdiplus::ImageLockModeRead,
                                PixelFormat32bppARGB, &locked) != Gdiplus::Ok) {
        return std::unexpected(Error::make(ErrorCode::Win32, "cannot lock image pixels"));
    }
    std::vector<std::uint8_t> rgb(static_cast<std::size_t>(width) *
                                  static_cast<std::size_t>(height) * 3U);
    std::size_t target = 0;
    const auto* base = static_cast<const std::uint8_t*>(locked.Scan0);
    for (int y = 0; y < height; ++y) {
        const auto* row = base + static_cast<std::ptrdiff_t>(y) * locked.Stride;
        for (int x = 0; x < width; ++x) {
            const std::uint8_t blue = row[x * 4 + 0];
            const std::uint8_t green = row[x * 4 + 1];
            const std::uint8_t red = row[x * 4 + 2];
            const std::uint8_t alpha = row[x * 4 + 3];
            const auto composite = [alpha](std::uint8_t channel) {
                const int straight = alpha == 0
                                         ? 0
                                         : (static_cast<int>(channel) * 255) / alpha;
                const int over_white = (straight * alpha + 255 * (255 - alpha)) / 255;
                return static_cast<std::uint8_t>(std::clamp(over_white, 0, 255));
            };
            rgb[target++] = composite(red);
            rgb[target++] = composite(green);
            rgb[target++] = composite(blue);
        }
    }
    (void)data_->bitmap->UnlockBits(&locked);
    return rgb;
}

Status Image::savePng(const std::filesystem::path& file) const {
    if (!data_ || !data_->bitmap) {
        return std::unexpected(Error::make(ErrorCode::InvalidArgument, "cannot save an empty image"));
    }
    CLSID clsid{};
    if (!detail::findEncoderClsid(L"image/png", clsid)) {
        return std::unexpected(Error::make(ErrorCode::NotFound, "no PNG encoder available"));
    }
    std::error_code ec;
    const auto parent = file.parent_path();
    if (!parent.empty()) {
        std::filesystem::create_directories(parent, ec);
    }
    if (const auto save_status = data_->bitmap->Save(file.wstring().c_str(), &clsid, nullptr);
        save_status != Gdiplus::Ok) {
        return std::unexpected(Error::make(
            ErrorCode::Io,
            std::format("failed to save '{}' (GDI+ status {})", file.string(),
                        static_cast<int>(save_status))));
    }
    return {};
}

}  // namespace aurora

namespace aurora::detail {

bool findEncoderClsid(const wchar_t* mime_type, CLSID& clsid) {
    UINT count = 0;
    UINT size = 0;
    if (Gdiplus::GetImageEncodersSize(&count, &size) != Gdiplus::Ok || size == 0) {
        return false;
    }
    auto encoders = std::make_unique<Gdiplus::ImageCodecInfo[]>(size / sizeof(Gdiplus::ImageCodecInfo));
    if (Gdiplus::GetImageEncoders(count, size, encoders.get()) != Gdiplus::Ok) {
        return false;
    }
    for (UINT index = 0; index < count; ++index) {
        if (wcscmp(encoders[index].MimeType, mime_type) == 0) {
            clsid = encoders[index].Clsid;
            return true;
        }
    }
    return false;
}

}  // namespace aurora::detail
