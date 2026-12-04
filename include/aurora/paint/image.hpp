#pragma once

#include <filesystem>
#include <memory>

#include "aurora/core/error.hpp"
#include "aurora/core/types.hpp"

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
