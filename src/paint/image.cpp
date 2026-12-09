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
