#include <cstdio>

import std;
import aurora;

#include "aurora_test.inc"

// Tests for the global text measurement helpers (GDI+ backed). These run under
// the Application instance created in main; without GDI+ initialized the native
// font could not be created and every measurement would be zero.



namespace {

using aurora::Font;
using aurora::Size;

constexpr std::string_view kCjk = "\xE4\xBD\xA0\xE5\xA5\xBD\xE4\xB8\x96\xE7\x95\x8C";  // "ni hao shi jie"

const Font& bodyFont() {
    return aurora::defaultTheme().fonts.body;
}

}  // namespace

TEST_CASE("text.line_height") {
    const float body_height = aurora::textLineHeight(bodyFont());
    CHECK(body_height > 0.0f);
    CHECK(aurora::textLineHeight(aurora::defaultTheme().fonts.heading) > body_height);
    CHECK(aurora::textLineHeight(aurora::defaultTheme().fonts.smallText) < body_height);

    // textLineHeight() is defined as the measured height of a reference line.
    CHECK_NEAR(aurora::textLineHeight(bodyFont()), aurora::measureText("Ag", bodyFont()).height, 1.0e-3f);
}

TEST_CASE("text.measure_empty") {
    const Size empty = aurora::measureText("", bodyFont());
    CHECK_EQ(empty.width, 0.0f);
    CHECK(empty.height > 0.0f);
    CHECK_NEAR(empty.height, aurora::textLineHeight(bodyFont()), 1.0e-3f);
}

TEST_CASE("text.measure_ascii") {
    const Size hello = aurora::measureText("Hello", bodyFont());
    CHECK(hello.width > 0.0f);
    CHECK(hello.height > 0.0f);
    CHECK(hello.height <= aurora::textLineHeight(bodyFont()) + 1.0f);

    // Longer text must be wider; a single line keeps the line height.
    const Size longer = aurora::measureText("Hello, Aurora UI", bodyFont());
    CHECK(longer.width > hello.width);
    CHECK_NEAR(longer.height, hello.height, 1.0f);

    const Size heading = aurora::measureText("Hello", aurora::defaultTheme().fonts.heading);
    CHECK(heading.width > hello.width);
    CHECK(heading.height > hello.height);
}

TEST_CASE("text.measure_cjk") {
    const Size cjk = aurora::measureText(kCjk, bodyFont());
    CHECK(cjk.width > 0.0f);
    CHECK(cjk.height > 0.0f);

    // Two CJK characters occupy more horizontal space than one ASCII letter.
    const Size single_ascii = aurora::measureText("i", bodyFont());
    CHECK(cjk.width > single_ascii.width);
    CHECK_NEAR(cjk.height, single_ascii.height, aurora::textLineHeight(bodyFont()));
}

TEST_CASE("text.measure_wrapping") {
    const std::string_view sentence =
        "The quick brown fox jumps over the lazy dog and keeps running far away from home";
    const Size natural = aurora::measureText(sentence, bodyFont());
    CHECK(natural.width > 0.0f);
    const float line_height = aurora::textLineHeight(bodyFont());

    const Size wrapped = aurora::measureText(sentence, bodyFont(), 120.0f);
    CHECK(wrapped.width > 0.0f);
    // Wrapping must produce more than one line: strictly taller than natural and
    // taller than a single line.
    CHECK(wrapped.height > natural.height);
    CHECK(wrapped.height > line_height * 1.5f);
    CHECK(wrapped.width <= natural.width + 1.0f);

    // A very small width wraps more than a medium width.
    const Size narrow = aurora::measureText(sentence, bodyFont(), 60.0f);
    CHECK(narrow.height > wrapped.height);

    // A generous width behaves like no wrapping at all.
    const Size unwrapped = aurora::measureText(sentence, bodyFont(), 10000.0f);
    CHECK_NEAR(unwrapped.height, natural.height, 1.0f);
}

