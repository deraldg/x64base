// @dottalk.file v1
// subsystem: duckdb
// layer: adapter
// owns: DuckDB adapter: run-time loading of the DuckDB library, open/close, capped text queries, statements
// project: project.x64base.runtime
// lane: duckdb_optional
// owner: member.derald
// status: experimental

// src/duckdb/duckdb_adapter.cpp -- see include/duckdb/duckdb_adapter.hpp.

#include "duckdb/duckdb_adapter.hpp"

#ifndef DOTTALK_DUCKDB_AVAILABLE
#define DOTTALK_DUCKDB_AVAILABLE 0
#endif

#include <cstdlib>
#include <filesystem>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <dlfcn.h>
#include <unistd.h>
#if defined(__APPLE__)
#include <mach-o/dyld.h>
#endif
#endif

#if DOTTALK_DUCKDB_AVAILABLE
// Only the types and the function SIGNATURES are used (decltype below). No
// function is called by name, so nothing here needs an import library.
#define DUCKDB_API_NO_DEPRECATED 1
#include "third_party/duckdb/duckdb.h"
#endif

namespace fs = std::filesystem;

namespace dottalk::duckdb {

std::string quote_ident(const std::string& name)
{
    std::string out = "\"";
    for (char c : name) { if (c == '"') out += '"'; out += c; }
    return out + "\"";
}

std::string quote_literal(const std::string& value)
{
    std::string out = "'";
    for (char c : value) { if (c == '\'') out += '\''; out += c; }
    return out + "'";
}

namespace {

constexpr const char* library_file_name()
{
#if defined(_WIN32)
    return "duckdb.dll";
#elif defined(__APPLE__)
    return "libduckdb.dylib";
#else
    return "libduckdb.so";
#endif
}

std::string utf8(const fs::path& p)
{
    const auto s = p.u8string();
    return std::string(reinterpret_cast<const char*>(s.data()), s.size());
}

fs::path program_dir()
{
#if defined(_WIN32)
    std::wstring buf(MAX_PATH, L'\0');
    DWORD len = ::GetModuleFileNameW(nullptr, buf.data(), static_cast<DWORD>(buf.size()));
    while (len == buf.size()) {
        buf.resize(buf.size() * 2);
        len = ::GetModuleFileNameW(nullptr, buf.data(), static_cast<DWORD>(buf.size()));
    }
    buf.resize(len);
    return fs::path(buf).parent_path();
#elif defined(__APPLE__)
    std::uint32_t size = 0;
    _NSGetExecutablePath(nullptr, &size);
    std::string buf(size, '\0');
    if (_NSGetExecutablePath(buf.data(), &size) != 0) return {};
    return fs::path(buf.c_str()).parent_path();
#else
    std::error_code ec;
    const fs::path exe = fs::read_symlink("/proc/self/exe", ec);
    return ec ? fs::path{} : exe.parent_path();
#endif
}

} // namespace

std::string expected_library_file()
{
    return utf8(program_dir() / library_file_name());
}

#if !DOTTALK_DUCKDB_AVAILABLE

namespace {
constexpr const char* kNotBuilt = "this build was made without DuckDB (DOTTALK_WITH_DUCKDB=OFF)";
}

bool built_in() noexcept { return false; }
bool load_library(std::string& err) { err = kNotBuilt; return false; }
bool library_loaded() noexcept { return false; }
std::string library_path() { return {}; }
std::string library_version() { return {}; }
bool open(DuckDb&, const std::string&, const OpenOptions&, std::string& err) { err = kNotBuilt; return false; }
void close(DuckDb&) noexcept {}
bool is_open(const DuckDb&) noexcept { return false; }
bool select_text(DuckDb&, const std::string&, std::size_t, TextResult&, std::string& err) { err = kNotBuilt; return false; }
bool exec(DuckDb&, const std::string&, std::uint64_t&, std::string& err) { err = kNotBuilt; return false; }

#else

namespace {

// Every DuckDB function this adapter calls. All are in DuckDB's stable C API
// and none is marked deprecated in the vendored header.
#define DOTTALK_DUCKDB_FUNCTIONS(X)     \
    X(duckdb_library_version)           \
    X(duckdb_create_config)             \
    X(duckdb_set_config)                \
    X(duckdb_destroy_config)            \
    X(duckdb_open_ext)                  \
    X(duckdb_close)                     \
    X(duckdb_connect)                   \
    X(duckdb_disconnect)                \
    X(duckdb_free)                      \
    X(duckdb_extract_statements)        \
    X(duckdb_extract_statements_error)  \
    X(duckdb_prepare_extracted_statement) \
    X(duckdb_destroy_extracted)         \
    X(duckdb_prepare_error)             \
    X(duckdb_prepared_statement_type)   \
    X(duckdb_destroy_prepare)           \
    X(duckdb_execute_prepared)          \
    X(duckdb_query)                     \
    X(duckdb_result_error)              \
    X(duckdb_destroy_result)            \
    X(duckdb_rows_changed)              \
    X(duckdb_column_count)              \
    X(duckdb_column_name)               \
    X(duckdb_column_type)               \
    X(duckdb_fetch_chunk)               \
    X(duckdb_destroy_data_chunk)        \
    X(duckdb_data_chunk_get_size)       \
    X(duckdb_data_chunk_get_vector)     \
    X(duckdb_vector_get_data)           \
    X(duckdb_vector_get_validity)       \
    X(duckdb_validity_row_is_valid)     \
    X(duckdb_string_t_length)           \
    X(duckdb_string_t_data)

struct Api {
#define X(fn) decltype(&::fn) fn{nullptr};
    DOTTALK_DUCKDB_FUNCTIONS(X)
#undef X
    void* module{nullptr};
    std::string path;
    std::string version;
};

Api& api()
{
    // Never unloaded and never destroyed: DuckDB owns threads, and a database
    // held by a static object is closed through this table at process exit.
    static Api& a = *new Api;
    return a;
}

void* symbol(void* module, const char* name)
{
#if defined(_WIN32)
    return reinterpret_cast<void*>(::GetProcAddress(static_cast<HMODULE>(module), name));
#else
    return ::dlsym(module, name);
#endif
}

void unload(void* module)
{
#if defined(_WIN32)
    ::FreeLibrary(static_cast<HMODULE>(module));
#else
    ::dlclose(module);
#endif
}

// Load one file by full path. On Windows its dependencies come from the
// library's own folder and the system folders, never the current directory.
void* open_module(const fs::path& file, std::string& why)
{
#if defined(_WIN32)
    // A damaged or wrong file must be an error line, not a "Bad Image" message
    // box: with nobody there to click it, the program would wait forever.
    DWORD old_mode = 0;
    const BOOL mode_set = ::SetThreadErrorMode(SEM_FAILCRITICALERRORS | SEM_NOOPENFILEERRORBOX, &old_mode);
    HMODULE m = ::LoadLibraryExW(file.c_str(), nullptr,
                                 LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
    const DWORD code = m ? 0 : ::GetLastError();
    if (mode_set) ::SetThreadErrorMode(old_mode, nullptr);
    if (code == ERROR_BAD_EXE_FORMAT) why = "it is damaged or not a 64-bit Windows library (Windows error 193)";
    else if (!m) why = "Windows error " + std::to_string(code);
    return m;
#else
    void* m = ::dlopen(file.c_str(), RTLD_NOW | RTLD_LOCAL);
    if (!m) { const char* e = ::dlerror(); why = e ? e : "unknown error"; }
    return m;
#endif
}

bool bind_module(void* module, const std::string& from, std::string& err)
{
    Api a;
    a.module = module;
#define X(fn)                                                                       \
    a.fn = reinterpret_cast<decltype(a.fn)>(symbol(module, #fn));                   \
    if (!a.fn) { err = from + " has no " #fn " (is it DuckDB " + std::string(kPinnedVersion) + " or later?)"; unload(module); return false; }
    DOTTALK_DUCKDB_FUNCTIONS(X)
#undef X
    a.path = from;
    const char* v = a.duckdb_library_version();
    a.version = v ? v : "";
    api() = a;
    return true;
}

duckdb_connection conn(const DuckDb& db) { return static_cast<duckdb_connection>(db.connection); }

std::string text_or(const char* s, const char* fallback) { return s && *s ? s : fallback; }

struct Result {
    duckdb_result r{};
    ~Result() { api().duckdb_destroy_result(&r); }
};

struct Prepared {
    duckdb_prepared_statement p{nullptr};
    ~Prepared() { if (p) api().duckdb_destroy_prepare(&p); }
};

struct Extracted {
    duckdb_extracted_statements s{nullptr};
    idx_t count{0};
    ~Extracted() { if (s) api().duckdb_destroy_extracted(&s); }

    bool parse(DuckDb& db, const std::string& sql, std::string& err)
    {
        count = api().duckdb_extract_statements(conn(db), sql.c_str(), &s);
        if (count == 0) err = text_or(api().duckdb_extract_statements_error(s), "no SQL statement found");
        return count != 0;
    }
};

bool prepare(DuckDb& db, Extracted& ex, idx_t i, Prepared& out, std::string& err)
{
    if (api().duckdb_prepare_extracted_statement(conn(db), ex.s, i, &out.p) == DuckDBSuccess) return true;
    err = text_or(api().duckdb_prepare_error(out.p), "the statement could not be prepared");
    return false;
}

bool is_extension_statement(duckdb_statement_type t)
{
    return t == DUCKDB_STATEMENT_TYPE_LOAD || t == DUCKDB_STATEMENT_TYPE_EXTENSION ||
           t == DUCKDB_STATEMENT_TYPE_UPDATE_EXTENSIONS;
}

} // namespace

bool built_in() noexcept { return true; }
bool library_loaded() noexcept { return api().module != nullptr; }
std::string library_path() { return api().path; }
std::string library_version() { return api().version; }

bool load_library(std::string& err)
{
    if (library_loaded()) return true;

    std::string why;
    // An explicit choice is final: if it fails, say so instead of quietly
    // loading a different copy.
#if defined(_WIN32)
    const wchar_t* chosen = ::_wgetenv(L"DOTTALK_DUCKDB_LIB");
#else
    const char* chosen = std::getenv("DOTTALK_DUCKDB_LIB");
#endif
    if (chosen && *chosen) {
        const fs::path file(chosen);
        if (!file.is_absolute()) {
            err = "DOTTALK_DUCKDB_LIB must be a full path; it is " + utf8(file);
            return false;
        }
        if (void* m = open_module(file, why)) return bind_module(m, utf8(file), err);
        err = "DOTTALK_DUCKDB_LIB names " + utf8(file) + ", which did not load: " + why;
        return false;
    }

    const fs::path beside = program_dir() / library_file_name();
    std::error_code ec;
    if (fs::exists(beside, ec)) {
        if (void* m = open_module(beside, why)) return bind_module(m, utf8(beside), err);
        err = utf8(beside) + " did not load: " + why;
        return false;
    }
#if !defined(_WIN32)
    if (void* m = open_module(library_file_name(), why))
        return bind_module(m, std::string(library_file_name()) + " (system library)", err);
#endif
    err = "the DuckDB library is not installed (looked for " + utf8(beside) + ")";
    return false;
}

bool is_open(const DuckDb& db) noexcept { return db.connection != nullptr; }

void close(DuckDb& db) noexcept
{
    if (db.connection) {
        auto c = static_cast<duckdb_connection>(db.connection);
        api().duckdb_disconnect(&c);
    }
    if (db.database) {
        auto d = static_cast<duckdb_database>(db.database);
        api().duckdb_close(&d);
    }
    db = {};
}

bool open(DuckDb& db, const std::string& path, const OpenOptions& opt, std::string& err)
{
    if (!load_library(err)) return false;
    close(db);
    Api& a = api();

    duckdb_config cfg = nullptr;
    if (a.duckdb_create_config(&cfg) != DuckDBSuccess) {
        if (cfg) a.duckdb_destroy_config(&cfg);
        err = "DuckDB could not create a configuration";
        return false;
    }

    const auto set = [&](const char* name, const std::string& value) {
        if (a.duckdb_set_config(cfg, name, value.c_str()) == DuckDBSuccess) return true;
        err = std::string("this DuckDB does not accept the setting ") + name;
        return false;
    };
    // No network and no foreign code from this command. An extension somebody
    // installed with DuckDB's own shell is out of reach as well: a statement
    // such as ATTACH 'postgres:...' loads an installed extension by itself, so
    // the extension folder points at one of our own that is never created.
    bool ok = set("access_mode", opt.read_only ? "READ_ONLY" : "AUTOMATIC") &&
              set("autoinstall_known_extensions", "false") &&
              set("autoload_known_extensions", "false") &&
              set("allow_community_extensions", "false") &&
              set("allow_unsigned_extensions", "false") &&
              set("allow_persistent_secrets", "false") &&
              set("extension_directory", utf8(program_dir() / "duckdb_extensions_off")) &&
              set("allowed_configs", "['memory_limit','threads','TimeZone','preserve_insertion_order','default_null_order','default_order']");
    if (ok && opt.memory_limit_bytes) {
        ok = set("memory_limit", std::to_string(opt.memory_limit_bytes / (1024 * 1024)) + "MiB");
    }

    duckdb_database d = nullptr;
    if (ok) {
        char* msg = nullptr;
        ok = a.duckdb_open_ext(path.c_str(), &d, cfg, &msg) == DuckDBSuccess;
        if (!ok) err = text_or(msg, "DuckDB could not open the database");
        if (msg) a.duckdb_free(msg);
    }
    a.duckdb_destroy_config(&cfg);
    if (!ok) { if (d) a.duckdb_close(&d); return false; }
    db.database = d;

    duckdb_connection c = nullptr;
    if (a.duckdb_connect(d, &c) != DuckDBSuccess) {
        err = "DuckDB opened the database but refused a connection";
        close(db);
        return false;
    }
    db.connection = c;

    Result r;
    if (a.duckdb_query(c, "SET lock_configuration = true", &r.r) != DuckDBSuccess) {
        err = text_or(a.duckdb_result_error(&r.r), "DuckDB refused to lock its configuration");
        close(db);
        return false;
    }
    return true;
}

bool select_text(DuckDb& db, const std::string& sql, std::size_t max_rows, TextResult& out, std::string& err)
{
    out = {};
    if (!is_open(db)) { err = "no DuckDB database is open"; return false; }
    Api& a = api();

    // The statement as typed goes first, alone: it must parse, be the only one
    // and be row-returning, and its own error positions reach the user.
    std::string body;
    {
        Extracted ex;
        if (!ex.parse(db, sql, err)) return false;
        if (ex.count != 1) { err = "one statement at a time"; return false; }
        Prepared p;
        if (!prepare(db, ex, 0, p, err)) return false;
        if (a.duckdb_prepared_statement_type(p.p) != DUCKDB_STATEMENT_TYPE_SELECT) {
            err = "not a row-returning query";
            return false;
        }
        body = sql;
        while (!body.empty() && (body.back() == ';' || body.back() == ' ' || body.back() == '\t' ||
                                 body.back() == '\r' || body.back() == '\n')) body.pop_back();
    }

    // DuckDB itself turns every type into text, and reads no more rows than
    // are shown (one extra tells us there were more). The newline ends a
    // trailing "--" comment. A column name that appears twice is made unique
    // by DuckDB ("a", "a_1").
    const std::string wrapped = "SELECT CAST(COLUMNS(*) AS VARCHAR) FROM (" + body + "\n) LIMIT " +
                                std::to_string(max_rows + 1);
    Result res;
    if (a.duckdb_query(conn(db), wrapped.c_str(), &res.r) != DuckDBSuccess) {
        err = text_or(a.duckdb_result_error(&res.r), "the query failed");
        return false;
    }

    const idx_t ncol = a.duckdb_column_count(&res.r);
    for (idx_t c = 0; c < ncol; ++c) {
        if (a.duckdb_column_type(&res.r, c) != DUCKDB_TYPE_VARCHAR) {
            err = "DuckDB returned a column that is not text";   // cannot happen with the cast above
            return false;
        }
        out.cols.push_back(text_or(a.duckdb_column_name(&res.r, c), ""));
    }

    while (duckdb_data_chunk chunk = a.duckdb_fetch_chunk(res.r)) {
        const idx_t n = a.duckdb_data_chunk_get_size(chunk);
        const std::size_t base = out.rows.size();
        out.rows.resize(base + n, Row(ncol));
        for (idx_t c = 0; c < ncol; ++c) {
            duckdb_vector v = a.duckdb_data_chunk_get_vector(chunk, c);
            auto* data = static_cast<duckdb_string_t*>(a.duckdb_vector_get_data(v));
            std::uint64_t* valid = a.duckdb_vector_get_validity(v);
            for (idx_t r = 0; r < n; ++r) {
                if (valid && !a.duckdb_validity_row_is_valid(valid, r)) continue;
                Cell& cell = out.rows[base + r][c];
                cell.is_null = false;
                cell.text.assign(a.duckdb_string_t_data(&data[r]), a.duckdb_string_t_length(data[r]));
            }
        }
        a.duckdb_destroy_data_chunk(&chunk);
    }
    if (out.rows.size() > max_rows) {
        out.truncated = true;
        out.rows.resize(max_rows);
    }
    return true;
}

bool exec(DuckDb& db, const std::string& sql, std::uint64_t& rows_changed, std::string& err)
{
    rows_changed = 0;
    if (!is_open(db)) { err = "no DuckDB database is open"; return false; }
    Api& a = api();

    Extracted ex;
    if (!ex.parse(db, sql, err)) return false;

    // A later statement may use a table an earlier one creates, so it cannot
    // be prepared up front. Each is prepared, checked and run in turn.
    for (idx_t i = 0; i < ex.count; ++i) {
        Prepared p;
        std::string why;
        bool ok = prepare(db, ex, i, p, why);
        if (ok && is_extension_statement(a.duckdb_prepared_statement_type(p.p))) {
            why = "extensions are off in DotTalk++ (they are code from the network)";
            ok = false;
        }
        if (ok) {
            Result r;
            ok = a.duckdb_execute_prepared(p.p, &r.r) == DuckDBSuccess;
            if (ok) rows_changed = a.duckdb_rows_changed(&r.r);
            else why = text_or(a.duckdb_result_error(&r.r), "the statement failed");
        }
        if (!ok) {
            err = why;
            if (ex.count > 1) {
                err += "\n  (statement " + std::to_string(i + 1) + " of " + std::to_string(ex.count) +
                       (i ? "; the ones before it were run)" : "; nothing was run)");
            }
            return false;
        }
    }
    return true;
}

#endif

} // namespace dottalk::duckdb
