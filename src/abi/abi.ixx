// Stable C ABI surface for Aurora UI.
//
// This module deliberately depends only on the C++ standard library and has no
// dependency on the C++ implementation module. The exported functions use C
// linkage and a versioned integer/string contract, so a consumer can probe a
// DLL before using the (still experimental) C++ module ABI.
module;
#include <cstddef>
export module aurora.abi;

import std;

export namespace aurora::abi {

inline constexpr std::uint32_t kAbiVersion = 2;
inline constexpr std::uint32_t kPluginAbiVersion = 1;

#if defined(AURORA_ABI_BUILD)
#define AURORA_ABI_API __declspec(dllexport)
#else
#define AURORA_ABI_API
#endif

extern "C" {

struct AuroraAbiInfo {
    std::uint32_t abi_version;
    std::uint32_t shared_build;
    const char* product_version;
};

struct AuroraAbiVersion {
    std::uint32_t major;
    std::uint32_t minor;
    std::uint32_t patch;
    std::uint32_t abi_version;
};

static_assert(std::is_standard_layout_v<AuroraAbiInfo>);
static_assert(std::is_trivially_copyable_v<AuroraAbiInfo>);
static_assert(offsetof(AuroraAbiInfo, abi_version) == 0);
static_assert(offsetof(AuroraAbiInfo, shared_build) == 4);
static_assert(offsetof(AuroraAbiInfo, product_version) == 8);

static_assert(std::is_standard_layout_v<AuroraAbiVersion>);
static_assert(std::is_trivially_copyable_v<AuroraAbiVersion>);
static_assert(sizeof(AuroraAbiVersion) == 16);
static_assert(offsetof(AuroraAbiVersion, major) == 0);
static_assert(offsetof(AuroraAbiVersion, abi_version) == 12);

[[nodiscard]] AURORA_ABI_API std::uint32_t aurora_abi_version() noexcept;
[[nodiscard]] AURORA_ABI_API std::uint32_t aurora_abi_is_shared() noexcept;
[[nodiscard]] AURORA_ABI_API const char* aurora_abi_version_string() noexcept;
[[nodiscard]] AURORA_ABI_API AuroraAbiInfo aurora_abi_info() noexcept;
[[nodiscard]] AURORA_ABI_API AuroraAbiVersion aurora_abi_product_version() noexcept;
[[nodiscard]] AURORA_ABI_API bool aurora_abi_compatible(std::uint32_t consumer_abi) noexcept;
[[nodiscard]] AURORA_ABI_API std::uint32_t aurora_plugin_abi_version() noexcept;

}  // extern "C"

}  // namespace aurora::abi

namespace aurora::abi {

extern "C" {

AURORA_ABI_API std::uint32_t aurora_abi_version() noexcept {
    return kAbiVersion;
}

AURORA_ABI_API std::uint32_t aurora_abi_is_shared() noexcept {
#ifdef AURORA_ABI_SHARED
    return 1;
#else
    return 0;
#endif
}

AURORA_ABI_API const char* aurora_abi_version_string() noexcept {
    return AURORA_VERSION_STRING;
}

AURORA_ABI_API AuroraAbiInfo aurora_abi_info() noexcept {
    return AuroraAbiInfo{kAbiVersion, aurora_abi_is_shared(), aurora_abi_version_string()};
}

AURORA_ABI_API AuroraAbiVersion aurora_abi_product_version() noexcept {
    return AuroraAbiVersion{AURORA_VERSION_MAJOR, AURORA_VERSION_MINOR, AURORA_VERSION_PATCH,
                            kAbiVersion};
}

AURORA_ABI_API bool aurora_abi_compatible(std::uint32_t consumer_abi) noexcept {
    return consumer_abi <= kAbiVersion;
}

AURORA_ABI_API std::uint32_t aurora_plugin_abi_version() noexcept {
    return kPluginAbiVersion;
}

}  // extern "C"

}  // namespace aurora::abi