TEST_CASE("text.system_font_matches_theme_body") {
    const Font system = Font::systemUi();
    CHECK_EQ(system, bodyFont());

    const Size from_theme = aurora::measureText("Aurora", bodyFont());
    const Size from_system = aurora::measureText("Aurora", system);
    CHECK_NEAR(from_system.width, from_theme.width, 1.0e-3f);
    CHECK_NEAR(from_system.height, from_theme.height, 1.0e-3f);
}

TEST_CASE("text.basic_rtl_direction") {
    aurora::WindowOptions options{
        .title = "RTL", .size = {320.0f, 120.0f}, .minimumSize = {160.0f, 80.0f},
        .resizable = false, .centered = false, .startMaximized = false,
        .darkTitleBar = false, .frame = aurora::WindowFrame::Standard, .topMost = false,
        .toolWindow = true,
    };
    aurora::Window window(options);
    auto& label = window.content().emplaceChild<aurora::Label>(
        "\xD9\x85\xD8\xB1\xD8\xAD\xD8\xA8\xD8\xA7");
    label.setGeometry({20.0f, 20.0f, 280.0f, 40.0f});
    aurora::TextAlignment alignment;
    alignment.direction = aurora::TextDirection::RightToLeft;
    label.setTextAlignment(alignment);
    CHECK(label.textAlignment().direction == aurora::TextDirection::RightToLeft);
    const aurora::Image image = window.renderToImage(1.0f);
    REQUIRE(!image.isNull());
    int dark_pixels = 0;
    int min_x = 400;
    int max_x = 0;
    for (int y = 20; y < 60; ++y) {
        for (int x = 20; x < 300; ++x) {
            const aurora::Color pixel = image.pixelAt(x, y);
            if (pixel.r < 128) {
                ++dark_pixels;
                min_x = std::min(min_x, x);
                max_x = std::max(max_x, x);
            }
        }
    }
    CHECK(dark_pixels > 0);
    CHECK(min_x > 100);
    CHECK(max_x > 150);
}



TEST_CASE("text.detect_direction") {
    CHECK(aurora::detectTextDirection("hello") == aurora::TextDirection::LeftToRight);
    CHECK(aurora::detectTextDirection("\xD9\x85\xD8\xB1\xD8\xAD\xD8\xA8\xD8\xA7") ==
          aurora::TextDirection::RightToLeft);
    CHECK(aurora::detectTextDirection("") == aurora::TextDirection::Auto);
    CHECK(aurora::detectTextDirection("123 !?") == aurora::TextDirection::Auto);
}

TEST_CASE("text.auto_rtl_rich_label") {
    aurora::WindowOptions options{
        .title = "Auto RTL", .size = {400.0f, 100.0f}, .minimumSize = {160.0f, 80.0f},
        .resizable = false, .centered = false, .startMaximized = false,
        .darkTitleBar = false, .frame = aurora::WindowFrame::Standard, .topMost = false,
        .toolWindow = true,
    };
    aurora::Window window(options);
    auto& label = window.content().emplaceChild<aurora::RichTextLabel>();
    label.setGeometry({20.0f, 20.0f, 360.0f, 30.0f});
    label.appendRun(aurora::TextRun{.text = "\xD9\x85\xD8\xB1\xD8\xAD\xD8\xA8\xD8\xA7"});
    const aurora::Image image = window.renderToImage(1.0f);
    REQUIRE(!image.isNull());
    int max_x = 0;
    for (int y = 20; y < 50; ++y) {
        for (int x = 20; x < 380; ++x) {
            if (image.pixelAt(x, y).r < 128) {
                max_x = std::max(max_x, x);
            }
        }
    }
    CHECK(max_x > 250);
}

