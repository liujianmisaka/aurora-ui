// Aurora UI module partition: SQL/data layer.
export module aurora.data;

import std;
import aurora.core;

export {
namespace aurora {

struct SqlResult {
    int changes = 0;
    std::int64_t last_insert_rowid = 0;
};

// Thin SQLite wrapper over the Windows-provided winsqlite3.dll. Values are
// returned as UTF-8 strings; NULL becomes an empty string.
class SqliteDatabase {
public:
    SqliteDatabase();
    ~SqliteDatabase();

    SqliteDatabase(const SqliteDatabase&) = delete;
    SqliteDatabase& operator=(const SqliteDatabase&) = delete;

    bool open(std::string path);
    void close();
    [[nodiscard]] bool isOpen() const noexcept { return database_ != nullptr; }

    Result<SqlResult> execute(std::string_view sql);
    Result<std::vector<std::vector<std::string>>> query(std::string_view sql);
    [[nodiscard]] std::string lastError() const;

private:
    void* database_ = nullptr;
};

}  // namespace aurora
}

