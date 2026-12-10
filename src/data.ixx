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

using SqlRow = std::vector<std::string>;
using SqlRows = std::vector<SqlRow>;

// Database driver abstraction. SQLite is the built-in implementation; future
// drivers can implement the same contract without changing application code.
class SqlDatabase {
public:
    virtual ~SqlDatabase() = default;

    SqlDatabase(const SqlDatabase&) = delete;
    SqlDatabase& operator=(const SqlDatabase&) = delete;

    [[nodiscard]] virtual std::string_view driver() const noexcept = 0;
    virtual bool open(std::string path) = 0;
    virtual void close() = 0;
    [[nodiscard]] virtual bool isOpen() const noexcept = 0;

    virtual Result<SqlResult> execute(std::string_view sql) = 0;
    virtual Result<SqlRows> query(std::string_view sql) = 0;
    [[nodiscard]] virtual std::string lastError() const = 0;

protected:
    SqlDatabase() = default;
};

// Thin SQLite wrapper over the Windows-provided winsqlite3.dll. Values are
// returned as UTF-8 strings; NULL becomes an empty string.
class SqliteDatabase final : public SqlDatabase {
public:
    SqliteDatabase();
    ~SqliteDatabase() override;

    SqliteDatabase(const SqliteDatabase&) = delete;
    SqliteDatabase& operator=(const SqliteDatabase&) = delete;

    [[nodiscard]] std::string_view driver() const noexcept override { return "sqlite"; }
    bool open(std::string path) override;
    void close() override;
    [[nodiscard]] bool isOpen() const noexcept override { return database_ != nullptr; }

    Result<SqlResult> execute(std::string_view sql) override;
    Result<SqlRows> query(std::string_view sql) override;
    [[nodiscard]] std::string lastError() const override;

private:
    void* database_ = nullptr;
};

}  // namespace aurora
}