TEST_CASE("text.detect_hebrew_direction") {
    // Hebrew "shalom" (U+05E9 U+05DC U+05D5 U+05DD).
    CHECK(aurora::detectTextDirection("\xD7\xA9\xD7\x9C\xD7\x95\xD7\x9D") ==
          aurora::TextDirection::RightToLeft);
    CHECK(aurora::detectTextDirection("abc \xD7\xA9\xD7\x9C\xD7\x95\xD7\x9D") ==
          aurora::TextDirection::LeftToRight);
}

TEST_CASE("text.bidi_run_order") {
    const std::string_view ltr_runs[] = {"ABC", "\xD7\x90\xD7\x91\xD7\x92"};
    const auto ltr = aurora::bidiRunOrder(ltr_runs, aurora::TextDirection::LeftToRight);
    REQUIRE(ltr.size() == 2u);
    CHECK_EQ(ltr[0], 0);
    CHECK_EQ(ltr[1], 1);

    const std::string_view rtl_runs[] = {"\xD9\x85\xD8\xB1\xD8\xAD\xD8\xA8\xD8\xA7", "ABC",
                                         "\xD7\x90\xD7\x91\xD7\x92"};
    const auto rtl = aurora::bidiRunOrder(rtl_runs, aurora::TextDirection::RightToLeft);
    REQUIRE(rtl.size() == 3u);
    CHECK_EQ(rtl[0], 2);
    CHECK_EQ(rtl[1], 1);
    CHECK_EQ(rtl[2], 0);
}

TEST_CASE("text.bidi_char_order") {
    const auto ltr = aurora::bidiCharOrder("ABC", aurora::TextDirection::LeftToRight);
    REQUIRE(ltr.size() == 3u);
    CHECK_EQ(ltr[0], 0);
    CHECK_EQ(ltr[1], 1);
    CHECK_EQ(ltr[2], 2);

    // Three two-byte Arabic letters; visual order reverses byte offsets.
    const auto rtl = aurora::bidiCharOrder("\xD9\x85\xD8\xB1\xD8\xAD",
                                            aurora::TextDirection::RightToLeft);
    REQUIRE(rtl.size() == 3u);
    CHECK_EQ(rtl[0], 4);
    CHECK_EQ(rtl[1], 2);
    CHECK_EQ(rtl[2], 0);
}

TEST_CASE("text.auto_rtl_label") {
    aurora::WindowOptions options{
        .title = "Auto RTL Label", .size = {400.0f, 100.0f}, .minimumSize = {160.0f, 80.0f},
        .resizable = false, .centered = false, .startMaximized = false,
        .darkTitleBar = false, .frame = aurora::WindowFrame::Standard, .topMost = false,
        .toolWindow = true,
    };
    aurora::Window window(options);
    auto& label = window.content().emplaceChild<aurora::Label>(
        "\xD9\x85\xD8\xB1\xD8\xAD\xD8\xA8\xD8\xA7");
    label.setGeometry({20.0f, 20.0f, 360.0f, 30.0f});
    const aurora::Image image = window.renderToImage(1.0f);
    REQUIRE(!image.isNull());
    int max_x = 0;
    for (int y = 20; y < 50; ++y) {
        for (int x = 20; x < 380; ++x) {
            if (image.pixelAt(x, y).r < 128) {
                max_x = std::max(max_x, x);
            }
        }
    }
    CHECK(max_x > 250);
}



