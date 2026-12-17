// @dottalk.file v1
// subsystem: sqlite
// layer: helper
// owns: SQLite adapter: text query calls (SQLITE, BIBLETALK, ERP), read-only and read-write opens, typed cells, bound statements, IMMEDIATE transactions, identifier quoting
// project: project.x64base.runtime
// lane: AIF-206
// owner: member.derald
// status: supported

// src/sqlite/sqlite_adapter.cpp
#include "sqlite/sqlite_adapter.hpp"

#include <cstddef>
#include <string>
#include <utility>
#include <vector>

// Keep sqlite3 out of the header.
#if defined(DOTTALK_SQLITE_AVAILABLE) && DOTTALK_SQLITE_AVAILABLE
  #include <sqlite3.h>
#endif

namespace dottalk::sqlite {

const char* cell_kind_name(CellKind k) noexcept {
    switch (k) {
    case CellKind::Null:    return "NULL";
    case CellKind::Integer: return "INTEGER";
    case CellKind::Real:    return "REAL";
    case CellKind::Text:    return "TEXT";
    case CellKind::Blob:    return "BLOB";
    }
    return "?";
}

Cell Cell::integer(long long v) {
    Cell c; c.kind = CellKind::Integer; c.i = v; c.text = std::to_string(v); return c;
}
Cell Cell::real(double v) {
    Cell c; c.kind = CellKind::Real; c.r = v; return c;
}
Cell Cell::text_value(std::string v) {
    Cell c; c.kind = CellKind::Text; c.text = std::move(v); return c;
}
Cell Cell::blob(std::string bytes) {
    Cell c; c.kind = CellKind::Blob; c.text = std::move(bytes); return c;
}

std::string sqlite_quote_ident(const std::string& name) {
    std::string out;
    out.reserve(name.size() + 2);
    out += '"';
    for (char ch : name) {
        if (ch == '"') out += '"';
        out += ch;
    }
    out += '"';
    return out;
}

#if defined(DOTTALK_SQLITE_AVAILABLE) && DOTTALK_SQLITE_AVAILABLE

static inline sqlite3* dbh(const SqliteDb& db) noexcept {
    return reinterpret_cast<sqlite3*>(db.handle);
}

static inline void set_err(std::string& err, sqlite3* db, int rc, const char* prefix) {
    const char* msg = db ? sqlite3_errmsg(db) : "(no sqlite handle)";
    err.clear();
    err += prefix;
    err += " rc=";
    err += std::to_string(rc);
    err += ": ";
    err += (msg ? msg : "(null)");
}

std::string sqlite_version() {
    return std::string(sqlite3_libversion());
}

bool sqlite_is_open(const SqliteDb& db) noexcept {
    return db.handle != nullptr;
}

bool sqlite_open(SqliteDb& db, const std::string& path, std::string& err) {
    // Close any existing db first.
    sqlite_close(db);

    sqlite3* h = nullptr;
    const int rc = sqlite3_open_v2(
        path.c_str(),
        &h,
        SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE,
        nullptr
    );

    if (rc != SQLITE_OK) {
        set_err(err, h, rc, "sqlite_open");
        if (h) sqlite3_close(h);
        return false;
    }

    db.handle = h;
    err.clear();
    return true;
}

void sqlite_close(SqliteDb& db) noexcept {
    if (db.handle) {
        sqlite3_close(dbh(db));
        db.handle = nullptr;
    }
}

bool sqlite_exec(SqliteDb& db, const std::string& sql, std::string& err) {
    sqlite3* h = dbh(db);
    if (!h) {
        err = "sqlite_exec: database is not open";
        return false;
    }

    char* errmsg = nullptr;
    const int rc = sqlite3_exec(h, sql.c_str(), nullptr, nullptr, &errmsg);
    if (rc != SQLITE_OK) {
        if (errmsg) {
            err = std::string("sqlite_exec rc=") + std::to_string(rc) + ": " + errmsg;
            sqlite3_free(errmsg);
        } else {
            set_err(err, h, rc, "sqlite_exec");
        }
        return false;
    }

    if (errmsg) sqlite3_free(errmsg);
    err.clear();
    return true;
}

bool sqlite_query_cols(
    SqliteDb& db,
    const std::string& sql,
    const std::function<void(const Cols&, const Row&)>& on_row,
    std::string& err
) {
    sqlite3* h = dbh(db);
    if (!h) {
        err = "sqlite_query: database is not open";
        return false;
    }

    sqlite3_stmt* stmt = nullptr;
    const int rc_prep = sqlite3_prepare_v2(h, sql.c_str(), -1, &stmt, nullptr);
    if (rc_prep != SQLITE_OK) {
        set_err(err, h, rc_prep, "sqlite_query prepare");
        if (stmt) sqlite3_finalize(stmt);
        return false;
    }

    const int ncol = sqlite3_column_count(stmt);
    Cols cols;
    cols.reserve(static_cast<size_t>(ncol));
    for (int i = 0; i < ncol; ++i) {
        const char* cn = sqlite3_column_name(stmt, i);
        cols.emplace_back(cn ? cn : "");
    }

    for (;;) {
        const int rc_step = sqlite3_step(stmt);
        if (rc_step == SQLITE_ROW) {
            Row row;
            row.reserve(static_cast<size_t>(ncol));
            for (int i = 0; i < ncol; ++i) {
                // Convert every column to text for now.
                const unsigned char* txt = sqlite3_column_text(stmt, i);
                row.emplace_back(txt ? reinterpret_cast<const char*>(txt) : "");
            }
            on_row(cols, row);
            continue;
        }

        if (rc_step == SQLITE_DONE) {
            break;
        }

        // Error
        set_err(err, h, rc_step, "sqlite_query step");
        sqlite3_finalize(stmt);
        return false;
    }

    sqlite3_finalize(stmt);
    err.clear();
    return true;
}

bool sqlite_query(
    SqliteDb& db,
    const std::string& sql,
    const std::function<void(const Row&)>& on_row,
    std::string& err
) {
    return sqlite_query_cols(db, sql,
        [&](const Cols&, const Row& r) {
            on_row(r);
        },
        err
    );
}

bool sqlite_open_mode(SqliteDb& db, const std::string& path, OpenMode mode,
                      std::string& err) {
    sqlite_close(db);
    int flags = 0;
    switch (mode) {
    case OpenMode::ReadOnly:        flags = SQLITE_OPEN_READONLY; break;
    case OpenMode::ReadWrite:       flags = SQLITE_OPEN_READWRITE; break;
    case OpenMode::ReadWriteCreate: flags = SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE; break;
    }
    sqlite3* h = nullptr;
    const int rc = sqlite3_open_v2(path.c_str(), &h, flags, nullptr);
    if (rc != SQLITE_OK) {
        set_err(err, h, rc, "sqlite_open");
        if (h) sqlite3_close(h);
        return false;
    }
    db.handle = h;
    err.clear();
    return true;
}

static bool bind_one(sqlite3* h, sqlite3_stmt* st, int idx, const Cell& v,
                     std::string& err) {
    int rc = SQLITE_OK;
    switch (v.kind) {
    case CellKind::Null:
        rc = sqlite3_bind_null(st, idx); break;
    case CellKind::Integer:
        rc = sqlite3_bind_int64(st, idx, static_cast<sqlite3_int64>(v.i)); break;
    case CellKind::Real:
        rc = sqlite3_bind_double(st, idx, v.r); break;
    case CellKind::Text:
        rc = sqlite3_bind_text64(st, idx, v.text.data(),
                                 static_cast<sqlite3_uint64>(v.text.size()),
                                 SQLITE_TRANSIENT, SQLITE_UTF8);
        break;
    case CellKind::Blob:
        rc = sqlite3_bind_blob64(st, idx, v.text.data(),
                                 static_cast<sqlite3_uint64>(v.text.size()),
                                 SQLITE_TRANSIENT);
        break;
    }
    if (rc != SQLITE_OK) {
        set_err(err, h, rc, ("sqlite bind ?" + std::to_string(idx)).c_str());
        return false;
    }
    return true;
}

static bool bind_all(sqlite3* h, sqlite3_stmt* st, const std::vector<Cell>& values,
                     std::string& err) {
    const int want = sqlite3_bind_parameter_count(st);
    if (static_cast<int>(values.size()) != want) {
        err = "sqlite bind: statement has " + std::to_string(want) +
              " parameter(s), " + std::to_string(values.size()) + " value(s) given";
        return false;
    }
    for (int i = 0; i < want; ++i) {
        if (!bind_one(h, st, i + 1, values[static_cast<std::size_t>(i)], err)) return false;
    }
    return true;
}

static Cell read_cell(sqlite3_stmt* st, int i) {
    Cell c;
    switch (sqlite3_column_type(st, i)) {
    case SQLITE_INTEGER:
        c.kind = CellKind::Integer;
        c.i = static_cast<long long>(sqlite3_column_int64(st, i));
        c.text = std::to_string(c.i);
        break;
    case SQLITE_FLOAT: {
        c.kind = CellKind::Real;
        c.r = sqlite3_column_double(st, i);
        // Ask for the text form after the double: the conversion is cached
        // on the value and does not change its storage class.
        const unsigned char* t = sqlite3_column_text(st, i);
        const int n = sqlite3_column_bytes(st, i);
        if (t) c.text.assign(reinterpret_cast<const char*>(t), static_cast<std::size_t>(n));
        break;
    }
    case SQLITE_TEXT: {
        c.kind = CellKind::Text;
        const unsigned char* t = sqlite3_column_text(st, i);
        const int n = sqlite3_column_bytes(st, i);
        if (t) c.text.assign(reinterpret_cast<const char*>(t), static_cast<std::size_t>(n));
        break;
    }
    case SQLITE_BLOB: {
        c.kind = CellKind::Blob;
        const void* b = sqlite3_column_blob(st, i);
        const int n = sqlite3_column_bytes(st, i);
        if (b && n > 0) c.text.assign(static_cast<const char*>(b), static_cast<std::size_t>(n));
        break;
    }
    default:
        c.kind = CellKind::Null;
        break;
    }
    return c;
}

bool sqlite_query_typed(
    SqliteDb& db,
    const std::string& sql,
    const std::vector<Cell>& params,
    const std::function<bool(const TypedCols&, const TypedRow&)>& on_row,
    std::string& err)
{
    sqlite3* h = dbh(db);
    if (!h) { err = "sqlite_query: database is not open"; return false; }

    sqlite3_stmt* st = nullptr;
    const int rc_prep = sqlite3_prepare_v2(h, sql.c_str(), -1, &st, nullptr);
    if (rc_prep != SQLITE_OK || !st) {
        if (rc_prep != SQLITE_OK) set_err(err, h, rc_prep, "sqlite_query prepare");
        else err = "sqlite_query prepare: empty statement";
        if (st) sqlite3_finalize(st);
        return false;
    }
    if (!bind_all(h, st, params, err)) { sqlite3_finalize(st); return false; }

    const int ncol = sqlite3_column_count(st);
    TypedCols cols;
    cols.reserve(static_cast<std::size_t>(ncol));
    for (int i = 0; i < ncol; ++i) {
        const char* cn = sqlite3_column_name(st, i);
        const char* dt = sqlite3_column_decltype(st, i);
        cols.push_back(ColumnInfo{cn ? cn : "", dt ? dt : ""});
    }

    TypedRow row;
    for (;;) {
        const int rc = sqlite3_step(st);
        if (rc == SQLITE_ROW) {
            row.clear();
            row.reserve(static_cast<std::size_t>(ncol));
            for (int i = 0; i < ncol; ++i) row.push_back(read_cell(st, i));
            if (!on_row(cols, row)) break;
            continue;
        }
        if (rc == SQLITE_DONE) break;
        set_err(err, h, rc, "sqlite_query step");
        sqlite3_finalize(st);
        return false;
    }
    sqlite3_finalize(st);
    err.clear();
    return true;
}

bool sqlite_prepare(SqliteDb& db, const std::string& sql, SqliteStmt& stmt,
                    std::string& err) {
    sqlite_finalize(stmt);
    sqlite3* h = dbh(db);
    if (!h) { err = "sqlite_prepare: database is not open"; return false; }
    sqlite3_stmt* st = nullptr;
    const int rc = sqlite3_prepare_v2(h, sql.c_str(), -1, &st, nullptr);
    if (rc != SQLITE_OK || !st) {
        if (rc != SQLITE_OK) set_err(err, h, rc, "sqlite_prepare");
        else err = "sqlite_prepare: empty statement";
        if (st) sqlite3_finalize(st);
        return false;
    }
    stmt.handle = st;
    stmt.db = h;
    err.clear();
    return true;
}

int sqlite_param_count(const SqliteStmt& stmt) noexcept {
    return stmt.handle ? sqlite3_bind_parameter_count(static_cast<sqlite3_stmt*>(stmt.handle)) : 0;
}

bool sqlite_run_bound(SqliteStmt& stmt, const std::vector<Cell>& values,
                      std::string& err) {
    auto* st = static_cast<sqlite3_stmt*>(stmt.handle);
    auto* h = static_cast<sqlite3*>(stmt.db);
    if (!st) { err = "sqlite_run: statement is not prepared"; return false; }
    bool ok = bind_all(h, st, values, err);
    if (ok) {
        const int rc = sqlite3_step(st);
        if (rc == SQLITE_ROW) {
            err = "sqlite_run: statement returned rows (use sqlite_query_typed)";
            ok = false;
        } else if (rc != SQLITE_DONE) {
            set_err(err, h, rc, "sqlite_run step");
            ok = false;
        }
    }
    sqlite3_reset(st);
    sqlite3_clear_bindings(st);
    if (ok) err.clear();
    return ok;
}

void sqlite_finalize(SqliteStmt& stmt) noexcept {
    if (stmt.handle) sqlite3_finalize(static_cast<sqlite3_stmt*>(stmt.handle));
    stmt.handle = nullptr;
    stmt.db = nullptr;
}

bool sqlite_begin(SqliteDb& db, std::string& err)    { return sqlite_exec(db, "BEGIN IMMEDIATE", err); }
bool sqlite_commit(SqliteDb& db, std::string& err)   { return sqlite_exec(db, "COMMIT", err); }
bool sqlite_rollback(SqliteDb& db, std::string& err) { return sqlite_exec(db, "ROLLBACK", err); }

#else

std::string sqlite_version() {
    return "(not linked)";
}

bool sqlite_is_open(const SqliteDb&) noexcept {
    return false;
}

bool sqlite_open(SqliteDb&, const std::string&, std::string& err) {
    err = "SQLite not available (DOTTALK_SQLITE_AVAILABLE=0)";
    return false;
}

void sqlite_close(SqliteDb&) noexcept {
}

bool sqlite_exec(SqliteDb&, const std::string&, std::string& err) {
    err = "SQLite not available (DOTTALK_SQLITE_AVAILABLE=0)";
    return false;
}

bool sqlite_query_cols(SqliteDb&, const std::string&, const std::function<void(const Cols&, const Row&)>&, std::string& err) {
    err = "SQLite not available (DOTTALK_SQLITE_AVAILABLE=0)";
    return false;
}

bool sqlite_query(SqliteDb&, const std::string&, const std::function<void(const Row&)>&, std::string& err) {
    err = "SQLite not available (DOTTALK_SQLITE_AVAILABLE=0)";
    return false;
}

static const char* kNoSqlite = "SQLite not available (DOTTALK_SQLITE_AVAILABLE=0)";

bool sqlite_open_mode(SqliteDb&, const std::string&, OpenMode, std::string& err) {
    err = kNoSqlite; return false;
}
bool sqlite_query_typed(SqliteDb&, const std::string&, const std::vector<Cell>&,
                        const std::function<bool(const TypedCols&, const TypedRow&)>&,
                        std::string& err) {
    err = kNoSqlite; return false;
}
bool sqlite_prepare(SqliteDb&, const std::string&, SqliteStmt&, std::string& err) {
    err = kNoSqlite; return false;
}
int sqlite_param_count(const SqliteStmt&) noexcept { return 0; }
bool sqlite_run_bound(SqliteStmt&, const std::vector<Cell>&, std::string& err) {
    err = kNoSqlite; return false;
}
void sqlite_finalize(SqliteStmt& stmt) noexcept { stmt.handle = nullptr; stmt.db = nullptr; }
bool sqlite_begin(SqliteDb&, std::string& err)    { err = kNoSqlite; return false; }
bool sqlite_commit(SqliteDb&, std::string& err)   { err = kNoSqlite; return false; }
bool sqlite_rollback(SqliteDb&, std::string& err) { err = kNoSqlite; return false; }

#endif

} // namespace dottalk::sqlite
