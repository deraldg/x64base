// @dottalk.file v1
// subsystem: odbc_client
// layer: adapter
// owns: odbc_client
// project: project.x64base.runtime
// lane: odbc_client
// owner: member.derald
// status: experimental
//
// The live half of the ODBC client adapter: the driver manager calls and the
// credential store. The only translation unit that includes sql.h/sqlext.h.
// Every call goes through the wide (W) entry points, converting UTF-8 <->
// UTF-16 here, so text reaches the CLI as UTF-8 whatever the driver's code
// page (SQLWCHAR is 2 bytes on Windows and on unixODBC's default build).

#include "odbc_client/odbc_client.hpp"

#include <algorithm>
#include <utility>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>

#ifdef _WIN32
#  ifndef NOMINMAX
#    define NOMINMAX
#  endif
#  include <windows.h>
#  include <wincred.h>
#else
#  include <sys/stat.h>
#endif

#if DOTTALK_HAVE_ODBC
#  include <sql.h>
#  include <sqlext.h>
#endif

namespace fs = std::filesystem;

namespace odbc_client {

// --- UTF-8 <-> UTF-16 ------------------------------------------------------------------

namespace {

std::u16string to_utf16(const std::string& s)
{
    std::u16string out;
    out.reserve(s.size());
    std::size_t i = 0;
    while (i < s.size()) {
        const unsigned char c = static_cast<unsigned char>(s[i]);
        char32_t cp = 0xFFFD;
        std::size_t len = 1;
        if (c < 0x80) { cp = c; }
        else if ((c >> 5) == 0x6 && i + 1 < s.size()) { cp = ((c & 0x1F) << 6) | (s[i + 1] & 0x3F); len = 2; }
        else if ((c >> 4) == 0xE && i + 2 < s.size()) { cp = ((c & 0x0F) << 12) | ((s[i + 1] & 0x3F) << 6) | (s[i + 2] & 0x3F); len = 3; }
        else if ((c >> 3) == 0x1E && i + 3 < s.size()) {
            cp = ((c & 0x07) << 18) | ((s[i + 1] & 0x3F) << 12) | ((s[i + 2] & 0x3F) << 6) | (s[i + 3] & 0x3F); len = 4;
        }
        i += len;
        if (cp >= 0x10000) {
            cp -= 0x10000;
            out.push_back(static_cast<char16_t>(0xD800 + (cp >> 10)));
            out.push_back(static_cast<char16_t>(0xDC00 + (cp & 0x3FF)));
        } else {
            out.push_back(static_cast<char16_t>(cp));
        }
    }
    return out;
}

std::string to_utf8(const char16_t* s, std::size_t n)
{
    std::string out;
    out.reserve(n);
    for (std::size_t i = 0; i < n; ++i) {
        char32_t cp = s[i];
        if (cp >= 0xD800 && cp <= 0xDBFF && i + 1 < n && s[i + 1] >= 0xDC00 && s[i + 1] <= 0xDFFF) {
            cp = 0x10000 + ((cp - 0xD800) << 10) + (s[i + 1] - 0xDC00);
            ++i;
        }
        if (cp < 0x80) out.push_back(static_cast<char>(cp));
        else if (cp < 0x800) { out.push_back(static_cast<char>(0xC0 | (cp >> 6))); out.push_back(static_cast<char>(0x80 | (cp & 0x3F))); }
        else if (cp < 0x10000) {
            out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        } else {
            out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        }
    }
    return out;
}

} // namespace

#if DOTTALK_HAVE_ODBC

static_assert(sizeof(SQLWCHAR) == sizeof(char16_t),
              "the ODBC client expects 2-byte SQLWCHAR (Windows, unixODBC default build)");

namespace {

// A NUL-terminated SQLWCHAR buffer that wipes itself (connection strings may
// carry a password taken from the credential store).
struct WBuf {
    std::vector<SQLWCHAR> v;
    explicit WBuf(const std::string& s)
    {
        const std::u16string u = to_utf16(s);
        v.resize(u.size() + 1, 0);
        std::memcpy(v.data(), u.data(), u.size() * sizeof(char16_t));
    }
    ~WBuf() { volatile SQLWCHAR* p = v.data(); for (std::size_t i = 0; i < v.size(); ++i) p[i] = 0; }
    SQLWCHAR* p() { return v.data(); }
};

std::string from_w(const SQLWCHAR* s, std::size_t n)
{
    return to_utf8(reinterpret_cast<const char16_t*>(s), n);
}

std::string from_w(const SQLWCHAR* s)
{
    std::size_t n = 0;
    while (s[n]) ++n;
    return from_w(s, n);
}

std::string diag(SQLSMALLINT type, SQLHANDLE h)
{
    std::string out;
    for (SQLSMALLINT rec = 1; rec <= 5; ++rec) {
        SQLWCHAR state[6] = {0};
        SQLWCHAR msg[1024] = {0};
        SQLINTEGER native = 0;
        SQLSMALLINT len = 0;
        const SQLRETURN r = SQLGetDiagRecW(type, h, rec, state, &native, msg,
                                           static_cast<SQLSMALLINT>(sizeof(msg) / sizeof(msg[0])), &len);
        if (r != SQL_SUCCESS && r != SQL_SUCCESS_WITH_INFO) break;
        if (!out.empty()) out += " | ";
        out += "[" + from_w(state) + "] " + from_w(msg);
    }
    return out.empty() ? std::string("the driver gave no diagnostic") : out;
}

bool ok(SQLRETURN r) { return r == SQL_SUCCESS || r == SQL_SUCCESS_WITH_INFO; }

SQLHENV shared_env(std::string& err)
{
    static SQLHENV env = SQL_NULL_HENV;
    static std::string env_err;
    static bool tried = false;
    if (!tried) {
        tried = true;
        if (!ok(SQLAllocHandle(SQL_HANDLE_ENV, SQL_NULL_HANDLE, &env))) {
            env = SQL_NULL_HENV;
            env_err = "the ODBC driver manager could not allocate an environment";
        } else if (!ok(SQLSetEnvAttr(env, SQL_ATTR_ODBC_VERSION, reinterpret_cast<SQLPOINTER>(SQL_OV_ODBC3), 0))) {
            env_err = "the ODBC driver manager refused ODBC 3: " + diag(SQL_HANDLE_ENV, env);
            SQLFreeHandle(SQL_HANDLE_ENV, env);
            env = SQL_NULL_HENV;
        }
    }
    if (env == SQL_NULL_HENV) err = env_err;
    return env;
}

struct Stmt {
    SQLHSTMT h{SQL_NULL_HSTMT};
    ~Stmt()
    {
        if (h != SQL_NULL_HSTMT) {
            SQLFreeStmt(h, SQL_CLOSE);
            SQLFreeHandle(SQL_HANDLE_STMT, h);
        }
    }
};

// Reads one column of the current row as UTF-8 (or 0x-hex for binary).
bool get_cell(SQLHSTMT st, SQLUSMALLINT col, bool binary, Cell& cell, std::string& err)
{
    cell = Cell{};
    if (binary) {
        static const char* hex = "0123456789ABCDEF";
        unsigned char buf[4096];
        bool any = false;
        for (;;) {
            SQLLEN ind = 0;
            const SQLRETURN r = SQLGetData(st, col, SQL_C_BINARY, buf, sizeof(buf), &ind);
            if (r == SQL_NO_DATA) break;
            if (!ok(r)) { err = diag(SQL_HANDLE_STMT, st); return false; }
            if (ind == SQL_NULL_DATA) { cell.null = true; return true; }
            if (!any) { cell.text = "0x"; any = true; }
            const std::size_t got = (r == SQL_SUCCESS_WITH_INFO || ind == SQL_NO_TOTAL || ind > static_cast<SQLLEN>(sizeof(buf)))
                                        ? sizeof(buf) : static_cast<std::size_t>(ind);
            for (std::size_t i = 0; i < got; ++i) { cell.text += hex[buf[i] >> 4]; cell.text += hex[buf[i] & 0xF]; }
            if (r == SQL_SUCCESS) break;
        }
        return true;
    }
    SQLWCHAR buf[2048];
    std::u16string acc;
    for (;;) {
        SQLLEN ind = 0;
        const SQLRETURN r = SQLGetData(st, col, SQL_C_WCHAR, buf, sizeof(buf), &ind);
        if (r == SQL_NO_DATA) break;
        if (!ok(r)) { err = diag(SQL_HANDLE_STMT, st); return false; }
        if (ind == SQL_NULL_DATA) { cell.null = true; return true; }
        const std::size_t cap = sizeof(buf) / sizeof(SQLWCHAR) - 1;
        std::size_t chars;
        if (r == SQL_SUCCESS_WITH_INFO || ind == SQL_NO_TOTAL || ind / static_cast<SQLLEN>(sizeof(SQLWCHAR)) > static_cast<SQLLEN>(cap))
            chars = cap;
        else
            chars = static_cast<std::size_t>(ind) / sizeof(SQLWCHAR);
        acc.append(reinterpret_cast<const char16_t*>(buf), chars);
        if (r == SQL_SUCCESS) break;
    }
    cell.text = to_utf8(acc.data(), acc.size());
    return true;
}

bool is_binary_type(SQLSMALLINT t)
{
    return t == SQL_BINARY || t == SQL_VARBINARY || t == SQL_LONGVARBINARY;
}

std::string get_info(SQLHDBC dbc, SQLUSMALLINT what)
{
    SQLWCHAR buf[512] = {0};
    SQLSMALLINT len = 0;
    if (!ok(SQLGetInfoW(dbc, what, buf, sizeof(buf), &len))) return {};
    return from_w(buf);
}

long long to_ll(const Cell& c)
{
    if (c.null || c.text.empty()) return 0;
    char* end = nullptr;
    return std::strtoll(c.text.c_str(), &end, 10);
}

} // namespace

bool available() { return true; }

std::string driver_manager_name()
{
#ifdef _WIN32
    return "Windows ODBC Driver Manager (odbc32)";
#else
    return "unixODBC";
#endif
}

bool list_drivers(std::vector<DriverEntry>& out, std::string& err)
{
    out.clear();
    SQLHENV env = shared_env(err);
    if (env == SQL_NULL_HENV) return false;
    SQLUSMALLINT dir = SQL_FETCH_FIRST;
    for (;;) {
        SQLWCHAR desc[512] = {0};
        SQLWCHAR attrs[4096] = {0};
        SQLSMALLINT dlen = 0, alen = 0;
        const SQLRETURN r = SQLDriversW(env, dir, desc, static_cast<SQLSMALLINT>(sizeof(desc) / sizeof(desc[0])), &dlen,
                                        attrs, static_cast<SQLSMALLINT>(sizeof(attrs) / sizeof(attrs[0])), &alen);
        if (r == SQL_NO_DATA) break;
        if (!ok(r)) { err = diag(SQL_HANDLE_ENV, env); return false; }
        DriverEntry e;
        e.name = from_w(desc);
        // attributes: "k=v\0k=v\0\0"
        std::size_t i = 0;
        const std::size_t cap = sizeof(attrs) / sizeof(attrs[0]);
        while (i < cap && attrs[i]) {
            std::size_t j = i;
            while (j < cap && attrs[j]) ++j;
            if (!e.attributes.empty()) e.attributes += "; ";
            e.attributes += from_w(attrs + i, j - i);
            i = j + 1;
        }
        out.push_back(std::move(e));
        dir = SQL_FETCH_NEXT;
    }
    return true;
}

bool list_dsns(std::vector<DsnEntry>& out, std::string& err)
{
    out.clear();
    SQLHENV env = shared_env(err);
    if (env == SQL_NULL_HENV) return false;
    for (int pass = 0; pass < 2; ++pass) {
        SQLUSMALLINT dir = pass == 0 ? SQL_FETCH_FIRST_USER : SQL_FETCH_FIRST_SYSTEM;
        for (;;) {
            SQLWCHAR name[SQL_MAX_DSN_LENGTH + 1] = {0};
            SQLWCHAR desc[512] = {0};
            SQLSMALLINT nlen = 0, dlen = 0;
            const SQLRETURN r = SQLDataSourcesW(env, dir, name, static_cast<SQLSMALLINT>(sizeof(name) / sizeof(name[0])), &nlen,
                                                desc, static_cast<SQLSMALLINT>(sizeof(desc) / sizeof(desc[0])), &dlen);
            if (r == SQL_NO_DATA) break;
            if (!ok(r)) { err = diag(SQL_HANDLE_ENV, env); return false; }
            out.push_back(DsnEntry{from_w(name), from_w(desc), pass == 1});
            dir = SQL_FETCH_NEXT;
        }
    }
    return true;
}

struct Connection::Impl {
    SQLHDBC dbc{SQL_NULL_HDBC};
    bool connected{false};
    std::string dbms, dbms_ver, drv, drv_ver;
    std::string quote;   // SQL_IDENTIFIER_QUOTE_CHAR (" " = none)
    bool ro{false};
};

Connection::Connection() : impl_(new Impl) {}
Connection::~Connection() { close(); }

bool Connection::is_open() const noexcept { return impl_->connected; }

bool Connection::open(const std::string& conn, std::string& err)
{
    close();
    SQLHENV env = shared_env(err);
    if (env == SQL_NULL_HENV) return false;
    if (!ok(SQLAllocHandle(SQL_HANDLE_DBC, env, &impl_->dbc))) {
        err = "could not allocate a connection: " + diag(SQL_HANDLE_ENV, env);
        impl_->dbc = SQL_NULL_HDBC;
        return false;
    }
    // OC-c, first enforcement: ask for read-only before connecting. A driver
    // may ignore it; Connection::query() enforces it again regardless.
    SQLSetConnectAttrW(impl_->dbc, SQL_ATTR_ACCESS_MODE, reinterpret_cast<SQLPOINTER>(SQL_MODE_READ_ONLY), 0);
    SQLSetConnectAttrW(impl_->dbc, SQL_ATTR_LOGIN_TIMEOUT, reinterpret_cast<SQLPOINTER>(static_cast<SQLULEN>(15)), 0);

    WBuf in(conn);
    SQLWCHAR outbuf[2048] = {0};
    SQLSMALLINT outlen = 0;
    const SQLRETURN r = SQLDriverConnectW(impl_->dbc, nullptr, in.p(), SQL_NTS, outbuf,
                                          static_cast<SQLSMALLINT>(sizeof(outbuf) / sizeof(outbuf[0])), &outlen,
                                          SQL_DRIVER_NOPROMPT);
    // The completed string may echo the password: wipe it, never keep it.
    { volatile SQLWCHAR* p = outbuf; for (std::size_t i = 0; i < sizeof(outbuf) / sizeof(outbuf[0]); ++i) p[i] = 0; }
    if (!ok(r)) {
        err = diag(SQL_HANDLE_DBC, impl_->dbc);
        SQLFreeHandle(SQL_HANDLE_DBC, impl_->dbc);
        impl_->dbc = SQL_NULL_HDBC;
        return false;
    }
    impl_->connected = true;
    impl_->dbms = get_info(impl_->dbc, SQL_DBMS_NAME);
    impl_->dbms_ver = get_info(impl_->dbc, SQL_DBMS_VER);
    impl_->drv = get_info(impl_->dbc, SQL_DRIVER_NAME);
    impl_->drv_ver = get_info(impl_->dbc, SQL_DRIVER_VER);
    impl_->quote = get_info(impl_->dbc, SQL_IDENTIFIER_QUOTE_CHAR);
    SQLUINTEGER mode = SQL_MODE_READ_WRITE;
    SQLINTEGER len = 0;
    if (ok(SQLGetConnectAttrW(impl_->dbc, SQL_ATTR_ACCESS_MODE, &mode, sizeof(mode), &len)))
        impl_->ro = (mode == SQL_MODE_READ_ONLY);
    return true;
}

void Connection::close() noexcept
{
    if (!impl_) return;
    if (impl_->dbc != SQL_NULL_HDBC) {
        if (impl_->connected) SQLDisconnect(impl_->dbc);
        SQLFreeHandle(SQL_HANDLE_DBC, impl_->dbc);
    }
    impl_->dbc = SQL_NULL_HDBC;
    impl_->connected = false;
}

std::string Connection::dbms_name() const { return impl_->dbms; }
std::string Connection::dbms_version() const { return impl_->dbms_ver; }
std::string Connection::driver_name() const { return impl_->drv; }
std::string Connection::driver_version() const { return impl_->drv_ver; }
bool Connection::driver_reports_read_only() const { return impl_->ro; }

namespace {

bool new_stmt(SQLHDBC dbc, Stmt& s, std::string& err)
{
    if (!ok(SQLAllocHandle(SQL_HANDLE_STMT, dbc, &s.h))) {
        err = "could not allocate a statement: " + diag(SQL_HANDLE_DBC, dbc);
        s.h = SQL_NULL_HSTMT;
        return false;
    }
    return true;
}

bool fetch_text_rows(SQLHSTMT st, std::vector<std::vector<Cell>>& rows, SQLUSMALLINT ncols, std::string& err)
{
    for (;;) {
        const SQLRETURN r = SQLFetch(st);
        if (r == SQL_NO_DATA) return true;
        if (!ok(r)) { err = diag(SQL_HANDLE_STMT, st); return false; }
        std::vector<Cell> row(ncols);
        for (SQLUSMALLINT c = 1; c <= ncols; ++c)
            if (!get_cell(st, c, false, row[c - 1], err)) return false;
        rows.push_back(std::move(row));
    }
}

} // namespace

bool Connection::tables(const std::string& schema, const std::string& pattern,
                        std::vector<TableEntry>& out, std::string& err)
{
    out.clear();
    if (!impl_->connected) { err = "not connected"; return false; }
    Stmt s;
    if (!new_stmt(impl_->dbc, s, err)) return false;
    WBuf ws(schema), wp(pattern.empty() ? std::string("%") : pattern);
    const SQLRETURN r = SQLTablesW(s.h, nullptr, 0, schema.empty() ? nullptr : ws.p(), schema.empty() ? 0 : SQL_NTS,
                                   wp.p(), SQL_NTS, nullptr, 0);
    if (!ok(r)) { err = diag(SQL_HANDLE_STMT, s.h); return false; }
    std::vector<std::vector<Cell>> rows;
    if (!fetch_text_rows(s.h, rows, 4, err)) return false;
    for (auto& row : rows)
        out.push_back(TableEntry{row[0].text, row[1].text, row[2].text, row[3].text});
    return true;
}

bool Connection::columns(const std::string& schema, const std::string& table,
                         std::vector<ColumnEntry>& out, std::string& err)
{
    out.clear();
    if (!impl_->connected) { err = "not connected"; return false; }
    Stmt s;
    if (!new_stmt(impl_->dbc, s, err)) return false;
    WBuf ws(schema), wt(table), wc("%");
    const SQLRETURN r = SQLColumnsW(s.h, nullptr, 0, schema.empty() ? nullptr : ws.p(), schema.empty() ? 0 : SQL_NTS,
                                    wt.p(), SQL_NTS, wc.p(), SQL_NTS);
    if (!ok(r)) { err = diag(SQL_HANDLE_STMT, s.h); return false; }
    std::vector<std::vector<Cell>> rows;
    if (!fetch_text_rows(s.h, rows, 11, err)) return false;
    for (auto& row : rows) {
        ColumnEntry c;
        c.table = row[2].text;
        c.name = row[3].text;
        c.sql_type = static_cast<int>(to_ll(row[4]));
        c.type_name = row[5].text;
        c.size = to_ll(row[6]);
        c.digits = static_cast<int>(to_ll(row[8]));
        c.nullable = row[10].null ? 2 : static_cast<int>(to_ll(row[10]));
        out.push_back(std::move(c));
    }
    return true;
}

bool Connection::primary_keys(const std::string& schema, const std::string& table,
                              std::vector<std::string>& out, std::string& err)
{
    out.clear();
    if (!impl_->connected) { err = "not connected"; return false; }
    Stmt s;
    if (!new_stmt(impl_->dbc, s, err)) return false;
    WBuf ws(schema), wt(table);
    const SQLRETURN r = SQLPrimaryKeysW(s.h, nullptr, 0, schema.empty() ? nullptr : ws.p(), schema.empty() ? 0 : SQL_NTS,
                                        wt.p(), SQL_NTS);
    if (!ok(r)) { err = diag(SQL_HANDLE_STMT, s.h); return false; }
    std::vector<std::vector<Cell>> rows;
    if (!fetch_text_rows(s.h, rows, 6, err)) return false;
    std::vector<std::pair<long long, std::string>> keyed;
    for (auto& row : rows) keyed.emplace_back(to_ll(row[4]), row[3].text);
    std::sort(keyed.begin(), keyed.end());
    for (auto& k : keyed) out.push_back(k.second);
    return true;
}

bool Connection::indexes(const std::string& schema, const std::string& table,
                         std::vector<IndexEntry>& out, std::string& err)
{
    out.clear();
    if (!impl_->connected) { err = "not connected"; return false; }
    Stmt s;
    if (!new_stmt(impl_->dbc, s, err)) return false;
    WBuf ws(schema), wt(table);
    const SQLRETURN r = SQLStatisticsW(s.h, nullptr, 0, schema.empty() ? nullptr : ws.p(), schema.empty() ? 0 : SQL_NTS,
                                       wt.p(), SQL_NTS, SQL_INDEX_ALL, SQL_QUICK);
    if (!ok(r)) { err = diag(SQL_HANDLE_STMT, s.h); return false; }
    std::vector<std::vector<Cell>> rows;
    if (!fetch_text_rows(s.h, rows, 9, err)) return false;
    // 4 NON_UNIQUE, 6 INDEX_NAME, 7 TYPE, 8 ORDINAL_POSITION, 9 COLUMN_NAME
    std::vector<std::pair<std::string, std::vector<std::pair<long long, std::string>>>> grouped;
    std::vector<bool> uniq;
    for (auto& row : rows) {
        if (to_ll(row[6]) == SQL_TABLE_STAT || row[5].null || row[8].null) continue;
        std::size_t i = 0;
        while (i < grouped.size() && grouped[i].first != row[5].text) ++i;
        if (i == grouped.size()) {
            grouped.push_back({row[5].text, {}});
            uniq.push_back(!row[3].null && to_ll(row[3]) == 0);
        }
        grouped[i].second.emplace_back(to_ll(row[7]), row[8].text);
    }
    for (std::size_t i = 0; i < grouped.size(); ++i) {
        auto cols = grouped[i].second;
        std::sort(cols.begin(), cols.end());
        IndexEntry e;
        e.name = grouped[i].first;
        e.unique = uniq[i];
        for (auto& c : cols) e.columns.push_back(c.second);
        out.push_back(std::move(e));
    }
    return true;
}

std::string Connection::quote_identifier(const std::string& name, std::string& err) const
{
    std::string q = impl_->quote;
    if (q == " ") q.clear();
    std::string close = q == "[" ? std::string("]") : q;
    std::string out;
    std::size_t start = 0;
    for (;;) {
        const std::size_t dot = name.find('.', start);
        const std::string part = name.substr(start, dot == std::string::npos ? std::string::npos : dot - start);
        if (part.empty()) { err = "empty name part in '" + name + "'"; return {}; }
        if (!q.empty() && (part.find(q) != std::string::npos || part.find(close) != std::string::npos)) {
            err = "the name '" + name + "' holds the driver's quote character " + q;
            return {};
        }
        if (!out.empty()) out += ".";
        out += q.empty() ? part : q + part + close;
        if (dot == std::string::npos) break;
        start = dot + 1;
    }
    return out;
}

bool Connection::query(const std::string& sql, std::size_t max_rows,
                       const std::function<void(const std::vector<Column>&)>& on_columns,
                       const std::function<void(const Row&)>& on_row,
                       bool& truncated, std::string& err)
{
    truncated = false;
    if (!impl_->connected) { err = "not connected"; return false; }
    // OC-c, second enforcement: our own check, whatever the driver allows.
    std::string why;
    if (!read_only_statement(sql, why)) { err = "refused (read-only): " + why; return false; }
    Stmt s;
    if (!new_stmt(impl_->dbc, s, err)) return false;
    WBuf w(sql);
    SQLRETURN r = SQLExecDirectW(s.h, w.p(), SQL_NTS);
    if (r == SQL_NO_DATA) { err = "the statement returned no result set"; return false; }
    if (!ok(r)) { err = diag(SQL_HANDLE_STMT, s.h); return false; }
    SQLSMALLINT ncols = 0;
    if (!ok(SQLNumResultCols(s.h, &ncols))) { err = diag(SQL_HANDLE_STMT, s.h); return false; }
    if (ncols <= 0) { err = "the statement returned no result set"; return false; }
    std::vector<Column> cols(static_cast<std::size_t>(ncols));
    for (SQLSMALLINT c = 1; c <= ncols; ++c) {
        SQLWCHAR name[256] = {0};
        SQLSMALLINT nlen = 0, type = 0, digits = 0, nullable = SQL_NULLABLE_UNKNOWN;
        SQLULEN size = 0;
        if (!ok(SQLDescribeColW(s.h, static_cast<SQLUSMALLINT>(c), name, static_cast<SQLSMALLINT>(sizeof(name) / sizeof(name[0])),
                                &nlen, &type, &size, &digits, &nullable))) {
            err = diag(SQL_HANDLE_STMT, s.h);
            return false;
        }
        Column& col = cols[static_cast<std::size_t>(c - 1)];
        col.name = from_w(name);
        col.sql_type = type;
        col.size = static_cast<long long>(size);
        col.digits = digits;
        col.nullable = nullable == SQL_NO_NULLS ? 0 : nullable == SQL_NULLABLE ? 1 : 2;
        SQLWCHAR tname[128] = {0};
        SQLSMALLINT tlen = 0;
        if (ok(SQLColAttributeW(s.h, static_cast<SQLUSMALLINT>(c), SQL_DESC_TYPE_NAME, tname, sizeof(tname), &tlen, nullptr)))
            col.type_name = from_w(tname);
    }
    if (on_columns) on_columns(cols);
    std::size_t count = 0;
    for (;;) {
        r = SQLFetch(s.h);
        if (r == SQL_NO_DATA) break;
        if (!ok(r)) { err = diag(SQL_HANDLE_STMT, s.h); return false; }
        if (max_rows != 0 && count >= max_rows) { truncated = true; break; }
        Row row(cols.size());
        for (std::size_t c = 0; c < cols.size(); ++c) {
            if (!get_cell(s.h, static_cast<SQLUSMALLINT>(c + 1), is_binary_type(static_cast<SQLSMALLINT>(cols[c].sql_type)), row[c], err))
                return false;
            // ".000000" from some drivers (ours included) reads as 0.000000 (C1).
            if (!row[c].null && is_numeric_sql_type(cols[c].sql_type)) row[c].text = tidy_number_text(row[c].text);
        }
        if (on_row) on_row(row);
        ++count;
    }
    return true;
}

#else // !DOTTALK_HAVE_ODBC

namespace {
const char* kNoDm =
#ifdef _WIN32
    "this build has no ODBC driver manager (odbc32 was not linked)";
#else
    "this build has no ODBC driver manager (install unixODBC's development files, e.g. unixodbc-dev, and rebuild)";
#endif
} // namespace

bool available() { return false; }
std::string driver_manager_name() { return kNoDm; }
bool list_drivers(std::vector<DriverEntry>& out, std::string& err) { out.clear(); err = kNoDm; return false; }
bool list_dsns(std::vector<DsnEntry>& out, std::string& err) { out.clear(); err = kNoDm; return false; }

struct Connection::Impl {};
Connection::Connection() : impl_(new Impl) {}
Connection::~Connection() = default;
bool Connection::open(const std::string&, std::string& err) { err = kNoDm; return false; }
void Connection::close() noexcept {}
bool Connection::is_open() const noexcept { return false; }
std::string Connection::dbms_name() const { return {}; }
std::string Connection::dbms_version() const { return {}; }
std::string Connection::driver_name() const { return {}; }
std::string Connection::driver_version() const { return {}; }
bool Connection::driver_reports_read_only() const { return false; }
bool Connection::tables(const std::string&, const std::string&, std::vector<TableEntry>& out, std::string& err)
{ out.clear(); err = kNoDm; return false; }
bool Connection::columns(const std::string&, const std::string&, std::vector<ColumnEntry>& out, std::string& err)
{ out.clear(); err = kNoDm; return false; }
bool Connection::primary_keys(const std::string&, const std::string&, std::vector<std::string>& out, std::string& err)
{ out.clear(); err = kNoDm; return false; }
bool Connection::indexes(const std::string&, const std::string&, std::vector<IndexEntry>& out, std::string& err)
{ out.clear(); err = kNoDm; return false; }
std::string Connection::quote_identifier(const std::string&, std::string& err) const { err = kNoDm; return {}; }
bool Connection::query(const std::string&, std::size_t, const std::function<void(const std::vector<Column>&)>&,
                       const std::function<void(const Row&)>&, bool& truncated, std::string& err)
{ truncated = false; err = kNoDm; return false; }

#endif // DOTTALK_HAVE_ODBC

// --- credential store ------------------------------------------------------------------

#ifdef _WIN32

namespace {
std::wstring cred_target_w(const std::string& target)
{
    const std::u16string u = to_utf16("x64base odbc " + target);
    return std::wstring(u.begin(), u.end());
}
std::string last_error_text(const char* what)
{
    return std::string(what) + " failed (Windows error " + std::to_string(::GetLastError()) + ")";
}
} // namespace

std::string cred_store_name() { return "Windows Credential Manager (generic credentials named \"x64base odbc <target>\")"; }

bool cred_save(const std::string& target, const std::string& user, const std::string& secret, std::string& err)
{
    if (!valid_cred_target(target)) { err = "bad target name"; return false; }
    std::wstring t = cred_target_w(target);
    const std::u16string u16 = to_utf16(user);
    std::wstring u(u16.begin(), u16.end());
    CREDENTIALW c{};
    c.Type = CRED_TYPE_GENERIC;
    c.TargetName = &t[0];
    c.UserName = u.empty() ? nullptr : &u[0];
    c.CredentialBlobSize = static_cast<DWORD>(secret.size());
    c.CredentialBlob = reinterpret_cast<LPBYTE>(const_cast<char*>(secret.data()));
    c.Persist = CRED_PERSIST_LOCAL_MACHINE;
    if (!::CredWriteW(&c, 0)) { err = last_error_text("CredWrite"); return false; }
    return true;
}

bool cred_load(const std::string& target, std::string& user, std::string& secret, std::string& err)
{
    user.clear();
    secret.clear();
    if (!valid_cred_target(target)) { err = "bad target name"; return false; }
    const std::wstring t = cred_target_w(target);
    PCREDENTIALW c = nullptr;
    if (!::CredReadW(t.c_str(), CRED_TYPE_GENERIC, 0, &c)) {
        err = ::GetLastError() == ERROR_NOT_FOUND ? "no stored credential named " + target + " -- run ODBC CRED SET " + target
                                                  : last_error_text("CredRead");
        return false;
    }
    if (c->UserName) {
        std::size_t n = 0;
        while (c->UserName[n]) ++n;
        user = to_utf8(reinterpret_cast<const char16_t*>(c->UserName), n);
    }
    secret.assign(reinterpret_cast<const char*>(c->CredentialBlob), c->CredentialBlobSize);
    ::SecureZeroMemory(c->CredentialBlob, c->CredentialBlobSize);
    ::CredFree(c);
    return true;
}

bool cred_delete(const std::string& target, std::string& err)
{
    if (!valid_cred_target(target)) { err = "bad target name"; return false; }
    const std::wstring t = cred_target_w(target);
    if (!::CredDeleteW(t.c_str(), CRED_TYPE_GENERIC, 0)) {
        err = ::GetLastError() == ERROR_NOT_FOUND ? "no stored credential named " + target : last_error_text("CredDelete");
        return false;
    }
    return true;
}

bool cred_list(std::vector<std::string>& targets, std::string& err)
{
    targets.clear();
    DWORD count = 0;
    PCREDENTIALW* creds = nullptr;
    if (!::CredEnumerateW(L"x64base odbc *", 0, &count, &creds)) {
        if (::GetLastError() == ERROR_NOT_FOUND) return true;
        err = last_error_text("CredEnumerate");
        return false;
    }
    for (DWORD i = 0; i < count; ++i) {
        std::size_t n = 0;
        while (creds[i]->TargetName[n]) ++n;
        std::string name = to_utf8(reinterpret_cast<const char16_t*>(creds[i]->TargetName), n);
        const std::string prefix = "x64base odbc ";
        if (name.rfind(prefix, 0) == 0) targets.push_back(name.substr(prefix.size()));
    }
    ::CredFree(creds);
    return true;
}

#else // file store, mode 0600

namespace {
fs::path cred_dir()
{
    if (const char* s = std::getenv("X64BASE_ODBC_STATE"); s && *s) return fs::path(s) / "creds";
    const char* h = std::getenv("HOME");
    return fs::path(h ? h : ".") / ".local" / "share" / "x64base" / "odbc" / "creds";
}
} // namespace

std::string cred_store_name() { return "file store " + cred_dir().string() + " (mode 0600; no OS keyring on this platform yet)"; }

bool cred_save(const std::string& target, const std::string& user, const std::string& secret, std::string& err)
{
    if (!valid_cred_target(target)) { err = "bad target name"; return false; }
    std::error_code ec;
    fs::create_directories(cred_dir(), ec);
    ::chmod(cred_dir().c_str(), S_IRWXU);
    const fs::path path = cred_dir() / (target + ".cred");
    const fs::path tmp = path.string() + ".tmp";
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        if (!out) { err = "cannot write " + tmp.string(); return false; }
        ::chmod(tmp.c_str(), S_IRUSR | S_IWUSR);
        out << user << "\n" << secret;
        if (!out) { err = "cannot write " + tmp.string(); return false; }
    }
    fs::rename(tmp, path, ec);
    if (ec) { err = "cannot replace " + path.string() + ": " + ec.message(); return false; }
    return true;
}

