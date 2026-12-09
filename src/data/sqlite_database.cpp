// Aurora UI: SQLite wrapper loaded dynamically from winsqlite3.dll.
module;

#include <windows.h>

module aurora.data;

import std;
import aurora.core;

namespace aurora {

namespace {

constexpr int kSqliteOk = 0;
constexpr int kSqliteRow = 100;
constexpr int kSqliteDone = 101;

struct SqliteApi {
    HMODULE module = nullptr;
    int (*open)(const char*, void**) = nullptr;
    int (*close)(void*) = nullptr;
    int (*exec)(void*, const char*, int (*)(void*, int, char**, char**), void*, char**) = nullptr;
    int (*prepare)(void*, const char*, int, void**, const char**) = nullptr;
    int (*step)(void*) = nullptr;
    int (*finalize)(void*) = nullptr;
    const char* (*errmsg)(void*) = nullptr;
    const unsigned char* (*column_text)(void*, int) = nullptr;
    int (*column_bytes)(void*, int) = nullptr;
    int (*column_count)(void*) = nullptr;
    int (*changes)(void*) = nullptr;
    std::int64_t (*last_insert_rowid)(void*) = nullptr;
    void (*free_memory)(void*) = nullptr;
};

const SqliteApi& sqliteApi() {
    static const SqliteApi api = [] {
        SqliteApi loaded;
        loaded.module = ::LoadLibraryW(L"winsqlite3.dll");
        if (loaded.module == nullptr) {
            return loaded;
        }
        const auto load = [&](const char* name) {
            return ::GetProcAddress(loaded.module, name);
        };
        loaded.open = reinterpret_cast<int (*)(const char*, void**)>(load("sqlite3_open"));
        loaded.close = reinterpret_cast<int (*)(void*)>(load("sqlite3_close"));
        loaded.exec = reinterpret_cast<int (*)(void*, const char*, int (*)(void*, int, char**, char**),
                                              void*, char**)>(load("sqlite3_exec"));
        loaded.prepare = reinterpret_cast<int (*)(void*, const char*, int, void**, const char**)>(load("sqlite3_prepare_v2"));
        loaded.step = reinterpret_cast<int (*)(void*)>(load("sqlite3_step"));
        loaded.finalize = reinterpret_cast<int (*)(void*)>(load("sqlite3_finalize"));
        loaded.errmsg = reinterpret_cast<const char* (*)(void*)>(load("sqlite3_errmsg"));
        loaded.column_text = reinterpret_cast<const unsigned char* (*)(void*, int)>(load("sqlite3_column_text"));
        loaded.column_bytes = reinterpret_cast<int (*)(void*, int)>(load("sqlite3_column_bytes"));
        loaded.column_count = reinterpret_cast<int (*)(void*)>(load("sqlite3_column_count"));
        loaded.changes = reinterpret_cast<int (*)(void*)>(load("sqlite3_changes"));
        loaded.last_insert_rowid = reinterpret_cast<std::int64_t (*)(void*)>(load("sqlite3_last_insert_rowid"));
        loaded.free_memory = reinterpret_cast<void (*)(void*)>(load("sqlite3_free"));
        return loaded;
    }();
    return api;
}

bool apiReady(const SqliteApi& api) {
    return api.open != nullptr && api.close != nullptr && api.exec != nullptr &&
           api.prepare != nullptr && api.step != nullptr && api.finalize != nullptr &&
           api.errmsg != nullptr && api.column_text != nullptr && api.column_count != nullptr;
}

}  // namespace

SqliteDatabase::SqliteDatabase() = default;

SqliteDatabase::~SqliteDatabase() {
    close();
}

bool SqliteDatabase::open(std::string path) {
    close();
    const SqliteApi& api = sqliteApi();
    if (!apiReady(api)) {
        return false;
    }
    void* database = nullptr;
    if (api.open(path.c_str(), &database) != kSqliteOk || database == nullptr) {
        if (database != nullptr) {
            api.close(database);
        }
        return false;
    }
    database_ = database;
    return true;
}

void SqliteDatabase::close() {
    const SqliteApi& api = sqliteApi();
    if (database_ != nullptr && api.close != nullptr) {
        api.close(database_);
    }
    database_ = nullptr;
}

std::string SqliteDatabase::lastError() const {
    const SqliteApi& api = sqliteApi();
    if (database_ == nullptr || api.errmsg == nullptr) {
        return {};
    }
    const char* message = api.errmsg(database_);
    return message != nullptr ? message : std::string{};
}

Result<SqlResult> SqliteDatabase::execute(std::string_view sql) {
    const SqliteApi& api = sqliteApi();
    if (database_ == nullptr) {
        return std::unexpected(Error::make(ErrorCode::InvalidArgument, "database is not open"));
    }
    char* error_message = nullptr;
    const std::string statement(sql);
    const int result = api.exec(database_, statement.c_str(), nullptr, nullptr, &error_message);
    if (result != kSqliteOk) {
        std::string message = error_message != nullptr ? error_message : lastError();
        if (error_message != nullptr && api.free_memory != nullptr) {
            api.free_memory(error_message);
        }
        return std::unexpected(Error::make(ErrorCode::Io, std::move(message)));
    }
    SqlResult summary;
    summary.changes = api.changes != nullptr ? api.changes(database_) : 0;
    summary.last_insert_rowid = api.last_insert_rowid != nullptr ? api.last_insert_rowid(database_) : 0;
    return summary;
}

Result<std::vector<std::vector<std::string>>> SqliteDatabase::query(std::string_view sql) {
    const SqliteApi& api = sqliteApi();
    if (database_ == nullptr) {
        return std::unexpected(Error::make(ErrorCode::InvalidArgument, "database is not open"));
    }
    void* statement = nullptr;
    const std::string text(sql);
    if (api.prepare(database_, text.c_str(), -1, &statement, nullptr) != kSqliteOk) {
        return std::unexpected(Error::make(ErrorCode::InvalidFormat, lastError()));
    }
    std::vector<std::vector<std::string>> rows;
    int step = api.step(statement);
    while (step == kSqliteRow) {
        const int columns = api.column_count(statement);
        std::vector<std::string> row;
        row.reserve(static_cast<std::size_t>(columns));
        for (int column = 0; column < columns; ++column) {
            const unsigned char* value = api.column_text(statement, column);
            if (value == nullptr) {
                row.emplace_back();
                continue;
            }
            const int bytes = api.column_bytes != nullptr ? api.column_bytes(statement, column) : 0;
            row.emplace_back(reinterpret_cast<const char*>(value),
                             static_cast<std::size_t>(std::max(0, bytes)));
        }
        rows.push_back(std::move(row));
        step = api.step(statement);
    }
    if (step != kSqliteDone) {
        const std::string message = lastError();
        api.finalize(statement);
        return std::unexpected(Error::make(ErrorCode::Io, message));
    }
    api.finalize(statement);
    return rows;
}

}  // namespace aurora
