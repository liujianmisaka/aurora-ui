// Tests for Error / ErrorCode / win32ErrorMessage and the std::expected based
// Result/Status aliases.
#include "aurora_test.hpp"

#include <cstdint>
#include <string>
#include <string_view>

#include "aurora/core/error.hpp"

namespace {

using aurora::Error;
using aurora::ErrorCode;
using aurora::Result;
using aurora::Status;

}  // namespace

TEST_CASE("errors.error_code_names") {
    CHECK_EQ(aurora::errorCodeName(ErrorCode::Unknown), std::string_view("Unknown"));
    CHECK_EQ(aurora::errorCodeName(ErrorCode::Win32), std::string_view("Win32"));
    CHECK_EQ(aurora::errorCodeName(ErrorCode::InvalidArgument), std::string_view("InvalidArgument"));
    CHECK_EQ(aurora::errorCodeName(ErrorCode::NotFound), std::string_view("NotFound"));
    CHECK_EQ(aurora::errorCodeName(ErrorCode::InvalidFormat), std::string_view("InvalidFormat"));
    CHECK_EQ(aurora::errorCodeName(ErrorCode::Io), std::string_view("Io"));
    CHECK_EQ(aurora::errorCodeName(ErrorCode::Clipboard), std::string_view("Clipboard"));
    CHECK_EQ(aurora::errorCodeName(ErrorCode::NotImplemented), std::string_view("NotImplemented"));
}

TEST_CASE("errors.error_to_string") {
    const Error error = Error::make(ErrorCode::NotFound, "missing file");
    CHECK_EQ(error.code, ErrorCode::NotFound);
    CHECK_EQ(error.message, std::string("missing file"));
    CHECK_EQ(error.toString(), std::string("NotFound: missing file"));

    const Error default_error;
    CHECK_EQ(default_error.code, ErrorCode::Unknown);
    CHECK(default_error.message.empty());
    CHECK_EQ(default_error.toString(), std::string("Unknown: "));

    const Error empty_message = Error::make(ErrorCode::Io, "");
    CHECK_EQ(empty_message.toString(), std::string("Io: "));
}

TEST_CASE("errors.error_from_win32") {
    // The last-error value is whatever ran before; the descriptor must still be
    // well formed and carry the Win32 code kind plus the context string.
    const Error error = Error::fromWin32("CreateFileW");
    CHECK_EQ(error.code, ErrorCode::Win32);
    CHECK(!error.message.empty());
    CHECK_EQ(error.toString(), std::string("Win32: ") + error.message);
    CHECK(error.message.find("CreateFileW failed: ") == 0);
    CHECK(error.message.find("(0x") != std::string::npos);

    const Error other = Error::fromWin32("LoadImageW");
    CHECK(other.message.find("LoadImageW failed: ") == 0);
}

TEST_CASE("errors.win32_error_message") {
    // Every message is non-empty and embeds the numeric code as hex.
    for (const unsigned long code : {0ul, 2ul, 5ul, 87ul, 32ul}) {
        const std::string message = aurora::win32ErrorMessage(code);
        CHECK(!message.empty());
        CHECK(message.find("0x") != std::string::npos);
    }

    // The Windows "file not found" and "invalid parameter" texts are localized,
    // so only the stable "Win32 error" code suffix is asserted.
    const std::string not_found = aurora::win32ErrorMessage(2);
    CHECK(not_found.find("0x00000002") != std::string::npos);
    CHECK(not_found.find("Win32 error 2") == std::string::npos);

    const std::string unknown = aurora::win32ErrorMessage(0xDEADBEEFul);
    CHECK(!unknown.empty());
    // FormatMessage has no text for this code: the helper falls back to
    // "Win32 error <decimal code>" (no 0x suffix in that branch).
    if (unknown.find("0x") == std::string::npos) {
        CHECK(unknown.find("Win32 error") != std::string::npos);
    }
}

TEST_CASE("errors.result_and_status") {
    Result<int> value = 42;
    REQUIRE(value.has_value());
    CHECK_EQ(*value, 42);

    Result<int> failure = std::unexpected(Error::make(ErrorCode::InvalidArgument, "bad input"));
    CHECK(!failure.has_value());
    CHECK_EQ(failure.error().code, ErrorCode::InvalidArgument);
    CHECK_EQ(failure.error().toString(), std::string("InvalidArgument: bad input"));

    Status status;
    CHECK(status.has_value());

    Status failed_status = std::unexpected(Error::make(ErrorCode::Io, "disk full"));
    CHECK(!failed_status.has_value());
    CHECK_EQ(failed_status.error().code, ErrorCode::Io);

    Result<std::string> text = std::string("aurora");
    REQUIRE(text.has_value());
    CHECK_EQ(*text, std::string("aurora"));
}