bool cred_load(const std::string& target, std::string& user, std::string& secret, std::string& err)
{
    user.clear();
    secret.clear();
    if (!valid_cred_target(target)) { err = "bad target name"; return false; }
    const fs::path path = cred_dir() / (target + ".cred");
    std::ifstream in(path, std::ios::binary);
    if (!in) { err = "no stored credential named " + target + " -- run ODBC CRED SET " + target; return false; }
    std::getline(in, user);
    std::ostringstream rest;
    rest << in.rdbuf();
    secret = rest.str();
    return true;
}

bool cred_delete(const std::string& target, std::string& err)
{
    if (!valid_cred_target(target)) { err = "bad target name"; return false; }
    std::error_code ec;
    if (!fs::remove(cred_dir() / (target + ".cred"), ec)) {
        err = ec ? ec.message() : "no stored credential named " + target;
        return false;
    }
    return true;
}

bool cred_list(std::vector<std::string>& targets, std::string& err)
{
    targets.clear();
    std::error_code ec;
    if (!fs::exists(cred_dir(), ec)) return true;
    for (const auto& e : fs::directory_iterator(cred_dir(), ec)) {
        if (e.path().extension() == ".cred") targets.push_back(e.path().stem().string());
    }
    if (ec) { err = ec.message(); return false; }
    return true;
}

#endif

} // namespace odbc_client
