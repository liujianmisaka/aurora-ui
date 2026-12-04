// Unit tests for UTF-8 <-> UTF-16 conversion and ASCII string helpers.
#include "aurora_test.hpp"

#include <string>
#include <string_view>

#include "aurora/core/strings.hpp"

namespace {

using aurora::asciiLower;
using aurora::startsWith;
using aurora::utf8ToWide;
using aurora::wideToUtf8;

// UTF-8 byte sequences used by the tests (written as explicit escapes so the
// source file stays pure ASCII and the compiler cannot normalize anything).
constexpr std::string_view kCjk = "\xE4\xBD\xA0\xE5\xA5\xBD";              // U+4F60 U+597D ("ni hao")
constexpr std::string_view kEmoji = "\xF0\x9F\x98\x80";                     // U+1F600 (grinning face)
constexpr std::string_view kEmojiPlusAscii = "A\xF0\x9F\x98\x80z";          // A, U+1F600, z

}  // namespace

TEST_CASE("strings.utf8_to_wide_ascii") {
    CHECK_EQ(utf8ToWide("").size(), std::size_t{0});
    CHECK_EQ(wideToUtf8(L"").size(), std::size_t{0});

    const std::wstring wide = utf8ToWide("Aurora UI");
    CHECK_EQ(wide, std::wstring(L"Aurora UI"));
    CHECK_EQ(wideToUtf8(wide), std::string("Aurora UI"));
}

TEST_CASE("strings.utf8_to_wide_cjk") {
    const std::wstring wide = utf8ToWide(kCjk);
    CHECK_EQ(wide.size(), std::size_t{2});
    CHECK_EQ(wide[0], L'\x4F60');
    CHECK_EQ(wide[1], L'\x597D');

    // Conversion must round-trip byte for byte.
    CHECK_EQ(wideToUtf8(wide), std::string(kCjk));
    CHECK_EQ(wideToUtf8(utf8ToWide("Aurora \xE4\xBD\xA0\xE5\xA5\xBD UI")),
             std::string("Aurora \xE4\xBD\xA0\xE5\xA5\xBD UI"));
}

TEST_CASE("strings.utf8_to_wide_emoji_surrogate_pair") {
    const std::wstring wide = utf8ToWide(kEmoji);
    REQUIRE(wide.size() == 2);
    // U+1F600 is outside the BMP and must be encoded as a surrogate pair.
    CHECK_EQ(wide[0], static_cast<wchar_t>(0xD83D));
    CHECK_EQ(wide[1], static_cast<wchar_t>(0xDE00));

    // And back to the original four UTF-8 bytes.
    const std::string utf8 = wideToUtf8(wide);
    CHECK_EQ(utf8.size(), std::size_t{4});
    CHECK_EQ(utf8, std::string(kEmoji));
}

TEST_CASE("strings.round_trip_mixed_text") {
    const std::string original = std::string("ASCII ") + std::string(kCjk) + " " + std::string(kEmoji) + " end";
    const std::wstring wide = utf8ToWide(original);
    CHECK_EQ(wide.size(), std::size_t{6 + 2 + 1 + 2 + 4});
    CHECK_EQ(wideToUtf8(wide), original);

    const std::string mixed = std::string(kEmojiPlusAscii);
    const std::wstring mixed_wide = utf8ToWide(mixed);
    // 'A' + one surrogate pair (2 wchar_t) + 'z'.
    REQUIRE(mixed_wide.size() == 4);
    CHECK_EQ(mixed_wide[0], L'A');
    CHECK_EQ(mixed_wide[1], static_cast<wchar_t>(0xD83D));
    CHECK_EQ(mixed_wide[2], static_cast<wchar_t>(0xDE00));
    CHECK_EQ(mixed_wide[3], L'z');
    CHECK_EQ(wideToUtf8(mixed_wide), mixed);
}

TEST_CASE("strings.invalid_utf8_is_replaced") {
    // Invalid input must not throw or return an empty string: Win32 replaces the
    // bad byte with U+FFFD, keeping the UI code total.
    const std::wstring wide = utf8ToWide("\xFF");
    CHECK_EQ(wide.size(), std::size_t{1});
    CHECK_EQ(wide[0], static_cast<wchar_t>(0xFFFD));
}

TEST_CASE("strings.ascii_lower") {
    CHECK_EQ(asciiLower("Aurora UI"), std::string("aurora ui"));
    CHECK_EQ(asciiLower("ABCXYZ"), std::string("abcxyz"));
    CHECK_EQ(asciiLower("already lower 123"), std::string("already lower 123"));
    CHECK_EQ(asciiLower(""), std::string(""));
    // Only ASCII letters are folded; non-ASCII bytes are preserved verbatim.
    CHECK_EQ(asciiLower(std::string(kCjk)), std::string(kCjk));
    CHECK_EQ(asciiLower("A\xE4\xBD\xA0Z"), std::string("a\xE4\xBD\xA0z"));
}

TEST_CASE("strings.starts_with") {
    CHECK(startsWith("Aurora UI", "Aurora"));
    CHECK(startsWith("Aurora UI", ""));
    CHECK(startsWith("same", "same"));
    CHECK(startsWith("", ""));
    CHECK(!startsWith("Aurora", "Aurora UI"));
    CHECK(!startsWith("", "prefix"));
    CHECK(!startsWith("Aurora", "aurora"));
    CHECK(startsWith(std::string(kCjk) + " tail", std::string(kCjk)));
}