TEST_CASE("text.complex_scripts_render") {
    aurora::WindowOptions options{
        .title = "Complex scripts", .size = {480.0f, 220.0f},
        .minimumSize = {320.0f, 200.0f}, .resizable = false, .centered = false,
        .startMaximized = false, .darkTitleBar = false,
        .frame = aurora::WindowFrame::Standard, .topMost = false, .toolWindow = true,
    };
    aurora::Window window(options);
    struct Sample {
        const char* text;
        float y;
    };
    const Sample samples[] = {
        {"\xD9\x85\xD8\xB1\xD8\xAD\xD8\xA8\xD8\xA7", 10.0f},
        {"\xD7\xA9\xD7\x9C\xD7\x95\xD7\x9D", 55.0f},
        {"\xE0\xA4\xA8\xE0\xA4\xAE\xE0\xA4\xB8\xE0\xA5\x8D\xE0\xA4\xA4\xE0\xA5\x87", 100.0f},
        {"\xE0\xB8\xAA\xE0\xB8\xA7\xE0\xB8\xB1\xE0\xB8\xAA\xE0\xB8\x94\xE0\xB8\xB5", 145.0f},
    };
    for (const Sample& sample : samples) {
        auto& label = window.content().emplaceChild<aurora::Label>(sample.text);
        label.setGeometry({20.0f, sample.y, 400.0f, 30.0f});
    }
    const aurora::Image image = window.renderToImage(1.0f);
    REQUIRE(!image.isNull());
    for (const Sample& sample : samples) {
        int dark = 0;
        for (int y = static_cast<int>(sample.y); y < static_cast<int>(sample.y) + 30; ++y) {
            for (int x = 20; x < 420; ++x) {
                if (image.pixelAt(x, y).r < 128) {
                    ++dark;
                }
            }
        }
        CHECK(dark > 0);
    }
}

TEST_CASE("text.bidi_mirror_codepoint") {
    CHECK_EQ(aurora::bidiMirrorCodepoint(U'('), U')');
    CHECK_EQ(aurora::bidiMirrorCodepoint(U')'), U'(');
    CHECK_EQ(aurora::bidiMirrorCodepoint(U'['), U']');
    CHECK_EQ(aurora::bidiMirrorCodepoint(U'{'), U'}');
    CHECK_EQ(aurora::bidiMirrorCodepoint(U'\u00AB'), U'\u00BB');
    CHECK_EQ(aurora::bidiMirrorCodepoint(U'\u300C'), U'\u300D');
    CHECK_EQ(aurora::bidiMirrorCodepoint(U'\uFF08'), U'\uFF09');
    CHECK_EQ(aurora::bidiMirrorCodepoint(U'A'), U'A');
    CHECK_EQ(aurora::bidiMirrorCodepoint(U'\u05D0'), U'\u05D0');
    CHECK_EQ(aurora::bidiMirrorText("(abc)"), std::string(")abc("));
    CHECK_EQ(aurora::bidiMirrorText("\xE3\x80\x8C\xD7\x90\xE3\x80\x8D"),
             std::string("\xE3\x80\x8D\xD7\x90\xE3\x80\x8C"));
    CHECK_EQ(aurora::bidiMirrorText("abc"), std::string("abc"));
}

TEST_CASE("text.bidi_complex_scripts") {
    // Arabic letters with European digits and Latin text.
    const auto arabic_digits = aurora::bidiCharOrderUba(
        "\xD9\x85\xD8\xB1\xD8\xAD\xD8\xA8\xD8\xA7 123 abc");
    REQUIRE(arabic_digits.size() == 13u);
    // RTL paragraph base: the Latin suffix is visually leftmost.
    CHECK_EQ(arabic_digits.front(), 15);

    // Hebrew with parentheses and a number.
    const auto hebrew_number = aurora::bidiCharOrderUba(
        "\xD7\x90\xD7\x91 (\xD7\x92\xD7\x93) 42");
    REQUIRE(hebrew_number.size() == 10u);
    CHECK_EQ(hebrew_number.front(), 12);

    // Explicit RLO override reverses the enclosed Latin run.
    const auto override = aurora::bidiCharOrderUba(
        "a\xE2\x80\xAE""bc\xE2\x80\xAC", aurora::TextDirection::LeftToRight);
    REQUIRE(override.size() == 3u);
    CHECK_EQ(override[0], 0);
    CHECK_EQ(override[1], 5);
    CHECK_EQ(override[2], 4);
}

