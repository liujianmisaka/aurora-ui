#pragma once

#include <memory>
#include <string>

#include "aurora/core/types.hpp"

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
