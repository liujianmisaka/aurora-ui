#include <windows.h>

import std;
import aurora;

#include "aurora_test.inc"
#include "../src/document/atomic_save.inc"

namespace {
struct Scratch {
    std::filesystem::path directory = std::filesystem::current_path() /
        std::format("save-test-{}-{}", ::GetCurrentProcessId(), ::GetTickCount64());
    Scratch() {
        if (!std::filesystem::create_directory(directory)) {
            throw std::runtime_error("cannot create private save directory");
        }
    }
    ~Scratch() {
        std::error_code error;
        std::filesystem::remove(directory / "existing.txt", error);
        std::filesystem::remove(directory, error);
    }
};
}  // namespace

TEST_CASE("document.p18.failed_replace_preserves_original") {
    Scratch scratch;
    const auto file = scratch.directory / "existing.txt";
    aurora::Document doc("Editing");
    doc.setFilePath(scratch.directory / "original.txt");
    doc.setContent("replacement");
    std::ofstream(file, std::ios::binary) << "original";
    // Allow writes but withhold delete sharing. In-place truncation would succeed.
    HANDLE hold = ::CreateFileW(file.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    REQUIRE(hold != INVALID_HANDLE_VALUE);
    const auto result = doc.saveAs(file);
    ::CloseHandle(hold);
    CHECK(!result.has_value());
    CHECK(doc.isModified());
    CHECK(doc.filePath() == scratch.directory / "original.txt");
    aurora::Document check;
    REQUIRE(check.loadFrom(file).has_value());
    CHECK_EQ(check.content(), std::string("original"));
    CHECK_EQ(std::distance(std::filesystem::directory_iterator(scratch.directory),
                           std::filesystem::directory_iterator{}), 1);
    REQUIRE(doc.saveAs(file).has_value());
    CHECK(!doc.isModified());
    CHECK(doc.filePath() == file);
    REQUIRE(check.loadFrom(file).has_value());
    CHECK_EQ(check.content(), std::string("replacement"));
}

TEST_CASE("document.p18.write_close_and_replace_errors") {
    Scratch scratch;
    const auto file = scratch.directory / "existing.txt";
    std::ofstream(file, std::ios::binary) << "preserved";
    for (int stage = 0; stage < 3; ++stage) {
        SaveOperations ops;
        if (stage == 0) {
            ops.write = [](HANDLE, LPCVOID, DWORD, LPDWORD, LPOVERLAPPED) -> BOOL { return FALSE; };
        } else if (stage == 1) {
            ops.close = [](HANDLE handle) -> BOOL {
                ::CloseHandle(handle);
                return FALSE;
            };
        } else {
            ops.replace = [](LPCWSTR, LPCWSTR, DWORD) -> BOOL { return FALSE; };
        }
        CHECK(!saveAtomically(file, "edited", ops).has_value());
        aurora::Document check;
        REQUIRE(check.loadFrom(file).has_value());
        CHECK_EQ(check.content(), std::string("preserved"));
        CHECK_EQ(std::distance(std::filesystem::directory_iterator(scratch.directory),
                               std::filesystem::directory_iterator{}), 1);
    }
}

TEST_CASE("designer.p32.locked_form_preserves_file_draft_and_undo") {
    Scratch scratch;
    const auto path = scratch.directory / "existing.txt";
    const std::string original = "panel name=root vendor=kept\n  button name=ok onClick=apply text=@{field}\n";
    std::ofstream(path, std::ios::binary) << original;
    auto parsed = aurora::UiResource::load(path);
    REQUIRE(parsed.has_value());
    aurora::UiDesigner model(std::move(*parsed));
    REQUIRE(model.setAttribute({}, "title", "Edited").has_value());
    HANDLE hold = ::CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    REQUIRE(hold != INVALID_HANDLE_VALUE);
    const auto saved = model.save(path);
    ::CloseHandle(hold);
    CHECK(!saved.has_value());
    aurora::Document file;
    REQUIRE(file.loadFrom(path).has_value());
    CHECK_EQ(file.content(), original);
    CHECK(model.resource().root().attribute("title") == "Edited");
    REQUIRE(model.undo());
    REQUIRE(model.redo());
    REQUIRE(model.save(path).has_value());
    auto reopened = aurora::UiResource::load(path);
    REQUIRE(reopened.has_value());
    CHECK_EQ(aurora::UiResource::serialize(reopened->root()), aurora::UiResource::serialize(model.resource().root()));
    CHECK_EQ(std::distance(std::filesystem::directory_iterator(scratch.directory),
                           std::filesystem::directory_iterator{}), 1);
}