TEST_CASE("text.bidi_uba_char_order") {
    const auto ascii = aurora::bidiCharOrderUba("abc", aurora::TextDirection::LeftToRight);
    REQUIRE(ascii.size() == 3u);
    CHECK_EQ(ascii[0], 0);
    CHECK_EQ(ascii[1], 1);
    CHECK_EQ(ascii[2], 2);

    const auto arabic = aurora::bidiCharOrderUba("\xD9\x85\xD8\xB1\xD8\xAD",
                                                  aurora::TextDirection::RightToLeft);
    REQUIRE(arabic.size() == 3u);
    CHECK_EQ(arabic[0], 4);
    CHECK_EQ(arabic[1], 2);
    CHECK_EQ(arabic[2], 0);

    // "abc " + three Hebrew letters (each 2 bytes): visual = abc space then
    // Hebrew in reverse byte order.
    const auto mixed = aurora::bidiCharOrderUba(
        "abc \xD7\x90\xD7\x91\xD7\x92", aurora::TextDirection::LeftToRight);
    REQUIRE(mixed.size() == 7u);
    CHECK_EQ(mixed[0], 0);
    CHECK_EQ(mixed[1], 1);
    CHECK_EQ(mixed[2], 2);
    CHECK_EQ(mixed[3], 3);
    CHECK_EQ(mixed[4], 8);
    CHECK_EQ(mixed[5], 6);
    CHECK_EQ(mixed[6], 4);

    // N0: ASCII brackets around LTR content keep LTR order.
    const auto ltr_brackets = aurora::bidiCharOrderUba("(abc)", aurora::TextDirection::LeftToRight);
    REQUIRE(ltr_brackets.size() == 5u);
    CHECK_EQ(ltr_brackets[0], 0);
    CHECK_EQ(ltr_brackets[4], 4);

    // N0: brackets around RTL content resolve to RTL and join the RTL run.
    const auto rtl_brackets = aurora::bidiCharOrderUba(
        "(\xD7\x90\xD7\x91\xD7\x92)", aurora::TextDirection::LeftToRight);
    REQUIRE(rtl_brackets.size() == 5u);
    CHECK_EQ(rtl_brackets[0], 7);
    CHECK_EQ(rtl_brackets[1], 5);
    CHECK_EQ(rtl_brackets[2], 3);
    CHECK_EQ(rtl_brackets[3], 1);
    CHECK_EQ(rtl_brackets[4], 0);

    // Unicode bracket pair: 「אבג」 (CJK corner brackets are 3 bytes each).
    const auto cjk_brackets = aurora::bidiCharOrderUba(
        "\xE3\x80\x8C\xD7\x90\xD7\x91\xD7\x92\xE3\x80\x8D",
        aurora::TextDirection::LeftToRight);
    REQUIRE(cjk_brackets.size() == 5u);
    CHECK_EQ(cjk_brackets[0], 9);
    CHECK_EQ(cjk_brackets[4], 0);

    // Explicit RLE/PDF embedding: "a" + RLE + Hebrew + PDF + "b".
    const auto embedded = aurora::bidiCharOrderUba(
        "a\xE2\x80\xAB\xD7\x90\xD7\x91\xD7\x92\xE2\x80\xAC""b",
        aurora::TextDirection::LeftToRight);
    REQUIRE(embedded.size() == 5u);
    CHECK_EQ(embedded[0], 0);
    CHECK_EQ(embedded[1], 8);
    CHECK_EQ(embedded[2], 6);
    CHECK_EQ(embedded[3], 4);
    CHECK_EQ(embedded[4], 13);

    // LRI/PDI isolate: same visual result without leaking direction to "b".
    const auto isolated = aurora::bidiCharOrderUba(
        "a\xE2\x81\xA7\xD7\x90\xD7\x91\xD7\x92\xE2\x81\xA9""b",
        aurora::TextDirection::LeftToRight);
    REQUIRE(isolated.size() == 5u);
    CHECK_EQ(isolated[0], 0);
    CHECK_EQ(isolated[4], 13);
}

