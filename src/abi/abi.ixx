// Stable C ABI surface for Aurora UI.
//
// This module deliberately depends only on the C++ standard library and has no
// dependency on the C++ implementation module. The exported functions use C
// linkage and a versioned integer/string contract, so a consumer can probe a
// DLL before using the (still experimental) C++ module ABI.
export module aurora.abi;

import std;

export namespace aurora::abi {

inline constexpr std::uint32_t kAbiVersion = 1;

extern "C" {

struct AuroraAbiInfo {
    std::uint32_t abi_version;
    std::uint32_t shared_build;
    const char* product_version;
};

[[nodiscard]] std::uint32_t aurora_abi_version() noexcept;
[[nodiscard]] std::uint32_t aurora_abi_is_shared() noexcept;
[[nodiscard]] const char* aurora_abi_version_string() noexcept;
[[nodiscard]] AuroraAbiInfo aurora_abi_info() noexcept;

}  // extern "C"

}  // namespace aurora::abi

namespace aurora::abi {

extern "C" {

std::uint32_t aurora_abi_version() noexcept {
    return kAbiVersion;
}

std::uint32_t aurora_abi_is_shared() noexcept {
#ifdef AURORA_ABI_SHARED
    return 1;
#else
    return 0;
#endif
}

const char* aurora_abi_version_string() noexcept {
    return AURORA_VERSION_STRING;
}

AuroraAbiInfo aurora_abi_info() noexcept {
    return AuroraAbiInfo{kAbiVersion, aurora_abi_is_shared(), aurora_abi_version_string()};
}

}  // extern "C"

}  // namespace aurora::abi

