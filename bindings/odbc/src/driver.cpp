// @dottalk.file v1
// subsystem: bindings
// layer: driver
// owns: experimental ODBC driver ABI: connection, catalog, statements, parameters (incl. SQL_C_WCHAR), result metadata (captions, base column); Windows and unixODBC builds
// project: project.x64base.odbc
// lane: AIF-177
// owner: member.derald
// status: experimental
// @dottalk.contract X64BASE_ODBC_SPIKE_CONTRACT_V1
#ifdef _WIN32
#include <windows.h>
#endif
#include <sql.h>
#include <sqlext.h>
#include <odbcinst.h>   // WM-11: a named DSN's keys (SQLGetPrivateProfileStringW)
#include "session/session.hpp"
#include "odbc_text.hpp"   // AIF-203 L2: one UTF-16 text type, converted at the API boundary
#include "odbc_platform.hpp" // AIF-203 L2: the few OS calls (trace file, DSN keys, clock)
#include "x64base_odbc_version.hpp"   // generated: version and flavor, set in CMakeLists.txt
#include "cli/text_show.hpp"        // DQ-0243: stored C text by its table's code page
#include "cli/expr/exact_decimal.hpp" // DQ-0235: SQL_C_NUMERIC, 38 exact digits
#include "sqlsel/dml_context.hpp"   // WM-10b: byte values beside the SQL text
#include "xindex/datetime_key.hpp"  // DQ-0250: the text of a T value, read one way
#include <algorithm>
#include <cctype>
#include <climits>
#include <charconv>
#include <cmath>
#include <chrono>
#include <map>
#include <cstring>
#include <cwctype>
#include <cstdio>
#include <cwchar>
#include <limits>
#include <memory>
#include <mutex>
#include <optional>
#include <random>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

using x64text::wtext;

namespace {
// Experimental driver-specific connection attribute: 0=ERROR, 1=NULL_WITH_INFO.
constexpr SQLINTEGER X64_ATTR_BLANK_AS_NULL = 12001;
// Opt-in developer trace: API names and opaque IDs only, never input strings.
struct DriverTrace {
    const char* function;
    SQLSMALLINT type;
    SQLHANDLE id;
    void write(const char* edge) noexcept {
        if (FILE* out = x64odbc_platform::open_trace()) {
            std::fprintf(out,"%s %s type=%d id=%p\n",edge,function,type,id);
            std::fclose(out);
        }
    }
    // ODBC-013: the SQL a client actually sends (after markers are bound) and
    // what came back. A client such as Power Query writes its own SQL; this is
    // the only place that text can be seen.
    static void note(const char* label, const std::string& text) noexcept {
        if (FILE* out = x64odbc_platform::open_trace()) {
            std::fprintf(out,"  %s %s\n",label,text.c_str());
            std::fclose(out);
        }
    }
    DriverTrace(const char* f, SQLSMALLINT t, SQLHANDLE h) : function(f),type(t),id(h) { write("enter"); }
    ~DriverTrace() { write("leave"); }
};
struct Binding { SQLSMALLINT type; SQLPOINTER data; SQLLEN capacity; SQLLEN* indicator; };
// Deferred input parameter (ODBC-012): the buffers are read at execute time.
struct ParamBinding { SQLSMALLINT c_type; SQLSMALLINT sql_type; SQLULEN column_size; SQLSMALLINT digits;
                      SQLPOINTER value; SQLLEN buffer_length; SQLLEN* indicator; };
// DQ-0235 step 5: what SQLSetDescField put on one record of a statement's ARD
// or APD. SQL_C_NUMERIC is the one C type that needs it: its precision and
// scale have no place in SQLBindCol. Unset is precision 0, scale -1.
struct DescRecord { SQLSMALLINT type = SQL_C_DEFAULT; int precision = 0; int scale = -1; };
struct Handle {
    bool blank_as_null = false;
    // WM-7 (AIF-177, OW2). On a connection: the client tightened access with
    // SQL_ATTR_ACCESS_MODE = SQL_MODE_READ_ONLY. Writes need the connection
    // string's ACCESS=READWRITE AND this false.
    bool access_read_only = false;
    // WM-11: on a statement, each result column's base table (SELECT only).
    std::vector<std::string> base_tables;
    std::string text_table;   // DQ-0243: Session::last_select_text_table
    std::vector<std::string> labels;   // AIF-201 U5b: stored captions, per column ("" = none)
    // 0.3.3: h.result is a catalog result set (SQLTables, SQLColumns...),
    // whose columns carry an exact nullable flag.
    bool catalog_result = false;
    // WM-11: h.result holds only the description of a prepared SELECT that
    // has not been executed (describe_prepared); no cursor is open.
    bool described_only = false;
    // On a statement: SQLRowCount. The exact rows of the last DML; -1 after a
    // SELECT, whose count ODBC leaves unspecified.
    SQLLEN row_count = -1;
    // WM-7b (s4.2), on a connection: SQL_ATTR_AUTOCOMMIT. Kept here so it can
    // be set before connecting; handed to the session at connect.
    bool autocommit = true;
    wtext prepared_sql;
    sqlsel::QueryResult result;
    size_t next_row = 0;
    size_t current_row = static_cast<size_t>(-1);
    std::map<SQLUSMALLINT,Binding> bindings;
    std::map<SQLUSMALLINT,ParamBinding> params;
    std::map<SQLUSMALLINT,DescRecord> row_desc, param_desc;   // ARD, APD
    // WM-10b (AIF-177): data-at-execution. SQLExecute / SQLExecDirect found a
    // parameter whose indicator is SQL_DATA_AT_EXEC or SQL_LEN_DATA_AT_EXEC(n)
    // and returned SQL_NEED_DATA; SQLParamData walks those parameters in
    // order, SQLPutData appends each one's pieces here, and the last
    // SQLParamData runs the statement with them.
    bool need_data = false;
    std::string dae_sql;
    std::vector<SQLUSMALLINT> dae_params;
    size_t dae_next = 0;
    int dae_current = -1;
    std::map<SQLUSMALLINT,std::string> dae_data;
    std::map<SQLUSMALLINT,bool> dae_null;
    bool dae_running = false;   // the last SQLParamData is executing the statement
    // Statement options a general client sets (ODBC-013). Only what this
    // forward-only, single-row cursor can honour is stored.
    SQLULEN max_rows = 0;
    SQLULEN* rows_fetched = nullptr;
    SQLUSMALLINT* row_status = nullptr;
    SQLULEN retrieve_data = SQL_RD_ON;
    std::map<SQLUSMALLINT,size_t> offsets;
    std::vector<std::pair<std::string,wtext>> diagnostics;
    SQLSMALLINT type{};
    SQLHANDLE parent{};
    SQLINTEGER version{SQL_OV_ODBC3};
    SQLRETURN returned{SQL_SUCCESS};
    SQLHDESC descriptors[4]{}; // ARD, APD, IRD, IPD; owned by a statement
    std::unique_ptr<x64odbc::Session> session;
    char state[6]{};
    x64text::wch message[256]{};
};
std::recursive_mutex mutex;
std::unordered_map<SQLHANDLE, std::unique_ptr<Handle>> handles;
std::uintptr_t serial = 1;
Handle* find(SQLHANDLE h, SQLSMALLINT type) {
    auto it = handles.find(h);
    return it != handles.end() && it->second->type == type ? it->second.get() : nullptr;
}
void clear(Handle* h) { if (h) { h->state[0] = 0; h->message[0] = 0; h->diagnostics.clear(); h->returned = SQL_SUCCESS; } }
// WM-11: the environment above `h` declared SQL_OV_ODBC2.
bool odbc2_app(const Handle& h) {
    const Handle* p=&h;
    for (int depth=0; p && depth<3; ++depth) {
        if (p->type==SQL_HANDLE_ENV) return p->version==SQL_OV_ODBC2;
        auto it=handles.find(p->parent);
        p=it!=handles.end() ? it->second.get() : nullptr;
    }
    return false;
}
// WM-11: a type code as the application's ODBC version spells it. ODBC 3
// renamed the datetime types; an ODBC 2 application knows only the old codes.
SQLSMALLINT app_type(const Handle& h, SQLSMALLINT t) {
    if (!odbc2_app(h)) return t;
    switch (t) {
    case SQL_TYPE_DATE: return SQL_DATE;
    case SQL_TYPE_TIME: return SQL_TIME;
    case SQL_TYPE_TIMESTAMP: return SQL_TIMESTAMP;
    default: return t;
    }
}
SQLRETURN fail(Handle* h, const char* state, const x64text::wch* message) {
    if (!h) return SQL_INVALID_HANDLE;
    if(state[0]!='0' || state[1]!='1') {
        if(!h->diagnostics.empty() && h->diagnostics.front().first.substr(0,2)=="01") h->diagnostics.clear();
    }
    h->returned = SQL_ERROR;
    std::copy_n(state, 5, h->state); h->state[5] = 0;
    { size_t i = 0; for (; i < 255 && message[i]; ++i) h->message[i] = message[i]; std::fill(h->message + i, h->message + 256, x64text::wch{}); }
    return SQL_ERROR;
}
template<class F> SQLRETURN call(SQLHANDLE id, SQLSMALLINT type, F fn) noexcept {
    try {
        std::lock_guard<std::recursive_mutex> lock(mutex);
        auto* h = find(id, type);
        if (!h) return SQL_INVALID_HANDLE;
         clear(h);
        try { const auto result = fn(*h); if (auto* current = find(id,type)) current->returned = result; return result; }
        catch (const std::bad_alloc&) { return fail(h, "HY001", u"Memory allocation failed"); }
        catch (...) { return fail(h, "HY000", u"Internal driver failure"); }
    } catch (...) { return SQL_ERROR; }
}
// ODBC W functions use UTF-16 on Windows. Character counts are explicit here;
// SQLGetInfoW converts its byte capacity before calling this helper.
SQLRETURN text(Handle* h, const wtext& value, SQLWCHAR* out,
               SQLSMALLINT capacity, SQLSMALLINT* length) {
    if (capacity < 0) return fail(h, "HY090", u"Invalid buffer length");
    // AIF-203 L2: counts and copies are in the application's SQLWCHAR units.
    const auto units = x64text::to_sql<SQLWCHAR>(value);
    if (units.size() > static_cast<size_t>(SHRT_MAX)) return fail(h, "HY090", u"Result too long");
    if (length) *length = static_cast<SQLSMALLINT>(units.size());
    if (!out) return SQL_SUCCESS;
    const size_t count = capacity > 0 ? std::min(units.size(), static_cast<size_t>(capacity - 1)) : 0;
    if (capacity > 0) { std::copy_n(units.data(), count, out); out[count] = 0; }
    if (count < units.size()) {
        fail(h, "01004", u"String data right truncated"); return SQL_SUCCESS_WITH_INFO;
    }
    return SQL_SUCCESS;
}
wtext trim(wtext s) {
    const auto first = s.find_first_not_of(u" \t\r\n");
    if (first == wtext::npos) return {};
    return s.substr(first, s.find_last_not_of(u" \t\r\n") - first + 1);
}
bool parse(const wtext& input, wtext& root, wtext& driver, bool& read_write,
           wtext& dsn, bool& seen_access, bool& read_only) {
    bool seen_root = false, seen_driver = false, seen_dsn = false, seen_read_only = false;
    read_only = false;
    seen_access = false;
    read_write = false;
    if (input.find(u'\0') != wtext::npos) return false;
    size_t pos = 0;
    while (pos < input.size()) {
        while (pos < input.size() && (input[pos] == u';' || x64text::is_space(input[pos]))) ++pos;
        if (pos == input.size()) break;
        const auto eq = input.find(u'=', pos);
        if (eq == wtext::npos) return false;
        auto key = trim(input.substr(pos, eq - pos));
        for (auto& c : key) c = x64text::upper_ascii(c);
        pos = eq + 1;
        while (pos < input.size() && x64text::is_space(input[pos])) ++pos;
        wtext value;
        if (pos < input.size() && input[pos] == u'{') {
            ++pos; bool closed = false;
            while (pos < input.size()) {
                if (input[pos] == u'}') {
                    if (pos + 1 < input.size() && input[pos + 1] == u'}') { value += u'}'; pos += 2; }
                    else { ++pos; closed = true; break; }
                } else value += input[pos++];
            }
            if (!closed) return false;
            while (pos < input.size() && x64text::is_space(input[pos])) ++pos;
            if (pos < input.size() && input[pos] != u';') return false;
        } else {
            auto end = input.find(u';', pos);
            if (end == wtext::npos) end = input.size();
            value = trim(input.substr(pos, end - pos)); pos = end;
        }
        if (key == u"DATABASE" || key == u"DBQ") {
            if (seen_root || value.empty()) return false;
            seen_root = true; root = std::move(value);
        } else if (key == u"DRIVER") {
            if (seen_driver || value.empty()) return false;
            seen_driver = true; driver = std::move(value);
        } else if (key == u"ACCESS") {
            // WM-7 (AIF-177, OW2): writes are opt-in. READONLY is the default.
            if (seen_access) return false;
            for (auto& c : value) c = x64text::upper_ascii(c);
            if (value != u"READONLY" && value != u"READWRITE") return false;
            seen_access = true; read_write = value == u"READWRITE";
        } else if (key == u"READONLY") {
            // DBeaver adds it for a connection marked read-only. It can only take
            // write access away: a false value grants nothing.
            if (seen_read_only) return false;
            for (auto& c : value) c = x64text::upper_ascii(c);
            const bool yes = value == u"1" || value == u"TRUE" || value == u"YES" || value == u"ON";
            if (!yes && value != u"0" && value != u"FALSE" && value != u"NO" && value != u"OFF") return false;
            seen_read_only = true; read_only = yes;
        } else if (key == u"DSN") {
            // WM-11 (AIF-177): LibreOffice Base connects by DSN name; its keys
            // are read from ODBC.INI after the parse (resolve_dsn).
            if (seen_dsn || value.empty()) return false;
            seen_dsn = true; dsn = std::move(value);
        } else if (key == u"UID" || key == u"PWD") {
            // Clients append empty credentials; a non-empty one would be
            // ignored, and credentials are not ignored, so it is refused.
            if (!value.empty()) return false;
        } else if (key != u"APP") return false; // APP is descriptive; credentials are not ignored
    }
    return seen_dsn || (seen_root && seen_driver);
}
// WM-11: a named DSN supplies DATABASE and, unless the connection string set
// it, ACCESS. The connection string wins over the DSN for ACCESS; DATABASE
// may come from either, not both.
bool resolve_dsn(const wtext& dsn, wtext& root, bool& read_write, bool seen_access) {
    wtext value;
    const int n = x64odbc_platform::dsn_key(dsn, u"DATABASE", value);
    if (n > 0) { if (!root.empty()) return false; root = std::move(value); }
    if (root.empty()) return false;
    if (!seen_access) {
        x64odbc_platform::dsn_key(dsn, u"ACCESS", value);
        wtext v = value;
        for (auto& c : v) c = x64text::upper_ascii(c);
        if (!v.empty() && v != u"READONLY" && v != u"READWRITE") return false;
        read_write = v == u"READWRITE";
    }
    return true;
}
wtext brace(const wtext& s) {
    wtext out = u"{";
    for (auto c : s) { out += c; if (c == u'}') out += c; }
    return out + u"}";
}
bool supported_param_c_type(SQLSMALLINT c) {
    switch (c) {
    case SQL_C_CHAR: case SQL_C_WCHAR: case SQL_C_SLONG: case SQL_C_LONG: case SQL_C_ULONG:
    case SQL_C_SSHORT: case SQL_C_SHORT: case SQL_C_USHORT: case SQL_C_STINYINT: case SQL_C_UTINYINT:
    case SQL_C_TINYINT: case SQL_C_SBIGINT: case SQL_C_UBIGINT: case SQL_C_DOUBLE: case SQL_C_FLOAT:
    case SQL_C_TYPE_DATE: case SQL_C_DATE: case SQL_C_BIT: case SQL_C_BINARY: case SQL_C_NUMERIC:
    case SQL_C_TYPE_TIMESTAMP: case SQL_C_TIMESTAMP: return true;
    default: return false;
    }
}
bool supported_column_c_type(SQLSMALLINT c) {
    switch (c) {
    case SQL_C_CHAR: case SQL_C_WCHAR: case SQL_C_SBIGINT: case SQL_C_SLONG: case SQL_C_DOUBLE: case SQL_C_DEFAULT:
    case SQL_C_BIT: case SQL_C_TYPE_DATE: case SQL_C_LONG: case SQL_C_ULONG: case SQL_C_SSHORT: case SQL_C_SHORT:
    case SQL_C_USHORT: case SQL_C_BINARY: case SQL_C_NUMERIC:
    case SQL_C_DATE: case SQL_C_TIMESTAMP: case SQL_C_TYPE_TIMESTAMP: return true;   // WM-11: Access
    default: return false;
    }
}
bool supported(SQLUSMALLINT id) {
    switch (id) {
    case SQL_API_SQLALLOCHANDLE: case SQL_API_SQLFREEHANDLE: case SQL_API_SQLFREESTMT:
    case SQL_API_SQLSETENVATTR: case SQL_API_SQLGETENVATTR:
    case SQL_API_SQLDRIVERCONNECT: case SQL_API_SQLCONNECT: case SQL_API_SQLDISCONNECT:
    case SQL_API_SQLSETCONNECTATTR: case SQL_API_SQLGETCONNECTATTR:
    case SQL_API_SQLGETDIAGREC: case SQL_API_SQLGETDIAGFIELD: case SQL_API_SQLGETINFO: case SQL_API_SQLGETFUNCTIONS:
    case SQL_API_SQLEXECDIRECT: case SQL_API_SQLNUMRESULTCOLS: case SQL_API_SQLDESCRIBECOL:
    case SQL_API_SQLPREPARE: case SQL_API_SQLEXECUTE:
    case SQL_API_SQLFETCH: case SQL_API_SQLGETDATA: case SQL_API_SQLBINDCOL:
    case SQL_API_SQLFETCHSCROLL:   // 0.3.4: SQL_FETCH_NEXT only (DBeaver's bridge fetches with it)
    case SQL_API_SQLFOREIGNKEYS: case SQL_API_SQLPROCEDURES: case SQL_API_SQLPROCEDURECOLUMNS:   // 0.3.4: empty sets
    case SQL_API_SQLCLOSECURSOR: case SQL_API_SQLROWCOUNT: case SQL_API_SQLMORERESULTS:
    case SQL_API_SQLGETSTMTATTR: case SQL_API_SQLGETDESCFIELD: case SQL_API_SQLSETDESCFIELD:
    case SQL_API_SQLCOLATTRIBUTE: case SQL_API_SQLTABLES: case SQL_API_SQLCOLUMNS: case SQL_API_SQLPRIMARYKEYS: case SQL_API_SQLSPECIALCOLUMNS: case SQL_API_SQLSTATISTICS:
    case SQL_API_SQLBINDPARAMETER: case SQL_API_SQLNUMPARAMS:
    case SQL_API_SQLPARAMDATA: case SQL_API_SQLPUTDATA: case SQL_API_SQLCANCEL:
    case SQL_API_SQLGETTYPEINFO: case SQL_API_SQLSETSTMTATTR:
    case SQL_API_SQLENDTRAN:
        return true;
    default: return false;
    }
}
}
// AIF-203 L3 (LX-f): Windows exports through driver.def; Linux builds with
// hidden visibility, so the ODBC entry points say so here, and the version
// script generated from driver.def keeps everything else local.
#if defined(_WIN32)
#define X64_ODBC_API SQLRETURN SQL_API
#else
#define X64_ODBC_API extern "C" __attribute__((visibility("default"))) SQLRETURN SQL_API
#endif

// WM-11 (AIF-177): connect by DSN name; the DSN's keys are read as
// SQLDriverConnectW reads a DSN= connection string. Credentials are refused,
// not ignored.
X64_ODBC_API SQLDriverConnectW(SQLHDBC, SQLHWND, SQLWCHAR*, SQLSMALLINT, SQLWCHAR*, SQLSMALLINT,
                               SQLSMALLINT*, SQLUSMALLINT);
X64_ODBC_API SQLConnectW(SQLHDBC id, SQLWCHAR* name, SQLSMALLINT name_len, SQLWCHAR* uid, SQLSMALLINT uid_len,
                        SQLWCHAR* pwd, SQLSMALLINT pwd_len) {
    wtext dsn;
    {
        DriverTrace trace("SQLConnectW",SQL_HANDLE_DBC,id);
        auto text_of = [](SQLWCHAR* p, SQLSMALLINT n) -> wtext {
            if (!p) return {};
            return n == SQL_NTS ? x64text::from_sql(p, x64text::sql_len(p))
                                : x64text::from_sql(p, n > 0 ? static_cast<size_t>(n) : 0);
        };
        const auto r = call(id, SQL_HANDLE_DBC, [&](Handle& h) -> SQLRETURN {
            dsn = trim(text_of(name, name_len));
            if (dsn.empty()) return fail(&h, "IM002", u"No DSN name");
            if (!trim(text_of(uid, uid_len)).empty() || !trim(text_of(pwd, pwd_len)).empty())
                return fail(&h, "28000", u"The driver takes no credentials");
            return SQL_SUCCESS;
        });
        if (r != SQL_SUCCESS) return r;
    }
    wtext cs = u"DSN=" + brace(dsn) + u";";
    auto cs_units = x64text::to_sql<SQLWCHAR>(cs);
    return SQLDriverConnectW(id, nullptr, cs_units.data(), SQL_NTS,
                             nullptr, 0, nullptr, SQL_DRIVER_NOPROMPT);
}

X64_ODBC_API SQLAllocHandle(SQLSMALLINT type, SQLHANDLE parent, SQLHANDLE* out) {
    DriverTrace trace("SQLAllocHandle",type,parent);
    try {
        std::lock_guard<std::recursive_mutex> lock(mutex);
        if (!out) return type == SQL_HANDLE_ENV ? SQL_ERROR : fail(find(parent,
            type == SQL_HANDLE_DBC ? SQL_HANDLE_ENV : SQL_HANDLE_DBC), "HY009", u"Null output handle");
        *out = SQL_NULL_HANDLE;
        Handle* p = nullptr;
        if (type == SQL_HANDLE_ENV) { if (parent) return SQL_INVALID_HANDLE; }
        else if (type == SQL_HANDLE_DBC) { p = find(parent, SQL_HANDLE_ENV); if (!p) return SQL_INVALID_HANDLE; }
        else if (type == SQL_HANDLE_STMT) {
            p = find(parent, SQL_HANDLE_DBC); if (!p) return SQL_INVALID_HANDLE;
            clear(p); if (!p->session) return fail(p, "08003", u"Connection not open");
        } else if (type == SQL_HANDLE_DESC) {
            p=find(parent,SQL_HANDLE_DBC); if (!p) return SQL_INVALID_HANDLE;
            clear(p); return fail(p,"HY092",u"Explicit descriptor allocation is unsupported");
        } else return SQL_ERROR;
        clear(p);
        if (serial == std::numeric_limits<std::uintptr_t>::max()) return fail(p, "HY001", u"Handle space exhausted");
        auto h = std::make_unique<Handle>(); h->type = type; h->parent = parent;
        const auto id = reinterpret_cast<SQLHANDLE>(serial++);
        handles.emplace(id, std::move(h));
        if (type == SQL_HANDLE_STMT) {
            try {
                for (auto& descriptor : handles.at(id)->descriptors) {
                    if (serial == std::numeric_limits<std::uintptr_t>::max()) throw std::bad_alloc();
                    auto d = std::make_unique<Handle>(); d->type = SQL_HANDLE_DESC; d->parent = id;
                    const auto did = reinterpret_cast<SQLHANDLE>(serial++);
                    handles.emplace(did,std::move(d)); descriptor = did;
                }
            } catch (...) {
                for (auto it=handles.begin();it!=handles.end();) {
                    if (it->second->parent==id) it=handles.erase(it); else ++it;
                }
                handles.erase(id); return fail(p,"HY001",u"Descriptor allocation failed");
            }
        }
        *out = id; return SQL_SUCCESS;
    } catch (...) { return SQL_ERROR; }
}
X64_ODBC_API SQLFreeHandle(SQLSMALLINT type, SQLHANDLE id) {
    DriverTrace trace("SQLFreeHandle",type,id);
    // Validate before erasure; no callback/catch retains a freed Handle reference.
    try {
        std::lock_guard<std::recursive_mutex> lock(mutex);
        auto* h=find(id,type); if (!h) return SQL_INVALID_HANDLE;
        clear(h);
        if (type == SQL_HANDLE_DESC) return fail(h,"HY017",u"Implicit descriptors cannot be freed directly");
        if (type != SQL_HANDLE_STMT) for (const auto& item : handles)
            if (item.second->parent == id) return fail(h, "HY010", u"Free child handles first");
        if (h->session) return fail(h, "HY010", u"Disconnect before freeing connection");
        if (type == SQL_HANDLE_STMT) for (auto descriptor : h->descriptors) handles.erase(descriptor);
        handles.erase(id); return SQL_SUCCESS;
    } catch (...) { return SQL_ERROR; }
}
X64_ODBC_API SQLFreeStmt(SQLHSTMT id, SQLUSMALLINT option) {
    DriverTrace trace("SQLFreeStmt",SQL_HANDLE_STMT,id);
    if (option == SQL_DROP) return SQLFreeHandle(SQL_HANDLE_STMT,id);
    return call(id,SQL_HANDLE_STMT,[&](Handle& h) -> SQLRETURN {
        if (option == SQL_CLOSE) { h.result={}; h.base_tables.clear(); h.labels.clear(); h.described_only=false; h.next_row=0; h.current_row=size_t(-1); h.offsets.clear(); h.need_data=false; return SQL_SUCCESS; }
        if (option == SQL_UNBIND) { h.bindings.clear(); h.row_desc.clear(); return SQL_SUCCESS; }
        if (option == SQL_RESET_PARAMS) { h.params.clear(); h.param_desc.clear(); h.need_data=false; return SQL_SUCCESS; }
        return fail(&h,"HY092",u"Invalid statement cleanup option");
    });
}
X64_ODBC_API SQLGetStmtAttrW(SQLHSTMT id, SQLINTEGER attr, SQLPOINTER value, SQLINTEGER, SQLINTEGER* length) {
    DriverTrace trace("SQLGetStmtAttrW",SQL_HANDLE_STMT,id);
    return call(id,SQL_HANDLE_STMT,[&](Handle& h) -> SQLRETURN {
        if (!value) return fail(&h,"HY009",u"Null statement attribute output");
        if(attr==SQL_ATTR_CURSOR_TYPE || attr==SQL_ATTR_CONCURRENCY || attr==SQL_ATTR_ROW_ARRAY_SIZE || attr==SQL_ATTR_ROW_BIND_TYPE) {
            *static_cast<SQLULEN*>(value)=attr==SQL_ATTR_CURSOR_TYPE ? SQL_CURSOR_FORWARD_ONLY : attr==SQL_ATTR_CONCURRENCY ? SQL_CONCUR_READ_ONLY : attr==SQL_ATTR_ROW_ARRAY_SIZE ? 1 : SQL_BIND_BY_COLUMN;
            if(length) *length=sizeof(SQLULEN); return SQL_SUCCESS;
        }
        const auto ulen=[&](SQLULEN v)->SQLRETURN { *static_cast<SQLULEN*>(value)=v; if(length) *length=sizeof(SQLULEN); return SQL_SUCCESS; };
        const auto ptr=[&](void* v)->SQLRETURN { *static_cast<void**>(value)=v; if(length) *length=sizeof(void*); return SQL_SUCCESS; };
        switch (attr) {
        case SQL_ATTR_QUERY_TIMEOUT: case SQL_ATTR_MAX_LENGTH: case SQL_ATTR_ASYNC_ENABLE: return ulen(0);
        case SQL_ATTR_MAX_ROWS: return ulen(h.max_rows);
        case SQL_ATTR_NOSCAN: return ulen(SQL_NOSCAN_OFF);
        case SQL_ATTR_RETRIEVE_DATA: return ulen(h.retrieve_data);
        case SQL_ATTR_CURSOR_SCROLLABLE: return ulen(SQL_NONSCROLLABLE);
        case SQL_ATTR_CURSOR_SENSITIVITY: return ulen(SQL_INSENSITIVE);
        case SQL_ATTR_USE_BOOKMARKS: return ulen(SQL_UB_OFF);
        case SQL_ATTR_PARAMSET_SIZE: return ulen(1);
        case SQL_ATTR_PARAM_BIND_TYPE: return ulen(SQL_PARAM_BIND_BY_COLUMN);
        case SQL_ATTR_ROW_NUMBER: return ulen(h.current_row==size_t(-1) ? 0 : SQLULEN(h.current_row+1));
        case SQL_ATTR_ROWS_FETCHED_PTR: return ptr(h.rows_fetched);
        case SQL_ATTR_ROW_STATUS_PTR: return ptr(h.row_status);
        case SQL_ATTR_ROW_BIND_OFFSET_PTR: case SQL_ATTR_PARAM_BIND_OFFSET_PTR:
        case SQL_ATTR_PARAMS_PROCESSED_PTR: case SQL_ATTR_PARAM_STATUS_PTR: case SQL_ATTR_PARAM_OPERATION_PTR:
        case SQL_ATTR_ROW_OPERATION_PTR: return ptr(nullptr);
        default: break;
        }
        int slot = -1;
        if (attr == SQL_ATTR_APP_ROW_DESC) slot=0;
        else if (attr == SQL_ATTR_APP_PARAM_DESC) slot=1;
        else if (attr == SQL_ATTR_IMP_ROW_DESC) slot=2;
        else if (attr == SQL_ATTR_IMP_PARAM_DESC) slot=3;
        if (slot < 0) {
            const auto message=u"Statement attribute "+x64text::number(attr)+u" is not implemented";
            return fail(&h,"HYC00",message.c_str());
        }
        *static_cast<SQLHDESC*>(value)=h.descriptors[slot];
        if (length) *length=sizeof(SQLHDESC); return SQL_SUCCESS;
    });
}
// ODBC-013. A general client (Excel / Power Query, .NET) sets statement options
// before it executes. An option this cursor cannot honour as asked is either
// substituted (01S02, the value it will actually use) or refused with HYC00 and
// the attribute number; nothing is accepted and then silently ignored.
X64_ODBC_API SQLSetStmtAttrW(SQLHSTMT id, SQLINTEGER attr, SQLPOINTER value, SQLINTEGER) {
    DriverTrace trace("SQLSetStmtAttrW",SQL_HANDLE_STMT,id);
    return call(id,SQL_HANDLE_STMT,[&](Handle& h) -> SQLRETURN {
        const auto v=reinterpret_cast<SQLULEN>(value);
        const auto substitute=[&](SQLULEN wanted, const x64text::wch* message)->SQLRETURN {
            if (v==wanted) return SQL_SUCCESS;
            fail(&h,"01S02",message); return SQL_SUCCESS_WITH_INFO;
        };
        const auto only_null=[&]()->SQLRETURN {
            if (!value) return SQL_SUCCESS;
            const auto message=u"Statement attribute "+x64text::number(attr)+u" accepts only a null pointer";
            return fail(&h,"HYC00",message.c_str());
        };
        switch (attr) {
        case SQL_ATTR_QUERY_TIMEOUT: return substitute(0,u"Query timeout substituted with zero (no timeout)");
        case SQL_ATTR_MAX_LENGTH: return substitute(0,u"Max length substituted with zero (no limit)");
        case SQL_ATTR_MAX_ROWS: h.max_rows=v; return SQL_SUCCESS;
        case SQL_ATTR_CURSOR_TYPE: return substitute(SQL_CURSOR_FORWARD_ONLY,u"Cursor type substituted with forward-only");
        case SQL_ATTR_CONCURRENCY: return substitute(SQL_CONCUR_READ_ONLY,u"Concurrency substituted with read-only");
        case SQL_ATTR_CURSOR_SCROLLABLE:
            if (v==SQL_NONSCROLLABLE) return SQL_SUCCESS;
            return fail(&h,"HYC00",u"Scrollable cursors are unsupported");
        case SQL_ATTR_CURSOR_SENSITIVITY:
            if (v==SQL_UNSPECIFIED || v==SQL_INSENSITIVE) return SQL_SUCCESS;
            return fail(&h,"HYC00",u"Sensitive cursors are unsupported");
        case SQL_ATTR_ROW_ARRAY_SIZE: return substitute(1,u"Row array size substituted with 1");
        case SQL_ATTR_PARAMSET_SIZE:
            if (v==1) return SQL_SUCCESS;
            return fail(&h,"HYC00",u"Parameter arrays are unsupported");
        case SQL_ATTR_ROW_BIND_TYPE:
            if (v==SQL_BIND_BY_COLUMN) return SQL_SUCCESS;
            return fail(&h,"HYC00",u"Row-wise binding is unsupported");
        case SQL_ATTR_PARAM_BIND_TYPE:
            if (v==SQL_PARAM_BIND_BY_COLUMN) return SQL_SUCCESS;
            return fail(&h,"HYC00",u"Row-wise parameter binding is unsupported");
        case SQL_ATTR_ASYNC_ENABLE: return substitute(SQL_ASYNC_ENABLE_OFF,u"Asynchronous execution substituted with off");
        case SQL_ATTR_USE_BOOKMARKS:
            if (v==SQL_UB_OFF) return SQL_SUCCESS;
            return fail(&h,"HYC00",u"Bookmarks are unsupported");
        case SQL_ATTR_NOSCAN:
            if (v==SQL_NOSCAN_OFF || v==SQL_NOSCAN_ON) return SQL_SUCCESS;   // no escape clauses are scanned either way
            return fail(&h,"HY024",u"Invalid NOSCAN value");
        case SQL_ATTR_RETRIEVE_DATA:
            if (v!=SQL_RD_ON && v!=SQL_RD_OFF) return fail(&h,"HY024",u"Invalid RETRIEVE_DATA value");
            h.retrieve_data=v; return SQL_SUCCESS;
        case SQL_ATTR_ROWS_FETCHED_PTR: h.rows_fetched=static_cast<SQLULEN*>(value); return SQL_SUCCESS;
        case SQL_ATTR_ROW_STATUS_PTR: h.row_status=static_cast<SQLUSMALLINT*>(value); return SQL_SUCCESS;
        case SQL_ATTR_ROW_BIND_OFFSET_PTR: case SQL_ATTR_PARAM_BIND_OFFSET_PTR: case SQL_ATTR_PARAMS_PROCESSED_PTR:
        case SQL_ATTR_PARAM_STATUS_PTR: case SQL_ATTR_PARAM_OPERATION_PTR: case SQL_ATTR_ROW_OPERATION_PTR:
            return only_null();
        default: {
            const auto message=u"Statement attribute "+x64text::number(attr)+u" is not implemented";
            return fail(&h,"HYC00",message.c_str());
        }
        }
    });
}
X64_ODBC_API SQLGetDescFieldW(SQLHDESC id, SQLSMALLINT record, SQLSMALLINT field,
                            SQLPOINTER value, SQLINTEGER, SQLINTEGER* length) {
    DriverTrace trace("SQLGetDescFieldW",SQL_HANDLE_DESC,id);
    return call(id,SQL_HANDLE_DESC,[&](Handle& h) -> SQLRETURN {
        if (!value) return fail(&h,"HY009",u"Null descriptor field output");
        if (field == SQL_DESC_ALLOC_TYPE || field == SQL_DESC_COUNT) {
            auto* stmt=find(h.parent,SQL_HANDLE_STMT);
            const auto count=stmt && stmt->descriptors[2]==id ? stmt->result.columns.size() : 0;
            *static_cast<SQLSMALLINT*>(value)=field==SQL_DESC_ALLOC_TYPE ? SQL_DESC_ALLOC_AUTO : static_cast<SQLSMALLINT>(count);
            if (length) *length=sizeof(SQLSMALLINT); return SQL_SUCCESS;
        }
        if (field == SQL_DESC_ARRAY_SIZE || field == SQL_DESC_BIND_TYPE) {
            *static_cast<SQLULEN*>(value)=field==SQL_DESC_ARRAY_SIZE ? 1 : SQL_BIND_BY_COLUMN;
            if (length) *length=sizeof(SQLULEN); return SQL_SUCCESS;
        }
        if (field==SQL_DESC_TYPE || field==SQL_DESC_CONCISE_TYPE || field==SQL_DESC_PRECISION || field==SQL_DESC_SCALE) {
            auto* stmt=find(h.parent,SQL_HANDLE_STMT);
            const int slot=!stmt ? -1 : stmt->descriptors[0]==id ? 0 : stmt->descriptors[1]==id ? 1 : -1;
            if (slot>=0) {
                if (record<1) return fail(&h,"07009",u"Descriptor records start at 1");
                const auto& records=slot==0 ? stmt->row_desc : stmt->param_desc;
                const auto it=records.find(static_cast<SQLUSMALLINT>(record));
                if (it==records.end()) return SQL_NO_DATA;
                const auto& r=it->second;
                *static_cast<SQLSMALLINT*>(value)=field==SQL_DESC_PRECISION ? static_cast<SQLSMALLINT>(r.precision ? r.precision : dottalk::expr::kExactMaxDigits)
                    : field==SQL_DESC_SCALE ? static_cast<SQLSMALLINT>(r.scale<0 ? 0 : r.scale) : r.type;
                if (length) *length=sizeof(SQLSMALLINT);
                return SQL_SUCCESS;
            }
        }
        return fail(&h,"HYC00",u"Descriptor field not implemented");
    });
}
// DQ-0235 step 5. The fields that make SQL_C_NUMERIC work, on the two
// application descriptors: type, precision, scale and data pointer, the calls
// the ODBC documentation gives for it. Buffers themselves are bound with
// SQLBindCol and SQLBindParameter; a field that does not fit here is refused,
// not ignored.
X64_ODBC_API SQLSetDescFieldW(SQLHDESC id, SQLSMALLINT record, SQLSMALLINT field, SQLPOINTER value, SQLINTEGER) {
    DriverTrace trace("SQLSetDescFieldW",SQL_HANDLE_DESC,id);
    return call(id,SQL_HANDLE_DESC,[&](Handle& h) -> SQLRETURN {
        auto* stmt=find(h.parent,SQL_HANDLE_STMT);
        if (!stmt) return SQL_INVALID_HANDLE;
        if (stmt->descriptors[2]==id) return fail(&h,"HY016",u"The implementation row descriptor cannot be changed");
        if (stmt->descriptors[3]==id) return fail(&h,"HYC00",u"Describe a parameter with SQLBindParameter");
        const bool rows=stmt->descriptors[0]==id;
        const auto n=reinterpret_cast<SQLLEN>(value);
        if (field==SQL_DESC_ARRAY_SIZE && n==1) return SQL_SUCCESS;
        if (field==SQL_DESC_BIND_TYPE && n==SQL_BIND_BY_COLUMN) return SQL_SUCCESS;
        if (field!=SQL_DESC_TYPE && field!=SQL_DESC_CONCISE_TYPE && field!=SQL_DESC_PRECISION &&
            field!=SQL_DESC_SCALE && field!=SQL_DESC_DATA_PTR) return fail(&h,"HYC00",u"Descriptor field not implemented");
        if (record<1) return fail(&h,"07009",u"Descriptor records start at 1");
        const auto number=static_cast<SQLUSMALLINT>(record);
        auto& r=(rows ? stmt->row_desc : stmt->param_desc)[number];
        const auto column=stmt->bindings.find(number);
        const auto param=stmt->params.find(number);
        switch (field) {
        case SQL_DESC_TYPE: case SQL_DESC_CONCISE_TYPE: {
            const auto type=static_cast<SQLSMALLINT>(n);
            if (!(rows ? supported_column_c_type(type) : supported_param_c_type(type)))
                return fail(&h,"HYC00",u"C data type is not implemented");
            r=DescRecord{type,0,-1};   // a new type starts with no precision or scale
            if (rows && column!=stmt->bindings.end()) column->second.type=type;
            if (!rows && param!=stmt->params.end()) param->second.c_type=type;
            return SQL_SUCCESS;
        }
        case SQL_DESC_PRECISION:
            if (n<1 || n>dottalk::expr::kExactMaxDigits) return fail(&h,"HY104",u"Precision is 1 to 38 digits");
            r.precision=static_cast<int>(n); return SQL_SUCCESS;
        case SQL_DESC_SCALE:
            if (n<0 || n>dottalk::expr::kExactMaxDigits) return fail(&h,"HY104",u"Scale is 0 to 38 digits");
            r.scale=static_cast<int>(n); return SQL_SUCCESS;
        default:   // SQL_DESC_DATA_PTR
            if (rows) {
                if (!value) { if (column!=stmt->bindings.end()) stmt->bindings.erase(column); return SQL_SUCCESS; }
                if (column!=stmt->bindings.end()) { column->second.data=value; return SQL_SUCCESS; }
                if (r.type!=SQL_C_NUMERIC) return fail(&h,"HYC00",u"Bind this column with SQLBindCol");
                stmt->bindings[number]={SQL_C_NUMERIC,value,SQLLEN(sizeof(SQL_NUMERIC_STRUCT)),nullptr};
                return SQL_SUCCESS;
            }
            if (param==stmt->params.end()) return fail(&h,"HYC00",u"Bind this parameter with SQLBindParameter first");
            param->second.value=value; return SQL_SUCCESS;
        }
    });
}
X64_ODBC_API SQLSetEnvAttr(SQLHENV id, SQLINTEGER attr, SQLPOINTER value, SQLINTEGER) {
    DriverTrace trace("SQLSetEnvAttr",SQL_HANDLE_ENV,id);
    return call(id, SQL_HANDLE_ENV, [&](Handle& h) -> SQLRETURN {
        if (attr != SQL_ATTR_ODBC_VERSION) return fail(&h, "HYC00", u"Unsupported environment attribute");
        const auto v = reinterpret_cast<std::uintptr_t>(value);
        // WM-11 (AIF-177): Access (the ACE engine behind linked tables) is an
        // ODBC 2 application and declares SQL_OV_ODBC2. The Driver Manager
        // maps SQLSTATEs and the 2.x entry points; the driver's one duty is
        // the date type codes (app_type below).
        if (v != SQL_OV_ODBC3 && v != SQL_OV_ODBC3_80 && v != SQL_OV_ODBC2)
            return fail(&h, "HYC00", u"Unsupported ODBC version");
        h.version = static_cast<SQLINTEGER>(v); return SQL_SUCCESS;
    });
}
X64_ODBC_API SQLGetEnvAttr(SQLHENV id, SQLINTEGER attr, SQLPOINTER value, SQLINTEGER, SQLINTEGER* length) {
    DriverTrace trace("SQLGetEnvAttr",SQL_HANDLE_ENV,id);
    return call(id, SQL_HANDLE_ENV, [&](Handle& h) -> SQLRETURN {
        if (attr != SQL_ATTR_ODBC_VERSION) return fail(&h, "HYC00", u"Unsupported environment attribute");
        if (!value) return fail(&h, "HY009", u"Null attribute output");
        *static_cast<SQLINTEGER*>(value) = h.version; if (length) *length = sizeof(SQLINTEGER); return SQL_SUCCESS;
    });
}
X64_ODBC_API SQLDriverConnectW(SQLHDBC id, SQLHWND, SQLWCHAR* input, SQLSMALLINT length,
                         SQLWCHAR* output, SQLSMALLINT capacity, SQLSMALLINT* output_length, SQLUSMALLINT completion) {
    DriverTrace trace("SQLDriverConnectW",SQL_HANDLE_DBC,id);
    return call(id, SQL_HANDLE_DBC, [&](Handle& h) -> SQLRETURN {
        if (h.session) return fail(&h, "08002", u"Connection already open");
        if (completion == SQL_DRIVER_PROMPT) return fail(&h, "HYC00", u"Interactive connection is unsupported");
        if (completion != SQL_DRIVER_NOPROMPT && completion != SQL_DRIVER_COMPLETE && completion != SQL_DRIVER_COMPLETE_REQUIRED)
            return fail(&h,"HY110",u"Invalid driver completion value");
        if (!input) return fail(&h, "HY009", u"Null connection string");
        if ((length < 0 && length != SQL_NTS) || capacity < 0) return fail(&h, "HY090", u"Invalid string length");
        const auto n = length == SQL_NTS ? x64text::sql_len(input, 8193) : static_cast<size_t>(length);
        if (n > 8192) return fail(&h, "HY090", u"Connection string exceeds development limit");
        wtext root, driver, dsn;
        bool read_write = false, seen_access = false, read_only = false;
        if (!parse(x64text::from_sql(input, n), root, driver, read_write, dsn, seen_access, read_only))
            return fail(&h, "HY000", u"Expected DRIVER and one DATABASE, or DSN, optionally ACCESS=READONLY|READWRITE and READONLY=0|1; unknown options are refused");
        if (!dsn.empty() && !resolve_dsn(dsn, root, read_write, seen_access))
            return fail(&h, "HY000", u"The DSN must name one DATABASE, and ACCESS (if set) must be READONLY or READWRITE");
        if (read_only) read_write = false;   // over ACCESS, in the string or the DSN
        std::unique_ptr<x64odbc::Session> session;
        try { session = std::make_unique<x64odbc::Session>(std::filesystem::path(root), read_write); }
        catch (const x64odbc::Error&) { return fail(&h, "08001", u"Cannot open data root"); }
        const auto result = text(&h, (dsn.empty() ? u"DRIVER=" + brace(driver) : u"DSN=" + brace(dsn)) +
                                     u";DATABASE=" + brace(root) + u";" +
                                     (read_write ? u"ACCESS=READWRITE;" : read_only ? u"READONLY=1;" : u""), output, capacity, output_length);
        if (result == SQL_ERROR) return result;
        session->set_manual_commit(!h.autocommit);
        h.session = std::move(session); return result;
    });
}
X64_ODBC_API SQLDisconnect(SQLHDBC id) {
    DriverTrace trace("SQLDisconnect",SQL_HANDLE_DBC,id);
    return call(id, SQL_HANDLE_DBC, [&](Handle& h) -> SQLRETURN {
        if (!h.session) return fail(&h, "08003", u"Connection not open");
        // WM-7b (s4.2, ODBC spec): a transaction is open; the connection stays.
        if (h.session->transaction_active())
            return fail(&h, "25000", u"A transaction is open; commit or roll it back with SQLEndTran before disconnecting");
        for (auto child = handles.begin(); child != handles.end(); ) {
            if (child->second->parent == id) {
                for (auto descriptor : child->second->descriptors) handles.erase(descriptor);
                child = handles.erase(child);
            }
            else ++child;
        }
        h.session.reset(); return SQL_SUCCESS;
    });
}
namespace {
// WM-7b: commit or roll back one connection's transaction and turn the core's
// diagnostics into the connection's (40001 / HY000 after OW5's rollback;
// 01000 when a decided commit's apply did not finish).
SQLRETURN end_transaction(Handle& h, bool commit) {
    if (!h.session) return fail(&h, "08003", u"Connection not open");
    auto r = h.session->end_transaction(commit);
    for (const auto& d : r.diagnostics) if (d.is_error())
        h.diagnostics.push_back({d.sqlstate(), x64odbc_platform::ansi_to_utf16(d.text)});
    if (!h.diagnostics.empty())
        return fail(&h, h.diagnostics.front().first.c_str(), h.diagnostics.front().second.c_str());
    if (r.has_error()) return fail(&h, "HY000", u"Transaction end failed without diagnostics");
    for (const auto& d : r.diagnostics) if (d.severity == sqlsel::DiagnosticSeverity::Warning)
        h.diagnostics.push_back({"01000", x64odbc_platform::ansi_to_utf16(d.text)});
    return h.diagnostics.empty() ? SQL_SUCCESS : SQL_SUCCESS_WITH_INFO;
}
}
X64_ODBC_API SQLEndTran(SQLSMALLINT type, SQLHANDLE id, SQLSMALLINT completion) {
    DriverTrace trace("SQLEndTran",type,id);
    if (type != SQL_HANDLE_ENV && type != SQL_HANDLE_DBC) return SQL_INVALID_HANDLE;
    return call(id, type, [&](Handle& h) -> SQLRETURN {
        if (completion != SQL_COMMIT && completion != SQL_ROLLBACK) return fail(&h, "HY012", u"Invalid transaction operation code");
        const bool commit = completion == SQL_COMMIT;
        if (type == SQL_HANDLE_DBC) return end_transaction(h, commit);
        // An environment: every connected connection in it, each its own
        // transaction (there is no two-phase commit across connections).
        SQLRETURN worst = SQL_SUCCESS;
        for (auto& item : handles) {
            Handle& c = *item.second;
            if (c.type != SQL_HANDLE_DBC || c.parent != id || !c.session) continue;
            clear(&c);
            const SQLRETURN rc = end_transaction(c, commit);
            if (rc == SQL_ERROR) {
                worst = SQL_ERROR;
                for (const auto& d : c.diagnostics) h.diagnostics.push_back(d);
            } else if (rc == SQL_SUCCESS_WITH_INFO && worst == SQL_SUCCESS) worst = rc;
        }
        if (worst == SQL_ERROR) {
            if (h.diagnostics.empty()) return fail(&h, "HY000", u"A connection's transaction did not end");
            const auto first = h.diagnostics.front();
            return fail(&h, first.first.c_str(), first.second.c_str());
        }
        return worst;
    });
}
X64_ODBC_API SQLSetConnectAttrW(SQLHDBC id, SQLINTEGER attr, SQLPOINTER value, SQLINTEGER) {
    DriverTrace trace("SQLSetConnectAttrW",SQL_HANDLE_DBC,id);
    return call(id, SQL_HANDLE_DBC, [&](Handle& h) -> SQLRETURN {
        const auto v = reinterpret_cast<std::uintptr_t>(value);
        if(attr==X64_ATTR_BLANK_AS_NULL) {
            if(v>1) return fail(&h,"HY024",u"Blank policy must be 0 or 1");
            h.blank_as_null=v!=0; return SQL_SUCCESS;
        }
        if (attr == SQL_ATTR_ACCESS_MODE) {
            // WM-7 (OW2): a client may always tighten. It may loosen only as
            // far as the connection string allowed (ACCESS=READWRITE); before
            // connecting, the connection string decides.
            if (v == SQL_MODE_READ_ONLY) { h.access_read_only = true; return SQL_SUCCESS; }
            if (v != SQL_MODE_READ_WRITE) return fail(&h,"HY024",u"Invalid access mode");
            if (!h.session || h.session->read_write()) { h.access_read_only = false; return SQL_SUCCESS; }
            fail(&h,"01S02",u"Access mode substituted with read-only; ACCESS=READWRITE in the connection string allows writes");
            return SQL_SUCCESS_WITH_INFO;
        }
        if (attr == SQL_ATTR_AUTOCOMMIT) {
            // WM-7b (s4.2). Off: the next DML begins a transaction. Back on with
            // one open: it is committed first (ODBC spec); a failed commit was
            // rolled back (OW5), and the error is this call's.
            if (v != SQL_AUTOCOMMIT_ON && v != SQL_AUTOCOMMIT_OFF) return fail(&h,"HY024",u"Invalid autocommit value");
            const bool on = v == SQL_AUTOCOMMIT_ON;
            SQLRETURN rc = SQL_SUCCESS;
            if (on && h.session && h.session->transaction_active()) rc = end_transaction(h, true);
            h.autocommit = on;
            if (h.session) h.session->set_manual_commit(!on);
            return rc;
        }
        if (attr == SQL_ATTR_TXN_ISOLATION) {
            // s4.2: read committed is the one level. Read uncommitted is a
            // weaker request and is substituted; stronger ones are refused.
            if (h.session && h.session->transaction_active())
                return fail(&h,"HY011",u"The isolation level cannot change while a transaction is open");
            if (v == SQL_TXN_READ_COMMITTED) return SQL_SUCCESS;
            if (v == SQL_TXN_READ_UNCOMMITTED) {
                fail(&h,"01S02",u"Isolation substituted with SQL_TXN_READ_COMMITTED"); return SQL_SUCCESS_WITH_INFO;
            }
            if (v == SQL_TXN_REPEATABLE_READ || v == SQL_TXN_SERIALIZABLE)
                return fail(&h,"HYC00",u"Only SQL_TXN_READ_COMMITTED is supported");
            return fail(&h,"HY024",u"Invalid isolation level");
        }
        if (attr == SQL_ATTR_LOGIN_TIMEOUT) {
            if (v == 0) return SQL_SUCCESS;
            fail(&h,"01S02",u"Login timeout substituted with zero"); return SQL_SUCCESS_WITH_INFO;
        }
        if (attr == SQL_ATTR_CONNECTION_TIMEOUT) {
            if (v == 0) return SQL_SUCCESS;
            fail(&h,"01S02",u"Connection timeout substituted with zero"); return SQL_SUCCESS_WITH_INFO;
        }
        const auto message=u"Connection attribute "+x64text::number(attr)+u" is not implemented";
        return fail(&h, "HYC00", message.c_str());
    });
}
X64_ODBC_API SQLGetConnectAttrW(SQLHDBC id, SQLINTEGER attr, SQLPOINTER value, SQLINTEGER, SQLINTEGER* length) {
    DriverTrace trace("SQLGetConnectAttrW",SQL_HANDLE_DBC,id);
    return call(id, SQL_HANDLE_DBC, [&](Handle& h) -> SQLRETURN {
        if (!value && !length) return fail(&h, "HY009", u"Null attribute output");
        SQLUINTEGER result{};
        if (attr == X64_ATTR_BLANK_AS_NULL) result=h.blank_as_null ? 1 : 0;
        else if (attr == SQL_ATTR_ACCESS_MODE)
            result = h.session && h.session->read_write() && !h.access_read_only ? SQL_MODE_READ_WRITE : SQL_MODE_READ_ONLY;
        else if (attr == SQL_ATTR_AUTOCOMMIT) result = h.autocommit ? SQL_AUTOCOMMIT_ON : SQL_AUTOCOMMIT_OFF;
        else if (attr == SQL_ATTR_TXN_ISOLATION) result = SQL_TXN_READ_COMMITTED;
        else if (attr == SQL_ATTR_CONNECTION_DEAD) result = h.session ? SQL_CD_FALSE : SQL_CD_TRUE;
        else if (attr != SQL_ATTR_LOGIN_TIMEOUT && attr != SQL_ATTR_CONNECTION_TIMEOUT) {
            const auto message=u"Connection attribute "+x64text::number(attr)+u" is not implemented";
            return fail(&h, "HYC00", message.c_str());
        }
        // DBeaver's bridge asks for the length first, with no buffer.
        if (value) *static_cast<SQLUINTEGER*>(value) = result;
        if (length) *length = sizeof(result);
        return SQL_SUCCESS;
    });
}
X64_ODBC_API SQLGetDiagRecW(SQLSMALLINT type, SQLHANDLE id, SQLSMALLINT record, SQLWCHAR* state,
                      SQLINTEGER* native, SQLWCHAR* message, SQLSMALLINT capacity, SQLSMALLINT* length) {
    DriverTrace trace("SQLGetDiagRecW",type,id);
    try {
        std::lock_guard<std::recursive_mutex> lock(mutex);
        auto* h = find(id, type); if (!h) return SQL_INVALID_HANDLE;
         if (record < 1 || capacity < 0) return SQL_ERROR;
        if (record > 1 || !h->diagnostics.empty()) {
            if (static_cast<size_t>(record) > h->diagnostics.size()) return SQL_NO_DATA;
            const auto& d=h->diagnostics[record-1];
            if (state) { for(int i=0;i<5;++i) state[i]=d.first[i]; state[5]=0; }
            if (native) *native=0;
            Handle scratch; return text(&scratch,d.second,message,capacity,length);
        }
        if (!h->state[0]) return SQL_NO_DATA;
        if (state) { for (int i=0; i<6; ++i) state[i] = h->state[i]; }
        if (native) *native = 0;
        // Diagnostic retrieval must never replace the record it is reading.
        Handle scratch;
        const auto rc = text(&scratch, h->message, message, capacity, length);  return rc;
    } catch (...) { return SQL_ERROR; }
}
X64_ODBC_API SQLGetDiagFieldW(SQLSMALLINT type, SQLHANDLE id, SQLSMALLINT record, SQLSMALLINT field,
                            SQLPOINTER output, SQLSMALLINT capacity, SQLSMALLINT* length) {
    DriverTrace trace("SQLGetDiagFieldW",type,id);
    try {
        std::lock_guard<std::recursive_mutex> lock(mutex);
        auto* h = find(id,type); if (!h) return SQL_INVALID_HANDLE;
        if (capacity < 0) return SQL_ERROR;
        if (field == SQL_DIAG_NUMBER) { if (!output) return SQL_ERROR; *static_cast<SQLINTEGER*>(output) = !h->diagnostics.empty() ? static_cast<SQLINTEGER>(h->diagnostics.size()) : h->state[0] ? 1 : 0; return SQL_SUCCESS; }
        if (field == SQL_DIAG_RETURNCODE) { if (!output) return SQL_ERROR; *static_cast<SQLRETURN*>(output) = h->returned; return SQL_SUCCESS; }
        if (record < 1) return SQL_ERROR;
        if (static_cast<size_t>(record) > (h->diagnostics.empty() ? (h->state[0] ? 1u : 0u) : h->diagnostics.size())) return SQL_NO_DATA;
        const char* diag_state=h->diagnostics.empty() ? h->state : h->diagnostics[record-1].first.c_str();
        const x64text::wch* diag_message=h->diagnostics.empty() ? h->message : h->diagnostics[record-1].second.c_str();
        if (field == SQL_DIAG_NATIVE) { if (!output) return SQL_ERROR; *static_cast<SQLINTEGER*>(output) = 0; return SQL_SUCCESS; }
        wtext value;
        if (field == SQL_DIAG_MESSAGE_TEXT) value = diag_message;
        else if (field == SQL_DIAG_CLASS_ORIGIN)
            value = std::strncmp(diag_state,"IM",2)==0 ? u"ODBC 3.0" : u"ISO 9075";
        else if (field == SQL_DIAG_SUBCLASS_ORIGIN) {
            // Only ODBC-defined subclasses this driver can currently emit.
            const bool odbc = std::strncmp(diag_state,"IM",2)==0 ||
                std::strcmp(diag_state,"01S02")==0 || std::strcmp(diag_state,"HY110")==0;
            value=odbc ? u"ODBC 3.0" : u"ISO 9075";
        }
        else if (field == SQL_DIAG_CONNECTION_NAME || field == SQL_DIAG_SERVER_NAME) value = u"";
        else if (field == SQL_DIAG_SQLSTATE) for (int i=0;i<5;++i) value += diag_state[i];
        else return SQL_ERROR;
        Handle scratch; SQLSMALLINT chars{};
        const auto result = text(&scratch,value,static_cast<SQLWCHAR*>(output),capacity/sizeof(SQLWCHAR),&chars);
        if (length) *length = chars*sizeof(SQLWCHAR); return result;
    } catch (...) { return SQL_ERROR; }
}
X64_ODBC_API SQLGetInfoW(SQLHDBC id, SQLUSMALLINT info, SQLPOINTER value, SQLSMALLINT capacity, SQLSMALLINT* length) {
    DriverTrace trace("SQLGetInfoW",SQL_HANDLE_DBC,id);
    return call(id, SQL_HANDLE_DBC, [&](Handle& h) -> SQLRETURN {
        if (capacity < 0) return fail(&h, "HY090", u"Invalid info buffer length");
        // ODBC-013: the info set a general client (Excel / Power Query) reads
        // at connect. Capabilities are stated conservatively: a client that is
        // told less than SQLsel can do does the work itself; a client that is
        // told more sends SQL that SQLsel refuses. Every unsupported answer is
        // "none", never an error, as the ODBC spec requires for these types.
        const auto put16=[&](SQLUSMALLINT v)->SQLRETURN {
            if (!value) return fail(&h,"HY009",u"Null info output");
            *static_cast<SQLUSMALLINT*>(value)=v; if (length) *length=sizeof(SQLUSMALLINT); return SQL_SUCCESS;
        };
        const auto put32=[&](SQLUINTEGER v)->SQLRETURN {
            if (!value) return fail(&h,"HY009",u"Null info output");
            *static_cast<SQLUINTEGER*>(value)=v; if (length) *length=sizeof(SQLUINTEGER); return SQL_SUCCESS;
        };
        const x64text::wch* answer = nullptr;
        switch (info) {
        // ---- strings -------------------------------------------------------
        case SQL_DRIVER_ODBC_VER: answer = u"03.80"; break;
        case SQL_DRIVER_VER: answer = X64BASE_ODBC_DRIVER_VER_W; break;   // e.g. "00.02.0000 nolmdb"
        case SQL_DRIVER_NAME: answer = X64BASE_ODBC_DLL_NAME_W; break;
        case SQL_DBMS_NAME: answer = u"x64base experimental SQL"; break;
        case SQL_DBMS_VER: answer = X64BASE_ODBC_DRIVER_VER_W; break;
        case SQL_SEARCH_PATTERN_ESCAPE: answer = u"\\"; break;   // catalog patterns honour a backslash escape
        case SQL_CATALOG_NAME: answer = u"N"; break;
        case SQL_DATA_SOURCE_READ_ONLY:   // WM-7 (OW2): per connection
            answer = h.session && h.session->read_write() && !h.access_read_only ? u"N" : u"Y"; break;
        case SQL_ACCESSIBLE_PROCEDURES: case SQL_ACCESSIBLE_TABLES: answer = info==SQL_ACCESSIBLE_TABLES ? u"Y" : u"N"; break;
        case SQL_IDENTIFIER_QUOTE_CHAR: answer = u" "; break;    // not announced: SQLsel reads "x" as a column only where a table has one
        case SQL_CATALOG_NAME_SEPARATOR: case SQL_CATALOG_TERM: case SQL_SCHEMA_TERM: case SQL_PROCEDURE_TERM:
        case SQL_COLLATION_SEQ: case SQL_KEYWORDS: case SQL_SPECIAL_CHARACTERS: case SQL_USER_NAME:
        case SQL_SERVER_NAME: case SQL_DATA_SOURCE_NAME: case SQL_DATABASE_NAME: answer = u""; break;
        case SQL_TABLE_TERM: answer = u"table"; break;
        case SQL_XOPEN_CLI_YEAR: answer = u"1995"; break;
        case SQL_COLUMN_ALIAS: case SQL_DESCRIBE_PARAMETER: case SQL_EXPRESSIONS_IN_ORDERBY: case SQL_INTEGRITY:
        case SQL_LIKE_ESCAPE_CLAUSE: case SQL_MAX_ROW_SIZE_INCLUDES_LONG:
        case SQL_MULTIPLE_ACTIVE_TXN:   // WM-7b (s12.1): one transaction per connection, many connections
            answer = u"Y"; break;
        // SQL_MULT_RESULT_SETS: one statement and one result set per call;
        // stacked statements are refused and SQLMoreResults is not exported.
        case SQL_MULT_RESULT_SETS:
        case SQL_NEED_LONG_DATA_LEN: case SQL_ORDER_BY_COLUMNS_IN_SELECT:
        case SQL_PROCEDURES: case SQL_ROW_UPDATES: case SQL_OUTER_JOINS:
            answer = u"N"; break;
        // ---- SQLUSMALLINT ------------------------------------------------------
        // WM-7b (s12.1): DML in transactions; no DDL exists.
        case SQL_TXN_CAPABLE: return put16(SQL_TC_DML);
        case SQL_DEFAULT_TXN_ISOLATION: case SQL_TXN_ISOLATION_OPTION: return put32(SQL_TXN_READ_COMMITTED);
        case SQL_INSERT_STATEMENT: return put32(SQL_IS_INSERT_LITERALS);
        case SQL_ACTIVE_ENVIRONMENTS: case SQL_CATALOG_LOCATION: case SQL_MAX_CATALOG_NAME_LEN:
        case SQL_MAX_COLUMNS_IN_GROUP_BY: case SQL_MAX_COLUMNS_IN_INDEX: case SQL_MAX_COLUMNS_IN_ORDER_BY:
        case SQL_MAX_COLUMNS_IN_SELECT: case SQL_MAX_COLUMNS_IN_TABLE: case SQL_MAX_CONCURRENT_ACTIVITIES:
        case SQL_MAX_CURSOR_NAME_LEN: case SQL_MAX_DRIVER_CONNECTIONS: case SQL_MAX_PROCEDURE_NAME_LEN:
        case SQL_MAX_SCHEMA_NAME_LEN: case SQL_MAX_TABLES_IN_SELECT: case SQL_MAX_USER_NAME_LEN:
            return put16(0);   // 0 = no fixed limit / not applicable
        case SQL_MAX_COLUMN_NAME_LEN: case SQL_MAX_IDENTIFIER_LEN: case SQL_MAX_TABLE_NAME_LEN: return put16(128);
        case SQL_CONCAT_NULL_BEHAVIOR: return put16(SQL_CB_NULL);
        case SQL_CORRELATION_NAME: return put16(SQL_CN_ANY);   // measured: FROM orders o JOIN customers c
        case SQL_CURSOR_COMMIT_BEHAVIOR: case SQL_CURSOR_ROLLBACK_BEHAVIOR: return put16(SQL_CB_PRESERVE);
        case SQL_FILE_USAGE: return put16(SQL_FILE_NOT_SUPPORTED);
        case SQL_GROUP_BY: return put16(SQL_GB_GROUP_BY_CONTAINS_SELECT);
        case SQL_IDENTIFIER_CASE: case SQL_QUOTED_IDENTIFIER_CASE: return put16(SQL_IC_MIXED);
        case SQL_NON_NULLABLE_COLUMNS: return put16(SQL_NNC_NULL);
        case SQL_NULL_COLLATION: return put16(SQL_NC_LOW);
        case SQL_ODBC_API_CONFORMANCE: return put16(SQL_OAC_LEVEL1);
        case SQL_ODBC_SQL_CONFORMANCE: return put16(SQL_OSC_MINIMUM);
        case SQL_ODBC_SAG_CLI_CONFORMANCE: return put16(SQL_OSCC_NOT_COMPLIANT);
        // ---- SQLUINTEGER ---------------------------------------------------------
        case SQL_GETDATA_EXTENSIONS: return put32(SQL_GD_ANY_COLUMN | SQL_GD_ANY_ORDER | SQL_GD_BOUND);
        case SQL_SQL_CONFORMANCE: return put32(SQL_SC_SQL92_ENTRY);
        case SQL_ODBC_INTERFACE_CONFORMANCE: return put32(SQL_OIC_CORE);
        case SQL_SCROLL_OPTIONS: return put32(SQL_SO_FORWARD_ONLY);
        case SQL_FETCH_DIRECTION: return put32(SQL_FD_FETCH_NEXT);
        case SQL_SCROLL_CONCURRENCY: return put32(SQL_SCCO_READ_ONLY);
        case SQL_FORWARD_ONLY_CURSOR_ATTRIBUTES1: return put32(SQL_CA1_NEXT);
        case SQL_FORWARD_ONLY_CURSOR_ATTRIBUTES2: return put32(SQL_CA2_READ_ONLY_CONCURRENCY);
        case SQL_CURSOR_SENSITIVITY: return put32(SQL_INSENSITIVE);
        case SQL_ASYNC_MODE: return put32(SQL_AM_NONE);
        case SQL_INDEX_KEYWORDS: return put32(SQL_IK_NONE);
        case SQL_PARAM_ARRAY_ROW_COUNTS: return put32(SQL_PARC_NO_BATCH);
        case SQL_PARAM_ARRAY_SELECTS: return put32(SQL_PAS_NO_SELECT);
        case SQL_SUBQUERIES: return put32(SQL_SQ_IN);                        // measured: WHERE x IN (SELECT ...)
        case SQL_SQL92_PREDICATES: return put32(SQL_SP_COMPARISON | SQL_SP_ISNULL);  // measured: =, <, >, IS NULL
#ifdef SQL_ASYNC_DBC_FUNCTIONS
        case SQL_ASYNC_DBC_FUNCTIONS: return put32(SQL_ASYNC_DBC_NOT_CAPABLE);
#endif
#ifdef SQL_ASYNC_NOTIFICATION
        case SQL_ASYNC_NOTIFICATION: return put32(SQL_ASYNC_NOTIFICATION_NOT_CAPABLE);
#endif
#ifdef SQL_DRIVER_AWARE_POOLING_SUPPORTED
        case SQL_DRIVER_AWARE_POOLING_SUPPORTED: return put32(SQL_DRIVER_AWARE_POOLING_NOT_CAPABLE);
#endif
        // Bitmasks and limits that are "none" for a read-only, function-free,
        // conversion-free slice. Aggregates, UNION and joins exist in SQLsel but
        // are deliberately NOT advertised: a client would then generate its own
        // SQL for them (folding), in a dialect SQLsel has not been measured on.
        case SQL_AGGREGATE_FUNCTIONS: case SQL_ALTER_DOMAIN: case SQL_ALTER_TABLE: case SQL_BATCH_ROW_COUNT:
        case SQL_BATCH_SUPPORT: case SQL_BOOKMARK_PERSISTENCE: case SQL_CATALOG_USAGE: case SQL_CONVERT_FUNCTIONS:
        case SQL_CONVERT_BIGINT: case SQL_CONVERT_BINARY: case SQL_CONVERT_BIT: case SQL_CONVERT_CHAR:
        case SQL_CONVERT_DATE: case SQL_CONVERT_DECIMAL: case SQL_CONVERT_DOUBLE: case SQL_CONVERT_FLOAT:
        case SQL_CONVERT_INTEGER: case SQL_CONVERT_INTERVAL_DAY_TIME: case SQL_CONVERT_INTERVAL_YEAR_MONTH:
        case SQL_CONVERT_LONGVARBINARY: case SQL_CONVERT_LONGVARCHAR: case SQL_CONVERT_NUMERIC: case SQL_CONVERT_REAL:
        case SQL_CONVERT_SMALLINT: case SQL_CONVERT_TIME: case SQL_CONVERT_TIMESTAMP: case SQL_CONVERT_TINYINT:
        case SQL_CONVERT_VARBINARY: case SQL_CONVERT_VARCHAR: case SQL_CONVERT_WCHAR: case SQL_CONVERT_WLONGVARCHAR:
        case SQL_CONVERT_WVARCHAR:
#ifdef SQL_CONVERT_GUID
        case SQL_CONVERT_GUID:
#endif
        case SQL_CREATE_ASSERTION: case SQL_CREATE_CHARACTER_SET: case SQL_CREATE_COLLATION: case SQL_CREATE_DOMAIN:
        case SQL_CREATE_SCHEMA: case SQL_CREATE_TABLE: case SQL_CREATE_TRANSLATION: case SQL_CREATE_VIEW:
        case SQL_DATETIME_LITERALS: case SQL_DDL_INDEX: case SQL_DROP_ASSERTION:
        case SQL_DROP_CHARACTER_SET: case SQL_DROP_COLLATION: case SQL_DROP_DOMAIN: case SQL_DROP_SCHEMA:
        case SQL_DROP_TABLE: case SQL_DROP_TRANSLATION: case SQL_DROP_VIEW: case SQL_DYNAMIC_CURSOR_ATTRIBUTES1:
        case SQL_DYNAMIC_CURSOR_ATTRIBUTES2: case SQL_INFO_SCHEMA_VIEWS:
        case SQL_KEYSET_CURSOR_ATTRIBUTES1: case SQL_KEYSET_CURSOR_ATTRIBUTES2: case SQL_LOCK_TYPES:
        case SQL_MAX_ASYNC_CONCURRENT_STATEMENTS: case SQL_MAX_BINARY_LITERAL_LEN: case SQL_MAX_CHAR_LITERAL_LEN:
        case SQL_MAX_INDEX_SIZE: case SQL_MAX_ROW_SIZE: case SQL_MAX_STATEMENT_LEN: case SQL_NUMERIC_FUNCTIONS:
        case SQL_OJ_CAPABILITIES: case SQL_POS_OPERATIONS: case SQL_POSITIONED_STATEMENTS: case SQL_SCHEMA_USAGE:
        case SQL_SQL92_DATETIME_FUNCTIONS: case SQL_SQL92_FOREIGN_KEY_DELETE_RULE: case SQL_SQL92_FOREIGN_KEY_UPDATE_RULE:
        case SQL_SQL92_GRANT: case SQL_SQL92_NUMERIC_VALUE_FUNCTIONS: case SQL_SQL92_RELATIONAL_JOIN_OPERATORS:
        case SQL_SQL92_REVOKE: case SQL_SQL92_ROW_VALUE_CONSTRUCTOR: case SQL_SQL92_STRING_FUNCTIONS:
        case SQL_SQL92_VALUE_EXPRESSIONS: case SQL_STANDARD_CLI_CONFORMANCE: case SQL_STATIC_CURSOR_ATTRIBUTES1:
        case SQL_STATIC_CURSOR_ATTRIBUTES2: case SQL_STATIC_SENSITIVITY: case SQL_STRING_FUNCTIONS:
        case SQL_SYSTEM_FUNCTIONS: case SQL_TIMEDATE_ADD_INTERVALS: case SQL_TIMEDATE_DIFF_INTERVALS:
        case SQL_TIMEDATE_FUNCTIONS: case SQL_UNION:
            return put32(0);
        default: {
            // Name the number, so a client's error message says what to add next.
            const auto message=u"Info type "+x64text::number(info)+u" is not implemented";
            return fail(&h, "HYC00", message.c_str());
        }
        }
        SQLSMALLINT chars{};
        const auto result = text(&h, answer, static_cast<SQLWCHAR*>(value), capacity / sizeof(SQLWCHAR), &chars);
        if (length) *length = chars * sizeof(SQLWCHAR); return result;
    });
}
X64_ODBC_API SQLGetFunctions(SQLHDBC id, SQLUSMALLINT function, SQLUSMALLINT* result) {
    DriverTrace trace("SQLGetFunctions",SQL_HANDLE_DBC,id);
    return call(id, SQL_HANDLE_DBC, [&](Handle& h) -> SQLRETURN {
        if (!result) return fail(&h, "HY009", u"Null function output");
        if (function == SQL_API_ODBC3_ALL_FUNCTIONS) {
            std::fill_n(result, SQL_API_ODBC3_ALL_FUNCTIONS_SIZE, 0);
            for (unsigned i=0; i<SQL_API_ODBC3_ALL_FUNCTIONS_SIZE * 16; ++i)
                if (supported(static_cast<SQLUSMALLINT>(i))) result[i >> 4] |= static_cast<SQLUSMALLINT>(1u << (i & 15));
        } else if (function == SQL_API_ALL_FUNCTIONS) {
            for (unsigned i=0; i<100; ++i) result[i] = supported(static_cast<SQLUSMALLINT>(i)) ? SQL_TRUE : SQL_FALSE;
        } else *result = supported(function) ? SQL_TRUE : SQL_FALSE;
        return SQL_SUCCESS;
    });
}

namespace {
// Catalog result sets carry ODBC SMALLINT columns (DATA_TYPE, KEY_SEQ, ...).
// No DBF type uses a lower-case code, and SELECT refuses every type outside
// CNFDLIYB, so this marker can only come from a catalog function (ODBC-011).
constexpr char CATALOG_SMALLINT = 's';
SQLSMALLINT sql_type(const dottalk::TupleColumn& c) {
    switch(c.ftype) {
    case CATALOG_SMALLINT: return SQL_SMALLINT;
    case 'M': return SQL_LONGVARCHAR; // D7: UTF-8 text, with SQL_C_WCHAR conversion on retrieval
    // D7 (ODBC-018): the session reports a binary-flagged memo as 'W'. G reads
    // as raw bytes from a FoxPro/VFP .fpt; x64 has no G storage and refuses it.
    case 'W': case 'G': return SQL_LONGVARBINARY;
    // Owner ruling 2026-12-05 (AIF-177, WM-11): an integral N is typed by its
    // width, the narrowest exact integer that holds every value it can store.
    // Access links BIGINT as Text(255) unless a per-database option is on.
    case 'N': return c.fdec ? SQL_DECIMAL : c.flen<=4 ? SQL_SMALLINT : c.flen<=9 ? SQL_INTEGER :
                     c.flen<=18 ? SQL_BIGINT : SQL_DECIMAL;
    case 'F': case 'B': return SQL_DOUBLE;
    case 'I': return SQL_INTEGER;
    case 'Y': return SQL_DECIMAL;
    case 'D': return SQL_TYPE_DATE;
    case 'T': return SQL_TYPE_TIMESTAMP;   // DQ-0250 step 5: UTC, to the millisecond
    case 'L': return SQL_BIT;
    default: return SQL_CHAR;
    }
}
// DQ-0250 step 5: a T value's text (YYYYMMDDHHMMSS, .mmm when not zero) as the
// ODBC structure, whose fraction counts nanoseconds. The text rule is the one
// the index keys use.
bool timestamp_struct(const std::string& value, SQL_TIMESTAMP_STRUCT& out) {
    std::int32_t day=0; std::uint32_t ms=0; bool inexact=false;
    if (!xindex::dtkey::parse(value,day,ms,inexact) || inexact) return false;
    int y=0,m=0,d=0;
    xindex::dtkey::detail::civil_from_julian_day(day,y,m,d);
    out.year=SQLSMALLINT(y); out.month=SQLUSMALLINT(m); out.day=SQLUSMALLINT(d);
    out.hour=SQLUSMALLINT(ms/3600000); out.minute=SQLUSMALLINT(ms/60000%60); out.second=SQLUSMALLINT(ms/1000%60);
    out.fraction=SQLUINTEGER(ms%1000)*1000000u;
    return true;
}
// DQ-0243: a C or V cell as driver text, by the engine's one reading rule
// (cli/text_show.hpp), the same the CLI shows and exports. A catalog row holds
// names, not table text: those stay the process code page (MW1).
wtext shown_text(const Handle& h, SQLUSMALLINT column, const std::string& stored) {
    if(h.catalog_result) return x64odbc_platform::ansi_to_utf16(stored);
    const auto shown=cli::shown_cell(h.result.columns[column-1],stored,h.text_table);
    // 1252 through the driver's own table, which gives the five bytes 1252
    // leaves undefined a value that can be written back (U+0081 ...), where
    // the display rule shows U+FFFD.
    if(shown==xbase::codepage::decode(xbase::codepage::kWindows1252,stored)) return x64text::cp1252_to_utf16(stored);
    wtext out;
    if(x64text::utf8_to_utf16(shown,out)) return out;
    return x64odbc_platform::ansi_to_utf16(stored);   // a double-byte page the engine has no table for
}
// DQ-0235 step 5: a number as SQL_NUMERIC_STRUCT, the digits as one 128-bit
// whole number, low byte first. The struct names its own scale. With no scale
// asked for (`desc.scale` -1) it is the column's, or the value's own when that
// has more decimals, so no digit is lost; the ODBC text says 0, which would cut
// the cents off every amount. A scale set with SQLSetDescField is kept to:
// decimals past it are cut with warning 01S07, as ODBC defines.
SQLRETURN copy_numeric(Handle& h, const std::string& number, const DescRecord& desc, int column_scale,
                       SQLPOINTER output, SQLLEN* indicator) {
    namespace ex=dottalk::expr;
    ex::ExactDecimal d;
    if(!ex::parse_exact_decimal(number,d)) {
        double v{}; const auto parsed=std::from_chars(number.data(),number.data()+number.size(),v);
        if(parsed.ptr!=number.data()+number.size() || parsed.ec==std::errc::invalid_argument)
            return fail(&h,"22018",u"Invalid numeric value");
        // An F or B value past 38 digits still has a form at 15 digits; a
        // whole number that long does not fit the structure at all.
        if(parsed.ec!=std::errc{} || !ex::exact_from_double(v,d) || d.scale>ex::kExactMaxDigits)
            return fail(&h,"22003",u"The value needs more than the 38 digits SQL_C_NUMERIC holds");
    }
    const int scale=desc.scale>=0 ? desc.scale : std::max(column_scale,d.scale);
    ex::exact_detail::Wide digits(d);
    bool cut=false;
    int at=d.scale;
    for(;at>scale;--at) cut|=digits.div_small(10)!=0;
    if(desc.scale>=0) for(;at<scale;++at) digits.mul_small(10);
    else for(;at<scale;++at) {   // the column's decimals, while they fit
        auto wider=digits; wider.mul_small(10);
        if(wider.w[4] || !ex::exact_detail::fits(wider.w[2]|std::uint64_t(wider.w[3])<<32,wider.w[0]|std::uint64_t(wider.w[1])<<32)) break;
        digits=wider;
    }
    const int precision=desc.precision ? desc.precision : ex::kExactMaxDigits;
    auto rest=digits; int count=0;
    while(!rest.zero()) { rest.div_small(10); ++count; }
    if(count>precision) return fail(&h,"22003",u"Numeric value out of range for the descriptor's precision and scale");
    SQL_NUMERIC_STRUCT out{};
    out.precision=static_cast<SQLCHAR>(precision);
    out.scale=static_cast<SQLSCHAR>(at);
    out.sign=d.negative && count ? 0 : 1;   // 1 positive, 0 negative
    for(int i=0;i<16;++i) out.val[i]=static_cast<SQLCHAR>(digits.w[i/4]>>(8*(i%4)));
    std::memcpy(output,&out,sizeof out);
    if(indicator) *indicator=sizeof out;
    if(!cut) return SQL_SUCCESS;
    fail(&h,"01S07",u"Decimals past the descriptor's scale were cut"); return SQL_SUCCESS_WITH_INFO;
}
// The digits of a SQL_NUMERIC_STRUCT as plain decimal text. False past 38.
bool numeric_struct_text(const SQL_NUMERIC_STRUCT& in, int scale, std::string& out) {
    dottalk::expr::exact_detail::Wide digits;
    for(int i=0;i<16;++i) digits.w[i/4]|=std::uint32_t(in.val[i])<<(8*(i%4));
    std::string text;
    while(!digits.zero()) text.push_back(static_cast<char>('0'+digits.div_small(10)));
    const bool negative=!in.sign && !text.empty();
    if(text.size()>size_t(dottalk::expr::kExactMaxDigits)) return false;
    while(static_cast<int>(text.size())<=scale) text.push_back('0');
    std::reverse(text.begin(),text.end());
    if(scale>0) text.insert(text.size()-size_t(scale),1,'.');
    else text.append(size_t(-scale),'0');
    out=(negative ? "-" : "")+text;
    return true;
}
// `desc`: the column's ARD record, for a bound column and SQL_ARD_TYPE only.
// SQLGetData(SQL_C_NUMERIC) uses the defaults whatever the ARD says (ODBC).
SQLRETURN copy_cell(Handle& h, SQLUSMALLINT column, SQLSMALLINT type,
                    SQLPOINTER output, SQLLEN capacity, SQLLEN* indicator, bool chunks,
                    const DescRecord* desc = nullptr) {
    if (!h.result.ok || h.current_row >= h.result.rows.size()) return fail(&h,"24000",u"No current result row");
    if (!column || column > h.result.columns.size()) return fail(&h,"07009",u"Invalid column number");
    if (capacity < 0) return fail(&h,"HY090",u"Negative buffer length");
    if (!output) return fail(&h,"HY009",u"Null data buffer");
    auto& offset=h.offsets[column];
    if (chunks && offset==size_t(-1)) return SQL_NO_DATA;
    const auto& row=h.result.rows[h.current_row];
    if (row.cell_kind(column-1)!=dottalk::TupleCellKind::Present) {
        if (!indicator) return fail(&h,"22002",u"NULL requires an indicator");
        *indicator=SQL_NULL_DATA; if(chunks) offset=size_t(-1); return SQL_SUCCESS;
    }
    auto value=row.values[column-1];
    const auto source=h.result.columns[column-1].ftype;
    if (type==SQL_C_DEFAULT) {
        const auto st=sql_type(h.result.columns[column-1]);
        type=st==SQL_BIGINT ? SQL_C_SBIGINT : st==SQL_INTEGER ? SQL_C_SLONG :
            st==SQL_DOUBLE ? SQL_C_DOUBLE : st==SQL_TYPE_DATE ? SQL_C_TYPE_DATE :
            st==SQL_TYPE_TIMESTAMP ? SQL_C_TYPE_TIMESTAMP :
            st==SQL_BIT ? SQL_C_BIT : st==SQL_SMALLINT ? SQL_C_SSHORT :
            st==SQL_LONGVARBINARY ? SQL_C_BINARY : SQL_C_CHAR; // decimal text preserves all digits
    }
    // D7 (ODBC-018): long binary data. SQL_C_BINARY moves raw bytes with no
    // terminator; a binary source read as text is hex, two characters a byte.
    if(type==SQL_C_BINARY) {
        if(source!='W' && source!='M' && source!='C') return fail(&h,"07006",u"Column cannot be converted to SQL_C_BINARY");
        const size_t start=chunks ? offset : 0;
        const size_t remain=value.size()-std::min(start,value.size());
        if(indicator) *indicator=static_cast<SQLLEN>(remain);
        const size_t n=std::min(remain,static_cast<size_t>(capacity));
        if(n) std::memcpy(output,value.data()+start,n);
        if(chunks && capacity) offset=n==remain ? size_t(-1) : start+n;
        if(n<remain) { fail(&h,"01004",u"Binary data right truncated"); return SQL_SUCCESS_WITH_INFO; }
        return SQL_SUCCESS;
    }
    if(source=='W' && (type==SQL_C_CHAR || type==SQL_C_WCHAR)) {
        static const char digits[]="0123456789ABCDEF";
        std::string hex; hex.reserve(value.size()*2);
        for(unsigned char b:value) { hex.push_back(digits[b>>4]); hex.push_back(digits[b&15]); }
        value=std::move(hex);
    }
    // WM-11: an ODBC 2 application (Access) asks with the old codes,
    // SQL_C_DATE and SQL_C_TIMESTAMP; a date read as a timestamp is midnight.
    if(type==SQL_C_DATE) type=SQL_C_TYPE_DATE;
    // DQ-0250 step 5: a T field. Its date alone is the date with warning 01S07
    // when a time of day is left out; as text it is yyyy-mm-dd hh:mm:ss, with
    // .mmm when the milliseconds are not zero (ruling MS-a), as the CLI shows it.
    if(source=='T') {
        SQL_TIMESTAMP_STRUCT t{};
        if(!timestamp_struct(value,t)) return fail(&h,"22007",u"Invalid datetime value");
        if(type==SQL_C_TIMESTAMP || type==SQL_C_TYPE_TIMESTAMP) {
            *static_cast<SQL_TIMESTAMP_STRUCT*>(output)=t;
            if(indicator) *indicator=sizeof(SQL_TIMESTAMP_STRUCT);
            if(chunks) offset=size_t(-1); return SQL_SUCCESS;
        }
        if(type==SQL_C_TYPE_DATE) {
            *static_cast<SQL_DATE_STRUCT*>(output)={t.year,t.month,t.day};
            if(indicator) *indicator=sizeof(SQL_DATE_STRUCT);
            if(chunks) offset=size_t(-1);
            if(!t.hour && !t.minute && !t.second && !t.fraction) return SQL_SUCCESS;
            fail(&h,"01S07",u"Time of day left out of a date"); return SQL_SUCCESS_WITH_INFO;
        }
        if(type!=SQL_C_CHAR && type!=SQL_C_WCHAR)
            return fail(&h,"07006",u"A datetime column converts to a timestamp, a date or text");
        char shown[40];
        std::snprintf(shown,sizeof shown,"%04d-%02d-%02d %02d:%02d:%02d",int(t.year),int(t.month),int(t.day),
                      int(t.hour),int(t.minute),int(t.second));
        value=shown;
        if(t.fraction) { std::snprintf(shown,sizeof shown,".%03d",int(t.fraction/1000000u)); value+=shown; }
    }
    if((type==SQL_C_TIMESTAMP || type==SQL_C_TYPE_TIMESTAMP) && source=='D') {
        if(value.size()!=8 || value.find_first_not_of("0123456789")!=std::string::npos)
            return fail(&h,"22007",u"Invalid date value");
        const int y=std::stoi(value.substr(0,4)),m=std::stoi(value.substr(4,2)),d=std::stoi(value.substr(6,2));
        if(y<1 || !std::chrono::year_month_day{std::chrono::year{y},std::chrono::month{unsigned(m)},std::chrono::day{unsigned(d)}}.ok())
            return fail(&h,"22007",u"Invalid calendar date");
        *static_cast<SQL_TIMESTAMP_STRUCT*>(output)={SQLSMALLINT(y),SQLUSMALLINT(m),SQLUSMALLINT(d),0,0,0,0};
        if(indicator) *indicator=sizeof(SQL_TIMESTAMP_STRUCT);
        if(chunks) offset=size_t(-1); return SQL_SUCCESS;
    }
    if(type==SQL_C_TYPE_DATE) {
        if(source!='D' || value.size()!=8 || value.find_first_not_of("0123456789")!=std::string::npos)
            return fail(&h,"22007",u"Invalid date value");
        const int y=std::stoi(value.substr(0,4)),m=std::stoi(value.substr(4,2)),d=std::stoi(value.substr(6,2));
        if(y<1 || !std::chrono::year_month_day{std::chrono::year{y},std::chrono::month{unsigned(m)},std::chrono::day{unsigned(d)}}.ok())
            return fail(&h,"22007",u"Invalid calendar date");
        *static_cast<SQL_DATE_STRUCT*>(output)={SQLSMALLINT(y),SQLUSMALLINT(m),SQLUSMALLINT(d)};
        if(indicator) *indicator=sizeof(SQL_DATE_STRUCT);
        if(chunks) offset=size_t(-1); return SQL_SUCCESS;
    }
    if(type==SQL_C_BIT) {
        const bool yes=value=="T" || value==".T." || value=="1";
        const bool no=value=="F" || value==".F." || value=="0";
        if(!yes && !no) return fail(&h,"22018",u"Invalid logical value");
        *static_cast<unsigned char*>(output)=yes ? 1 : 0;
        if(indicator) *indicator=1;
        if(chunks) offset=size_t(-1); return SQL_SUCCESS;
    }
    if (type==SQL_C_CHAR || type==SQL_C_WCHAR) {
        if(source=='D') {
            if(value.size()!=8 || value.find_first_not_of("0123456789")!=std::string::npos)
                return fail(&h,"22007",u"Invalid date value");
            value.insert(6,"-"); value.insert(4,"-");
        } else if(source=='L') {
            if(value=="T" || value==".T." || value=="1") value="1";
            else if(value=="F" || value==".F." || value=="0") value="0";
            else return fail(&h,"22018",u"Invalid logical value");
        }
        // DQ-0243 (owner card 2026-12-22 PT "Fix both now"): a C field read as
        // SQL_C_WCHAR decodes by the engine's one reading rule, the page its
        // TABLE names, not the machine's (MW1, 0.3.7 to 0.3.9). Memo text
        // stays UTF-8. SQL_C_CHAR still hands over the stored bytes.
        // Lengths and SQLGetData offsets count SQLWCHAR units of the decoded
        // text, so a double-byte code page cannot split a character.
        const bool wide_ansi=type==SQL_C_WCHAR && source!='M' &&
            std::any_of(value.begin(),value.end(),[](unsigned char c){return c>127;});
        if(type==SQL_C_WCHAR && (source=='M' || wide_ansi)) {
            if(value.size()>INT_MAX) return fail(&h,"22003",
                source=='M' ? u"Memo exceeds Unicode conversion range" : u"Text exceeds Unicode conversion range");
            wtext utf16;
            if(source=='M') {
                if(!x64text::utf8_to_utf16(value,utf16)) return fail(&h,"22018",u"Memo contains invalid UTF-8");
            } else {
                utf16=shown_text(h,column,value);
            }
            const auto wide=x64text::to_sql<SQLWCHAR>(utf16);   // AIF-203 L2: SQLWCHAR units
            const size_t start=chunks ? offset : 0;
            const size_t remain=wide.size()-std::min(start,wide.size());
            if(indicator) *indicator=static_cast<SQLLEN>(remain*sizeof(SQLWCHAR));
            const size_t slots=static_cast<size_t>(capacity)/sizeof(SQLWCHAR);
            const size_t n=slots ? std::min(remain,slots-1) : 0;
            if(slots) { std::memcpy(output,wide.data()+start,n*sizeof(SQLWCHAR)); static_cast<SQLWCHAR*>(output)[n]=0; }
            if(chunks && slots) offset=n==remain ? size_t(-1) : start+n;
            if(n<remain || !slots) { fail(&h,"01004",u"String data right truncated"); return SQL_SUCCESS_WITH_INFO; }
            return SQL_SUCCESS;
        }
        const size_t unit=type==SQL_C_WCHAR ? sizeof(SQLWCHAR) : 1;
        const size_t start=chunks ? offset : 0;
        const size_t remain=value.size()-std::min(start,value.size());
        if(indicator) *indicator=static_cast<SQLLEN>(remain*unit);
        const size_t slots=static_cast<size_t>(capacity)/unit;
        const size_t n=slots ? std::min(remain,slots-1) : 0;
        if(slots) {
            if(type==SQL_C_CHAR) { std::memcpy(output,value.data()+start,n); static_cast<char*>(output)[n]=0; }
            else { auto* dest=static_cast<SQLWCHAR*>(output); for(size_t i=0;i<n;++i) dest[i]=static_cast<unsigned char>(value[start+i]); dest[n]=0; }
        }
        if(chunks && slots) offset=n==remain ? size_t(-1) : start+n;
        if(n<remain || !slots) { fail(&h,"01004",u"String data right truncated"); return SQL_SUCCESS_WITH_INFO; }
        return SQL_SUCCESS;
    }
    const auto first=value.find_first_not_of(' '), last=value.find_last_not_of(' ');
    if(first==std::string::npos) return fail(&h,"22018",u"Blank numeric value is not NULL");
    const std::string number=value.substr(first,last-first+1);
    if(type==SQL_C_SBIGINT || type==SQL_C_SLONG || type==SQL_C_LONG || type==SQL_C_ULONG ||
       type==SQL_C_SSHORT || type==SQL_C_SHORT || type==SQL_C_USHORT) {
        long long n{}; auto parsed=std::from_chars(number.data(),number.data()+number.size(),n);
        if(parsed.ec==std::errc::result_out_of_range) return fail(&h,"22003",u"Numeric value out of range");
        if(parsed.ec!=std::errc{} || parsed.ptr!=number.data()+number.size()) return fail(&h,"22018",u"Invalid integral value");
        if(type==SQL_C_SLONG || type==SQL_C_LONG) {
            if(n<INT32_MIN || n>INT32_MAX) return fail(&h,"22003",u"32-bit numeric overflow");
            *static_cast<SQLINTEGER*>(output)=static_cast<SQLINTEGER>(n); if(indicator) *indicator=sizeof(SQLINTEGER);
        } else if(type==SQL_C_ULONG) {
            if(n<0 || n>UINT32_MAX) return fail(&h,"22003",u"Unsigned 32-bit numeric overflow");
            *static_cast<SQLUINTEGER*>(output)=static_cast<SQLUINTEGER>(n); if(indicator) *indicator=sizeof(SQLUINTEGER);
        } else if(type==SQL_C_USHORT) {
            if(n<0 || n>UINT16_MAX) return fail(&h,"22003",u"Unsigned 16-bit numeric overflow");
            *static_cast<SQLUSMALLINT*>(output)=static_cast<SQLUSMALLINT>(n); if(indicator) *indicator=sizeof(SQLUSMALLINT);
        } else if(type==SQL_C_SSHORT || type==SQL_C_SHORT) {
            if(n<INT16_MIN || n>INT16_MAX) return fail(&h,"22003",u"16-bit numeric overflow");
            *static_cast<SQLSMALLINT*>(output)=static_cast<SQLSMALLINT>(n); if(indicator) *indicator=sizeof(SQLSMALLINT);
        } else { *static_cast<SQLBIGINT*>(output)=n; if(indicator) *indicator=sizeof(SQLBIGINT); }
    } else if(type==SQL_C_DOUBLE) {
        double n{}; auto parsed=std::from_chars(number.data(),number.data()+number.size(),n);
        if(parsed.ec==std::errc::result_out_of_range || !std::isfinite(n)) return fail(&h,"22003",u"Numeric value out of range");
        if(parsed.ec!=std::errc{} || parsed.ptr!=number.data()+number.size()) return fail(&h,"22018",u"Invalid numeric value");
        *static_cast<double*>(output)=n; if(indicator) *indicator=sizeof(double);
    } else if(type==SQL_C_NUMERIC) {
        if(source=='D' || source=='W' || source=='G' || source=='M')
            return fail(&h,"07006",u"Column cannot be converted to SQL_C_NUMERIC");
        const auto& c=h.result.columns[column-1];
        const std::string digits=source!='L' ? number : number=="T" || number==".T." || number=="1" ? "1" : "0";
        const auto rc=copy_numeric(h,digits,desc ? *desc : DescRecord{},source=='Y' ? 4 : source=='N' ? c.fdec : 0,output,indicator);
        if(rc!=SQL_SUCCESS && rc!=SQL_SUCCESS_WITH_INFO) return rc;
        if(chunks) offset=size_t(-1);
        return rc;
    } else return fail(&h,"HYC00",u"C target type is not implemented");
    if(chunks) offset=size_t(-1);
    return SQL_SUCCESS;
}
}
// ---- Column attributes and catalog functions (ODBC-011) --------------------
namespace {
struct ColumnFacts {
    SQLSMALLINT concise;      // SQL_DESC_CONCISE_TYPE
    SQLSMALLINT verbose;      // SQL_DESC_TYPE
    SQLSMALLINT datetime_sub; // SQL_DESC_DATETIME_INTERVAL_CODE
    SQLULEN size;             // column size, as SQLDescribeCol reports it
    SQLSMALLINT scale;
    SQLLEN octet;             // bytes transferred for SQL_C_DEFAULT
    SQLLEN display;
    SQLSMALLINT precision;    // SQL_DESC_PRECISION
    SQLSMALLINT radix;        // 0 where not numeric
    bool is_unsigned;
    bool character;
    const x64text::wch* type_name;
};
// 0.3.3 (AIF-177): one nullability answer for a table field, shared by
// SQLColumnsW, SQLDescribeColW and SQLColAttributeW so the three can never
// disagree. They used to report SQL_NULLABLE_UNKNOWN for every field not
// declared NULL, which MSDASQL maps to "not nullable" from the catalog and
// "nullable" from a result set; SQL Server then refused every four-part name
// with Msg 7356.
// Every table field is SQL_NULLABLE:
//   - a field declared NULL holds a stored NULL;
//   - N and F: a blank number reads as NULL (owner ruling 2026-12-05);
//   - D and L: a blank reads as NULL when the connection opts in (D1,
//     attribute 12001); the default fetch refusal is unchanged;
//   - C, M, I, B, Y and the rest never read as NULL, but SQL_NO_NULLS makes
//     Access mark the linked field Required (measured 2026-12-07 over DAO:
//     every C field of CASCADE_Items became Required=True), so a new row with
//     an empty text field could no longer be saved in Access. A blank is the
//     xBase "no value", and NULL written to such a field is still refused
//     23000 by the engine, not by the client.
SQLSMALLINT column_nullability(const dottalk::TupleColumn&) {
    return SQL_NULLABLE;
}
// One description of a column, shared by SQLDescribeColW, SQLColAttributeW and
// SQLColumnsW so the three can never disagree.
ColumnFacts facts(const dottalk::TupleColumn& c, SQLULEN longest_text = 0) {
    ColumnFacts f{};
    f.concise = sql_type(c);
    f.verbose = f.concise==SQL_TYPE_DATE || f.concise==SQL_TYPE_TIMESTAMP ? SQL_DATETIME : f.concise;
    f.datetime_sub = f.concise==SQL_TYPE_DATE ? SQL_CODE_DATE : f.concise==SQL_TYPE_TIMESTAMP ? SQL_CODE_TIMESTAMP : 0;
    f.size = c.ftype=='Y' ? 19 : c.ftype=='D' ? 10 : c.ftype=='T' ? 23 : c.ftype=='L' ? 1 :
        c.ftype=='I' ? 10 : (c.ftype=='F' || c.ftype=='B') ? 15 : c.ftype==CATALOG_SMALLINT ? 5 :
        (c.ftype=='M' || c.ftype=='W' || c.ftype=='G') ? 2147483647 : std::max<SQLULEN>(1,SQLULEN(std::max(0,c.flen)));
    if (c.ftype=='C' && !c.flen) f.size = std::max<SQLULEN>(1,longest_text);
    if (c.ftype=='N' && f.concise==SQL_INTEGER) f.size = 10;
    if (c.ftype=='N' && f.concise==SQL_SMALLINT) f.size = 5;
    f.scale = static_cast<SQLSMALLINT>(c.ftype=='Y' ? 4 : c.ftype=='T' ? 3 : f.concise==SQL_DECIMAL ? c.fdec : 0);
    switch (f.concise) {
    case SQL_BIGINT:   f.octet=8; f.display=20; f.precision=SQLSMALLINT(f.size); f.radix=10; f.type_name=u"BIGINT"; break;
    case SQL_INTEGER:  f.octet=4; f.display=11; f.precision=10; f.radix=10; f.type_name=u"INTEGER"; break;
    case SQL_SMALLINT: f.octet=2; f.display=6;  f.precision=5;  f.radix=10; f.type_name=u"SMALLINT"; break;
    case SQL_DOUBLE:   f.octet=8; f.display=24; f.precision=15; f.radix=10; f.type_name=u"DOUBLE"; break;
    case SQL_DECIMAL:  f.octet=SQLLEN(f.size)+2; f.display=SQLLEN(f.size)+2;
                       // No SQL client takes a precision past 38; the display size keeps the whole text (DQ-0235).
                       if (f.size>38) f.size=38;
                       f.precision=SQLSMALLINT(f.size); f.radix=10;
                       f.type_name=c.ftype=='Y' ? u"CURRENCY" : u"DECIMAL"; break;
    case SQL_TYPE_DATE: f.octet=sizeof(SQL_DATE_STRUCT); f.display=10; f.is_unsigned=true; f.type_name=u"DATE"; break;
    // 23 characters: yyyy-mm-dd hh:mm:ss.fff. Precision and scale are the 3
    // decimals of a second.
    case SQL_TYPE_TIMESTAMP: f.octet=sizeof(SQL_TIMESTAMP_STRUCT); f.display=23; f.precision=3; f.is_unsigned=true; f.type_name=u"TIMESTAMP"; break;
    case SQL_BIT:      f.octet=1; f.display=1; f.is_unsigned=true; f.type_name=u"LOGICAL"; break;
    case SQL_LONGVARCHAR: f.octet=SQLLEN(f.size); f.display=SQLLEN(f.size); f.is_unsigned=true; f.character=true; f.type_name=u"MEMO"; break;
    case SQL_LONGVARBINARY: f.octet=SQLLEN(f.size); f.display=SQLLEN(f.size); f.is_unsigned=true; f.type_name=c.ftype=='G' ? u"GENERAL" : u"BLOB"; break;
    default:           f.octet=SQLLEN(f.size); f.display=SQLLEN(f.size); f.is_unsigned=true; f.character=true; f.type_name=u"CHAR"; break;
    }
    return f;
}
ColumnFacts result_facts(const Handle& h, size_t index) {
    const auto& c=h.result.columns[index];
    SQLULEN longest=0;
    if (c.ftype=='C' && !c.flen)
        for (const auto& row:h.result.rows) if (index<row.values.size()) longest=std::max(longest,SQLULEN(row.values[index].size()));
    return facts(c,longest);
}
// Engine text (names, messages) as driver text: the ANSI code page (MW1);
// before 0.3.6 this sign-extended bytes 0x80-0xFF (LX-m).
wtext widen(const std::string& s) { return x64odbc_platform::ansi_to_utf16(s); }

// SQLSEL retains alias.field for resolution. Only shorten that exact shape at
// the ODBC metadata boundary: AS labels are simple identifiers in SQLSEL, and
// expression labels (including decimal points and dotted references) stay intact.
wtext result_label(const dottalk::TupleColumn& c) {
    const auto dot=c.name.find('.');
    auto identifier=[](const std::string& value) {
        auto initial=[](char ch) { return (ch>='A' && ch<='Z') ||
            (ch>='a' && ch<='z') || ch=='_'; };
        if(value.empty() || !initial(value.front())) return false;
        return std::all_of(value.begin(),value.end(),[&](char ch) {
            return initial(ch) || (ch>='0' && ch<='9');
        });
    };
    if(dot!=std::string::npos && identifier(c.name.substr(0,dot)) &&
       identifier(c.name.substr(dot+1))) return widen(c.name.substr(dot+1));
    return widen(c.name);
}

// Catalog arguments: NULL and empty mean "not given". Non-ASCII text cannot
// name anything under this driver's simple-name rule, so it matches nothing.
struct CatalogArg { bool given=false; bool ascii=true; std::string text; };
bool catalog_arg(Handle& h, const SQLWCHAR* value, SQLSMALLINT length, CatalogArg& out) {
    out={};
    if (!value) return true;
    if (length<0 && length!=SQL_NTS) { fail(&h,"HY090",u"Invalid catalog argument length"); return false; }
    const size_t n=length==SQL_NTS ? x64text::sql_len(value) : size_t(length);
    for (size_t i=0;i<n;++i) {
        if (value[i]>127 || value[i]==0) out.ascii=false;
        else out.text+=static_cast<char>(value[i]);
    }
    out.given=n>0;
    return true;
}
char fold(char c) { return c>='a' && c<='z' ? char(c-('a'-'A')) : c; }
// ODBC search pattern: % any run, _ any one character, \ escapes the next.
// Case-insensitive, matching how SELECT resolves table and column names.
bool like(const std::string& pattern, const std::string& value, size_t p=0, size_t v=0) {
    while (p<pattern.size()) {
        const char c=pattern[p];
        if (c=='%') {
            while (p<pattern.size() && pattern[p]=='%') ++p;
            if (p==pattern.size()) return true;
            for (size_t k=v;k<=value.size();++k) if (like(pattern,value,p,k)) return true;
            return false;
        }
        if (v==value.size()) return false;
        if (c=='\\' && p+1<pattern.size()) { if (fold(pattern[p+1])!=fold(value[v])) return false; p+=2; ++v; continue; }
        if (c!='_' && fold(c)!=fold(value[v])) return false;
        ++p; ++v;
    }
    return v==value.size();
}
bool matches_pattern(const CatalogArg& a, const std::string& value) {
    return !a.given || (a.ascii && like(a.text,value));
}
// This driver has no catalogs or schemas: an argument naming one matches only
// when it is absent or a pattern that matches everything.
bool no_catalog_filter(const CatalogArg& a) {
    return !a.given || (a.ascii && a.text.find_first_not_of('%')==std::string::npos);
}
bool same_name(const std::string& a, const std::string& b) {
    return a.size()==b.size() && std::equal(a.begin(),a.end(),b.begin(),[](char x,char y){return fold(x)==fold(y);});
}
dottalk::TupleColumn catalog_column(const char* name, char type, int length, bool nullable) {
    dottalk::TupleColumn c;
    c.name=name; c.area_slot=-1; c.field=name; c.ftype=type; c.flen=length; c.fdec=0; c.nullable=nullable;
    return c;
}
using CatalogCell = std::optional<std::string>;
void catalog_row(sqlsel::QueryResult& r, std::vector<CatalogCell> cells) {
    dottalk::TupleRow row;
    for (auto& cell:cells) {
        row.values.push_back(cell ? std::move(*cell) : std::string());
        row.cell_kinds.push_back(cell ? dottalk::TupleCellKind::Present : dottalk::TupleCellKind::Null);
    }
    r.rows.push_back(std::move(row));
}
SQLRETURN open_catalog(Handle& h, sqlsel::QueryResult&& r) {
    r.ok=true;
    h.result=std::move(r); h.base_tables.clear(); h.labels.clear(); h.catalog_result=true; h.next_row=0; h.current_row=size_t(-1); h.offsets.clear();
    return h.diagnostics.empty() ? SQL_SUCCESS : SQL_SUCCESS_WITH_INFO;
}
x64odbc::Session* catalog_session(Handle& h) {
    auto* dbc=find(h.parent,SQL_HANDLE_DBC);
    if (!dbc || !dbc->session) { fail(&h,"08003",u"Connection is not open"); return nullptr; }
    if (h.result.ok) { fail(&h,"24000",u"Close the active cursor before a catalog call"); return nullptr; }
    h.prepared_sql.clear();
    return dbc->session.get();
}
std::vector<std::string> sorted_tables(x64odbc::Session& s) {
    auto names=s.list_tables();
    std::sort(names.begin(),names.end(),[](const std::string& a,const std::string& b){
        return std::lexicographical_compare(a.begin(),a.end(),b.begin(),b.end(),[](char x,char y){return fold(x)<fold(y);});
    });
    return names;
}
std::string number(long long v) { return std::to_string(v); }
}
void describe_prepared(SQLHSTMT id, Handle& h);   // WM-11, below SQLExecute
// WM-11: the base table of result column `column` (1-based), or empty.
std::string base_table(const Handle& h, SQLUSMALLINT column) {
    return column>=1 && column<=h.base_tables.size() ? h.base_tables[column-1] : std::string();
}
// WM-11: the column is its base table's x64 PRIMARY field. The engine mints
// that value when a row is created and refuses any write to it (23000), so a
// client must treat it as auto-unique and read-only: .NET's OdbcCommandBuilder
// then leaves it out of INSERT and of UPDATE's SET list, and keys on it.
bool column_is_primary(const Handle& h, SQLUSMALLINT column) {
    const auto table=base_table(h,column);
    if (table.empty() || column>h.result.columns.size()) return false;
    const auto* dbc=find(h.parent,SQL_HANDLE_DBC);
    if (!dbc || !dbc->session) return false;
    const auto& field=h.result.columns[column-1].field;
    try {
        for (const auto& fi:dbc->session->describe_table(table))
            if (fi.primary && same_name(fi.name,field)) return true;
    } catch (const x64odbc::Error&) {}
    return false;
}
// 0.3.3: nullability of result column `column` (1-based). A catalog column
// (SQLTables, SQLColumns...) answers its own exact flag. A table field answers
// as SQLColumnsW does for it (the SQL Server 7356 fix depends on that), and an
// expression, aggregate or outer-join column may be NULL: all SQL_NULLABLE.
SQLSMALLINT result_nullability(const Handle& h, SQLUSMALLINT column) {
    const auto& c=h.result.columns[column-1];
    if (h.catalog_result) return c.nullable ? SQL_NULLABLE : SQL_NO_NULLS;
    return column_nullability(c);
}
X64_ODBC_API SQLColAttributeW(SQLHSTMT id, SQLUSMALLINT column, SQLUSMALLINT field, SQLPOINTER text_out,
                              SQLSMALLINT capacity, SQLSMALLINT* length, SQLLEN* numeric) {
    DriverTrace trace("SQLColAttributeW",SQL_HANDLE_STMT,id);
    return call(id,SQL_HANDLE_STMT,[&](Handle& h)->SQLRETURN {
        const auto put=[&](SQLLEN v)->SQLRETURN { if (numeric) *numeric=v; return SQL_SUCCESS; };
        const auto put_text=[&](const wtext& v)->SQLRETURN {
            if (capacity<0) return fail(&h,"HY090",u"Invalid attribute buffer length");
            SQLSMALLINT chars{};
            const auto rc=text(&h,v,static_cast<SQLWCHAR*>(text_out),SQLSMALLINT(capacity/SQLSMALLINT(sizeof(SQLWCHAR))),&chars);
            if (length) *length=SQLSMALLINT(chars*sizeof(SQLWCHAR));
            return rc;
        };
        describe_prepared(id,h);
        if (field==SQL_DESC_COUNT || field==SQL_COLUMN_COUNT) return put(SQLLEN(h.result.columns.size()));
        if (!h.result.ok && h.result.columns.empty()) return fail(&h,"HY010",u"No result set is described");
        if (!column) return fail(&h,"07009",u"Bookmarks are unsupported");
        if (column>h.result.columns.size()) return fail(&h,"07009",u"Invalid column number");
        const auto& c=h.result.columns[column-1];
        const auto f=result_facts(h,column-1);
        switch (field) {
        case SQL_DESC_NAME: case SQL_COLUMN_NAME: return put_text(result_label(c));
        // AIF-201 U5b: LABEL is the column's title. A stored caption when the
        // column copies a field that has one (Session::last_select_labels),
        // else the name, as ODBC says a column with no label reports.
        case SQL_DESC_LABEL:
            if (column<=h.labels.size() && !h.labels[column-1].empty()) return put_text(widen(h.labels[column-1]));
            return put_text(result_label(c));
        // The field the column copies, even under an AS alias (owner 2026-12-15:
        // it used to return the alias). TupleColumn.source is the origin the SQL
        // core records (AIF-201 U5b); a column with none (an expression) keeps
        // the old answer. BASE_TABLE_NAME stays one-table only (WM-11).
        case SQL_DESC_BASE_COLUMN_NAME: {
            if (const auto* origin=dottalk::column_source(c.source)) return put_text(widen(origin->field));
            return put_text(widen(c.field.empty() ? c.name : c.field));
        }
        case SQL_DESC_TABLE_NAME: case SQL_DESC_BASE_TABLE_NAME: return put_text(widen(base_table(h,column)));
        case SQL_DESC_SCHEMA_NAME: case SQL_DESC_CATALOG_NAME: return put_text(u"");
        case SQL_DESC_TYPE_NAME: case SQL_DESC_LOCAL_TYPE_NAME: return put_text(f.type_name);
        case SQL_DESC_LITERAL_PREFIX: case SQL_DESC_LITERAL_SUFFIX: return put_text(f.character ? u"'" : u"");
        case SQL_DESC_CONCISE_TYPE: return put(app_type(h,f.concise));   // == SQL_COLUMN_TYPE (2)
        case SQL_DESC_TYPE: return put(f.verbose);
        case SQL_DESC_DATETIME_INTERVAL_CODE: return put(f.datetime_sub);
        case SQL_DESC_LENGTH: return put(SQLLEN(f.size));
        case SQL_COLUMN_LENGTH: case SQL_DESC_OCTET_LENGTH: return put(f.octet);
        case SQL_COLUMN_PRECISION: return put(SQLLEN(f.size));
        case SQL_DESC_PRECISION: return put(f.precision);
        case SQL_COLUMN_SCALE: case SQL_DESC_SCALE: return put(f.scale);
        case SQL_DESC_DISPLAY_SIZE: return put(f.display);
        case SQL_DESC_NUM_PREC_RADIX: return put(f.radix);
        case SQL_COLUMN_NULLABLE: case SQL_DESC_NULLABLE: return put(result_nullability(h,column));
        case SQL_DESC_UNNAMED: return put(c.name.empty() ? SQL_UNNAMED : SQL_NAMED);
        case SQL_DESC_UNSIGNED: return put(f.is_unsigned ? SQL_TRUE : SQL_FALSE);
        case SQL_DESC_FIXED_PREC_SCALE: return put(c.ftype=='Y' ? SQL_TRUE : SQL_FALSE);
        case SQL_DESC_CASE_SENSITIVE: return put(f.character ? SQL_TRUE : SQL_FALSE);
        case SQL_DESC_AUTO_UNIQUE_VALUE: return put(column_is_primary(h,column) ? SQL_TRUE : SQL_FALSE);
        case SQL_DESC_UPDATABLE: {
            // WM-11: a plain field of one table, on a connection that may write.
            const auto* dbc=find(h.parent,SQL_HANDLE_DBC);
            const bool writes=dbc && dbc->session && dbc->session->read_write() && !dbc->access_read_only;
            return put(writes && !base_table(h,column).empty() && !column_is_primary(h,column) ? SQL_ATTR_READWRITE_UNKNOWN : SQL_ATTR_READONLY);
        }
        case SQL_DESC_SEARCHABLE: return put(f.concise==SQL_LONGVARCHAR || f.concise==SQL_LONGVARBINARY ? SQL_PRED_NONE : f.character ? SQL_PRED_SEARCHABLE : SQL_PRED_BASIC);
        default: return fail(&h,"HY091",u"Column attribute is not implemented");
        }
    });
}
X64_ODBC_API SQLTablesW(SQLHSTMT id, SQLWCHAR* catalog, SQLSMALLINT catalog_len, SQLWCHAR* schema, SQLSMALLINT schema_len,
                        SQLWCHAR* table, SQLSMALLINT table_len, SQLWCHAR* types, SQLSMALLINT types_len) {
    DriverTrace trace("SQLTablesW",SQL_HANDLE_STMT,id);
    return call(id,SQL_HANDLE_STMT,[&](Handle& h)->SQLRETURN {
        auto* session=catalog_session(h); if (!session) return SQL_ERROR;
        CatalogArg cat, sch, tab, typ;
        if (!catalog_arg(h,catalog,catalog_len,cat) || !catalog_arg(h,schema,schema_len,sch) ||
            !catalog_arg(h,table,table_len,tab) || !catalog_arg(h,types,types_len,typ)) return SQL_ERROR;
        sqlsel::QueryResult r;
        r.columns={catalog_column("TABLE_CAT",'C',128,true), catalog_column("TABLE_SCHEM",'C',128,true),
                   catalog_column("TABLE_NAME",'C',128,false), catalog_column("TABLE_TYPE",'C',32,false),
                   catalog_column("REMARKS",'C',254,true)};
        // The three enumeration forms of SQLTables. No catalogs or schemas exist.
        if (cat.given && cat.text=="%" && !sch.given && !tab.given) return open_catalog(h,std::move(r));
        if (sch.given && sch.text=="%" && !cat.given && !tab.given) return open_catalog(h,std::move(r));
        if (typ.given && typ.text=="%" && !cat.given && !sch.given && !tab.given) {
            catalog_row(r,{std::nullopt,std::nullopt,std::string(),std::string("TABLE"),std::nullopt});
            return open_catalog(h,std::move(r));
        }
        if (!no_catalog_filter(cat) || !no_catalog_filter(sch)) return open_catalog(h,std::move(r));
        // TableType is a comma-separated list, each value optionally quoted.
        bool want_tables=!typ.given;
        if (typ.given && typ.ascii) {
            size_t start=0;
            while (start<=typ.text.size()) {
                auto end=typ.text.find(',',start); if (end==std::string::npos) end=typ.text.size();
                std::string item=typ.text.substr(start,end-start);
                item.erase(0,item.find_first_not_of(" '"));
                const auto last=item.find_last_not_of(" '"); item.erase(last==std::string::npos ? 0 : last+1);
                if (same_name(item,"TABLE") || item=="%") want_tables=true;
                start=end+1;
            }
        }
        if (want_tables) for (const auto& name:sorted_tables(*session))
            if (matches_pattern(tab,name)) catalog_row(r,{std::nullopt,std::nullopt,name,std::string("TABLE"),std::nullopt});
        return open_catalog(h,std::move(r));
    });
}
X64_ODBC_API SQLColumnsW(SQLHSTMT id, SQLWCHAR* catalog, SQLSMALLINT catalog_len, SQLWCHAR* schema, SQLSMALLINT schema_len,
                         SQLWCHAR* table, SQLSMALLINT table_len, SQLWCHAR* column, SQLSMALLINT column_len) {
    DriverTrace trace("SQLColumnsW",SQL_HANDLE_STMT,id);
    return call(id,SQL_HANDLE_STMT,[&](Handle& h)->SQLRETURN {
        auto* session=catalog_session(h); if (!session) return SQL_ERROR;
        CatalogArg cat, sch, tab, col;
        if (!catalog_arg(h,catalog,catalog_len,cat) || !catalog_arg(h,schema,schema_len,sch) ||
            !catalog_arg(h,table,table_len,tab) || !catalog_arg(h,column,column_len,col)) return SQL_ERROR;
        sqlsel::QueryResult r;
        r.columns={catalog_column("TABLE_CAT",'C',128,true), catalog_column("TABLE_SCHEM",'C',128,true),
                   catalog_column("TABLE_NAME",'C',128,false), catalog_column("COLUMN_NAME",'C',128,false),
                   catalog_column("DATA_TYPE",CATALOG_SMALLINT,0,false), catalog_column("TYPE_NAME",'C',32,false),
                   catalog_column("COLUMN_SIZE",'I',4,true), catalog_column("BUFFER_LENGTH",'I',4,true),
                   catalog_column("DECIMAL_DIGITS",CATALOG_SMALLINT,0,true), catalog_column("NUM_PREC_RADIX",CATALOG_SMALLINT,0,true),
                   catalog_column("NULLABLE",CATALOG_SMALLINT,0,false), catalog_column("REMARKS",'C',254,true),
                   catalog_column("COLUMN_DEF",'C',254,true), catalog_column("SQL_DATA_TYPE",CATALOG_SMALLINT,0,false),
                   catalog_column("SQL_DATETIME_SUB",CATALOG_SMALLINT,0,true), catalog_column("CHAR_OCTET_LENGTH",'I',4,true),
                   catalog_column("ORDINAL_POSITION",'I',4,false), catalog_column("IS_NULLABLE",'C',3,true)};
        if (!no_catalog_filter(cat) || !no_catalog_filter(sch)) return open_catalog(h,std::move(r));
        for (const auto& name:sorted_tables(*session)) {
            if (!matches_pattern(tab,name)) continue;
            std::vector<x64odbc::FieldInfo> fields;
            try { fields=session->describe_table(name); }
            catch (const x64odbc::Error&) {
                h.diagnostics.push_back({"01000",u"Table could not be described and was left out: "+widen(name)});
                continue;
            }
            long long ordinal=0;
            for (const auto& fi:fields) {
                ++ordinal;
                if (!matches_pattern(col,fi.name)) continue;
                dottalk::TupleColumn tc=catalog_column(fi.name.c_str(),fi.type,int(fi.length),fi.nullable);
                tc.fdec=fi.decimals;
                const bool known=std::string("CNFDLIYBTMWG").find(fi.type)!=std::string::npos;
                const auto f=facts(tc);
                const bool numeric=f.radix!=0;
                const SQLSMALLINT nulls=column_nullability(tc);
                catalog_row(r,{std::nullopt,std::nullopt,name,fi.name,
                    number(known ? app_type(h,f.concise) : SQL_UNKNOWN_TYPE),
                    known ? x64text::narrow_units(f.type_name) : std::string("X64_")+fi.type,
                    number(known ? SQLLEN(f.size) : SQLLEN(fi.length)), number(known ? f.octet : SQLLEN(fi.length)),
                    numeric || fi.type=='T' ? CatalogCell(number(f.scale)) : std::nullopt,
                    numeric ? CatalogCell(number(f.radix)) : std::nullopt,
                    // REMARKS: the field's stored help text (AIF-201 U5a), else NULL.
                    number(nulls), fi.help.empty() ? CatalogCell(std::nullopt) : CatalogCell(fi.help),
                    // COLUMN_DEF: the field's DEFAULT rule (AIF-184 RD3), else NULL.
                    fi.column_def.empty() ? CatalogCell(std::nullopt) : CatalogCell(fi.column_def),
                    number(known ? f.verbose : SQL_UNKNOWN_TYPE),
                    f.datetime_sub ? CatalogCell(number(f.datetime_sub)) : std::nullopt,
                    f.character ? CatalogCell(number(f.octet)) : std::nullopt,
                    number(ordinal), std::string(nulls==SQL_NULLABLE ? "YES" : "NO")});
            }
        }
        return open_catalog(h,std::move(r));
    });
}
X64_ODBC_API SQLPrimaryKeysW(SQLHSTMT id, SQLWCHAR* catalog, SQLSMALLINT catalog_len, SQLWCHAR* schema, SQLSMALLINT schema_len,
                             SQLWCHAR* table, SQLSMALLINT table_len) {
    DriverTrace trace("SQLPrimaryKeysW",SQL_HANDLE_STMT,id);
    return call(id,SQL_HANDLE_STMT,[&](Handle& h)->SQLRETURN {
        auto* session=catalog_session(h); if (!session) return SQL_ERROR;
        if (!table) return fail(&h,"HY009",u"SQLPrimaryKeys requires a table name");
        CatalogArg cat, sch, tab;
        if (!catalog_arg(h,catalog,catalog_len,cat) || !catalog_arg(h,schema,schema_len,sch) ||
            !catalog_arg(h,table,table_len,tab)) return SQL_ERROR;
        sqlsel::QueryResult r;
        r.columns={catalog_column("TABLE_CAT",'C',128,true), catalog_column("TABLE_SCHEM",'C',128,true),
                   catalog_column("TABLE_NAME",'C',128,false), catalog_column("COLUMN_NAME",'C',128,false),
                   catalog_column("KEY_SEQ",CATALOG_SMALLINT,0,false), catalog_column("PK_NAME",'C',128,true)};
        // TableName is an ordinary argument here, not a pattern: exact, case-insensitive.
        if (!no_catalog_filter(cat) || !no_catalog_filter(sch) || !tab.given || !tab.ascii) return open_catalog(h,std::move(r));
        for (const auto& name:sorted_tables(*session)) {
            if (!same_name(name,tab.text)) continue;
            try {
                // DQ-0149 K1: one row per key part, KEY_SEQ 1..N in key order. A
                // one-field key reads exactly as before (KEY_SEQ 1).
                std::vector<std::pair<int,std::string>> parts;
                for (const auto& fi:session->describe_table(name))
                    if (fi.key_seq > 0) parts.emplace_back(static_cast<int>(fi.key_seq), fi.name);
                std::sort(parts.begin(),parts.end());
                for (const auto& p:parts)
                    catalog_row(r,{std::nullopt,std::nullopt,name,p.second,std::to_string(p.first),std::nullopt});
            } catch (const x64odbc::Error&) {
                h.diagnostics.push_back({"01000",u"Table could not be described: "+widen(name)});
            }
            break;
        }
        return open_catalog(h,std::move(r));
    });
}

// 0.3.4 (AIF-177): DBeaver's JDBC-ODBC bridge calls these for the ER diagram,
// a table's Foreign Keys tab and the Procedures node; without the exports the
// Driver Manager answered IM001. x64base declares no foreign keys and has no
// stored procedures, so each returns the standard ODBC 3 result set, empty.
X64_ODBC_API SQLForeignKeysW(SQLHSTMT id, SQLWCHAR* pk_catalog, SQLSMALLINT pk_catalog_len, SQLWCHAR* pk_schema, SQLSMALLINT pk_schema_len,
                             SQLWCHAR* pk_table, SQLSMALLINT pk_table_len, SQLWCHAR* fk_catalog, SQLSMALLINT fk_catalog_len,
                             SQLWCHAR* fk_schema, SQLSMALLINT fk_schema_len, SQLWCHAR* fk_table, SQLSMALLINT fk_table_len) {
    DriverTrace trace("SQLForeignKeysW",SQL_HANDLE_STMT,id);
    return call(id,SQL_HANDLE_STMT,[&](Handle& h)->SQLRETURN {
        auto* session=catalog_session(h); if (!session) return SQL_ERROR;
        if (!pk_table && !fk_table) return fail(&h,"HY009",u"SQLForeignKeys requires a primary-key or foreign-key table name");
        CatalogArg a;
        if (!catalog_arg(h,pk_catalog,pk_catalog_len,a) || !catalog_arg(h,pk_schema,pk_schema_len,a) ||
            !catalog_arg(h,pk_table,pk_table_len,a) || !catalog_arg(h,fk_catalog,fk_catalog_len,a) ||
            !catalog_arg(h,fk_schema,fk_schema_len,a) || !catalog_arg(h,fk_table,fk_table_len,a)) return SQL_ERROR;
        sqlsel::QueryResult r;
        r.columns={catalog_column("PKTABLE_CAT",'C',128,true), catalog_column("PKTABLE_SCHEM",'C',128,true),
                   catalog_column("PKTABLE_NAME",'C',128,false), catalog_column("PKCOLUMN_NAME",'C',128,false),
                   catalog_column("FKTABLE_CAT",'C',128,true), catalog_column("FKTABLE_SCHEM",'C',128,true),
                   catalog_column("FKTABLE_NAME",'C',128,false), catalog_column("FKCOLUMN_NAME",'C',128,false),
                   catalog_column("KEY_SEQ",CATALOG_SMALLINT,0,false), catalog_column("UPDATE_RULE",CATALOG_SMALLINT,0,true),
                   catalog_column("DELETE_RULE",CATALOG_SMALLINT,0,true), catalog_column("FK_NAME",'C',128,true),
                   catalog_column("PK_NAME",'C',128,true), catalog_column("DEFERRABILITY",CATALOG_SMALLINT,0,true)};
        return open_catalog(h,std::move(r));
    });
}
X64_ODBC_API SQLProceduresW(SQLHSTMT id, SQLWCHAR* catalog, SQLSMALLINT catalog_len, SQLWCHAR* schema, SQLSMALLINT schema_len,
                            SQLWCHAR* procedure, SQLSMALLINT procedure_len) {
    DriverTrace trace("SQLProceduresW",SQL_HANDLE_STMT,id);
    return call(id,SQL_HANDLE_STMT,[&](Handle& h)->SQLRETURN {
        auto* session=catalog_session(h); if (!session) return SQL_ERROR;
        CatalogArg a;
        if (!catalog_arg(h,catalog,catalog_len,a) || !catalog_arg(h,schema,schema_len,a) ||
            !catalog_arg(h,procedure,procedure_len,a)) return SQL_ERROR;
        sqlsel::QueryResult r;
        r.columns={catalog_column("PROCEDURE_CAT",'C',128,true), catalog_column("PROCEDURE_SCHEM",'C',128,true),
                   catalog_column("PROCEDURE_NAME",'C',128,false), catalog_column("NUM_INPUT_PARAMS",'I',4,true),
                   catalog_column("NUM_OUTPUT_PARAMS",'I',4,true), catalog_column("NUM_RESULT_SETS",'I',4,true),
                   catalog_column("REMARKS",'C',254,true), catalog_column("PROCEDURE_TYPE",CATALOG_SMALLINT,0,true)};
        return open_catalog(h,std::move(r));
    });
}
X64_ODBC_API SQLProcedureColumnsW(SQLHSTMT id, SQLWCHAR* catalog, SQLSMALLINT catalog_len, SQLWCHAR* schema, SQLSMALLINT schema_len,
                                  SQLWCHAR* procedure, SQLSMALLINT procedure_len, SQLWCHAR* column, SQLSMALLINT column_len) {
    DriverTrace trace("SQLProcedureColumnsW",SQL_HANDLE_STMT,id);
    return call(id,SQL_HANDLE_STMT,[&](Handle& h)->SQLRETURN {
        auto* session=catalog_session(h); if (!session) return SQL_ERROR;
        CatalogArg a;
        if (!catalog_arg(h,catalog,catalog_len,a) || !catalog_arg(h,schema,schema_len,a) ||
            !catalog_arg(h,procedure,procedure_len,a) || !catalog_arg(h,column,column_len,a)) return SQL_ERROR;
        sqlsel::QueryResult r;
        r.columns={catalog_column("PROCEDURE_CAT",'C',128,true), catalog_column("PROCEDURE_SCHEM",'C',128,true),
                   catalog_column("PROCEDURE_NAME",'C',128,false), catalog_column("COLUMN_NAME",'C',128,false),
                   catalog_column("COLUMN_TYPE",CATALOG_SMALLINT,0,false), catalog_column("DATA_TYPE",CATALOG_SMALLINT,0,false),
                   catalog_column("TYPE_NAME",'C',128,false), catalog_column("COLUMN_SIZE",'I',4,true),
                   catalog_column("BUFFER_LENGTH",'I',4,true), catalog_column("DECIMAL_DIGITS",CATALOG_SMALLINT,0,true),
                   catalog_column("NUM_PREC_RADIX",CATALOG_SMALLINT,0,true), catalog_column("NULLABLE",CATALOG_SMALLINT,0,false),
                   catalog_column("REMARKS",'C',254,true), catalog_column("COLUMN_DEF",'C',254,true),
                   catalog_column("SQL_DATA_TYPE",CATALOG_SMALLINT,0,false), catalog_column("SQL_DATETIME_SUB",CATALOG_SMALLINT,0,true),
                   catalog_column("CHAR_OCTET_LENGTH",'I',4,true), catalog_column("ORDINAL_POSITION",'I',4,false),
                   catalog_column("IS_NULLABLE",'C',3,true)};
        return open_catalog(h,std::move(r));
    });
}

// WM-11 (AIF-177): Access asks which columns identify a row before it lets a
// linked table be edited. SQL_BEST_ROWID: the table's declared PRIMARY key,
// valid for the session (the file mints it once and refuses writes to it).
// SQL_ROWVER: none; nothing changes a column on its own when a row is written.
X64_ODBC_API SQLSpecialColumnsW(SQLHSTMT id, SQLUSMALLINT kind, SQLWCHAR* catalog, SQLSMALLINT catalog_len,
                                SQLWCHAR* schema, SQLSMALLINT schema_len, SQLWCHAR* table, SQLSMALLINT table_len,
                                SQLUSMALLINT scope, SQLUSMALLINT nullable) {
    DriverTrace trace("SQLSpecialColumnsW",SQL_HANDLE_STMT,id);
    return call(id,SQL_HANDLE_STMT,[&](Handle& h)->SQLRETURN {
        auto* session=catalog_session(h); if (!session) return SQL_ERROR;
        if (kind!=SQL_BEST_ROWID && kind!=SQL_ROWVER) return fail(&h,"HY097",u"Column type out of range");
        if (scope!=SQL_SCOPE_CURROW && scope!=SQL_SCOPE_TRANSACTION && scope!=SQL_SCOPE_SESSION)
            return fail(&h,"HY098",u"Scope out of range");
        if (nullable!=SQL_NO_NULLS && nullable!=SQL_NULLABLE) return fail(&h,"HY099",u"Nullable type out of range");
        if (!table) return fail(&h,"HY009",u"SQLSpecialColumns requires a table name");
        CatalogArg cat, sch, tab;
        if (!catalog_arg(h,catalog,catalog_len,cat) || !catalog_arg(h,schema,schema_len,sch) ||
            !catalog_arg(h,table,table_len,tab)) return SQL_ERROR;
        sqlsel::QueryResult r;
        r.columns={catalog_column("SCOPE",CATALOG_SMALLINT,0,true), catalog_column("COLUMN_NAME",'C',128,false),
                   catalog_column("DATA_TYPE",CATALOG_SMALLINT,0,false), catalog_column("TYPE_NAME",'C',32,false),
                   catalog_column("COLUMN_SIZE",'I',4,true), catalog_column("BUFFER_LENGTH",'I',4,true),
                   catalog_column("DECIMAL_DIGITS",CATALOG_SMALLINT,0,true), catalog_column("PSEUDO_COLUMN",CATALOG_SMALLINT,0,true)};
        if (kind==SQL_ROWVER || !no_catalog_filter(cat) || !no_catalog_filter(sch) || !tab.given || !tab.ascii)
            return open_catalog(h,std::move(r));
        for (const auto& name:sorted_tables(*session)) {
            if (!same_name(name,tab.text)) continue;
            try {
                for (const auto& fi:session->describe_table(name)) {
                    if (!fi.primary) continue;
                    dottalk::TupleColumn tc=catalog_column(fi.name.c_str(),fi.type,int(fi.length),fi.nullable);
                    tc.fdec=fi.decimals;
                    const auto f=facts(tc);
                    catalog_row(r,{number(SQL_SCOPE_SESSION),fi.name,number(app_type(h,f.concise)),
                        x64text::narrow_units(f.type_name),
                        number(SQLLEN(f.size)),number(f.octet),
                        f.radix || fi.type=='T' ? CatalogCell(number(f.scale)) : std::nullopt,number(SQL_PC_NOT_PSEUDO)});
                }
            } catch (const x64odbc::Error&) {
                h.diagnostics.push_back({"01000",u"Table could not be described: "+widen(name)});
            }
            break;
        }
        return open_catalog(h,std::move(r));
    });
}

// WM-11 (AIF-177): Access reads a linked table's indexes to find its unique
// key. Reported: the declared PRIMARY key, as a unique index named PRIMARY and
// always first (Access takes the first unique index it is given), then the
// table's UNIQUE keys (SYSKEY) by name, one row per field.
// Index tags (CNX/CDX/INX) are not reported yet; a gap, not a refusal.
X64_ODBC_API SQLStatisticsW(SQLHSTMT id, SQLWCHAR* catalog, SQLSMALLINT catalog_len, SQLWCHAR* schema, SQLSMALLINT schema_len,
                            SQLWCHAR* table, SQLSMALLINT table_len, SQLUSMALLINT unique, SQLUSMALLINT reserved) {
    DriverTrace trace("SQLStatisticsW",SQL_HANDLE_STMT,id);
    return call(id,SQL_HANDLE_STMT,[&](Handle& h)->SQLRETURN {
        auto* session=catalog_session(h); if (!session) return SQL_ERROR;
        if (unique!=SQL_INDEX_UNIQUE && unique!=SQL_INDEX_ALL) return fail(&h,"HY100",u"Uniqueness option type out of range");
        if (reserved!=SQL_ENSURE && reserved!=SQL_QUICK) return fail(&h,"HY101",u"Accuracy option type out of range");
        if (!table) return fail(&h,"HY009",u"SQLStatistics requires a table name");
        CatalogArg cat, sch, tab;
        if (!catalog_arg(h,catalog,catalog_len,cat) || !catalog_arg(h,schema,schema_len,sch) ||
            !catalog_arg(h,table,table_len,tab)) return SQL_ERROR;
        sqlsel::QueryResult r;
        r.columns={catalog_column("TABLE_CAT",'C',128,true), catalog_column("TABLE_SCHEM",'C',128,true),
                   catalog_column("TABLE_NAME",'C',128,false), catalog_column("NON_UNIQUE",CATALOG_SMALLINT,0,true),
                   catalog_column("INDEX_QUALIFIER",'C',128,true), catalog_column("INDEX_NAME",'C',128,true),
                   catalog_column("TYPE",CATALOG_SMALLINT,0,false), catalog_column("ORDINAL_POSITION",CATALOG_SMALLINT,0,true),
                   catalog_column("COLUMN_NAME",'C',128,true), catalog_column("ASC_OR_DESC",'C',1,true),
                   catalog_column("CARDINALITY",'I',4,true), catalog_column("PAGES",'I',4,true),
                   catalog_column("FILTER_CONDITION",'C',128,true)};
        if (!no_catalog_filter(cat) || !no_catalog_filter(sch) || !tab.given || !tab.ascii) return open_catalog(h,std::move(r));
        for (const auto& name:sorted_tables(*session)) {
            if (!same_name(name,tab.text)) continue;
            try {
                for (const auto& key:session->unique_keys(name))
                    for (size_t i=0;i<key.fields.size();++i)
                        catalog_row(r,{std::nullopt,std::nullopt,name,number(SQL_FALSE),std::nullopt,key.name,
                            number(SQL_INDEX_OTHER),number(SQLLEN(i+1)),key.fields[i],std::string("A"),std::nullopt,std::nullopt,std::nullopt});
            } catch (const x64odbc::Error&) {
                h.diagnostics.push_back({"01000",u"Table could not be described: "+widen(name)});
            }
            break;
        }
        return open_catalog(h,std::move(r));
    });
}

// ODBC-013. The types this driver reports, one row each, in DATA_TYPE order.
// They are exactly the types SQLDescribeCol / SQLColumns can return (sql_type
// and facts above), with the same names: a client that maps a column through
// this list finds every column's type here. DATE literals get no prefix or
// suffix: SQLsel compares a date to 'YYYYMMDD', not to an SQL date literal, so
// a client must not be told to build '2024-02-29'.
X64_ODBC_API SQLGetTypeInfoW(SQLHSTMT id, SQLSMALLINT data_type) {
    DriverTrace trace("SQLGetTypeInfoW",SQL_HANDLE_STMT,id);
    return call(id,SQL_HANDLE_STMT,[&](Handle& h)->SQLRETURN {
        if (!catalog_session(h)) return SQL_ERROR;
        sqlsel::QueryResult r;
        r.columns={catalog_column("TYPE_NAME",'C',32,false), catalog_column("DATA_TYPE",CATALOG_SMALLINT,0,false),
                   catalog_column("COLUMN_SIZE",'I',4,true), catalog_column("LITERAL_PREFIX",'C',8,true),
                   catalog_column("LITERAL_SUFFIX",'C',8,true), catalog_column("CREATE_PARAMS",'C',32,true),
                   catalog_column("NULLABLE",CATALOG_SMALLINT,0,false), catalog_column("CASE_SENSITIVE",CATALOG_SMALLINT,0,false),
                   catalog_column("SEARCHABLE",CATALOG_SMALLINT,0,false), catalog_column("UNSIGNED_ATTRIBUTE",CATALOG_SMALLINT,0,true),
                   catalog_column("FIXED_PREC_SCALE",CATALOG_SMALLINT,0,false), catalog_column("AUTO_UNIQUE_VALUE",CATALOG_SMALLINT,0,true),
                   catalog_column("LOCAL_TYPE_NAME",'C',32,true), catalog_column("MINIMUM_SCALE",CATALOG_SMALLINT,0,true),
                   catalog_column("MAXIMUM_SCALE",CATALOG_SMALLINT,0,true), catalog_column("SQL_DATA_TYPE",CATALOG_SMALLINT,0,false),
                   catalog_column("SQL_DATETIME_SUB",CATALOG_SMALLINT,0,true), catalog_column("NUM_PREC_RADIX",'I',4,true),
                   catalog_column("INTERVAL_PRECISION",CATALOG_SMALLINT,0,true)};
        struct TypeRow { const char* name; int type; long long size; const char* quote; const char* create;
                         int searchable; bool numeric; bool fixed; int min_scale; int max_scale; };
        static const TypeRow rows[]={
            {"LOGICAL",  SQL_BIT,         1,          nullptr, nullptr,           SQL_PRED_BASIC,      false,false,-1,-1},
            {"BIGINT",   SQL_BIGINT,      18,         nullptr, nullptr,           SQL_PRED_BASIC,      true, false, 0, 0},
            {"BLOB",     SQL_LONGVARBINARY, 2147483647, nullptr, nullptr,         SQL_PRED_NONE,       false,false,-1,-1},
            {"GENERAL",  SQL_LONGVARBINARY, 2147483647, nullptr, nullptr,         SQL_PRED_NONE,       false,false,-1,-1},
            {"MEMO",     SQL_LONGVARCHAR, 2147483647, "'",     nullptr,           SQL_PRED_NONE,       false,false,-1,-1},
            {"CHAR",     SQL_CHAR,        254,        "'",     "length",          SQL_PRED_SEARCHABLE, false,false,-1,-1},
            {"CURRENCY", SQL_DECIMAL,     19,         nullptr, nullptr,           SQL_PRED_BASIC,      true, true,  4, 4},
            {"DECIMAL",  SQL_DECIMAL,     20,         nullptr, "precision,scale", SQL_PRED_BASIC,      true, false, 0,18},
            {"INTEGER",  SQL_INTEGER,     10,         nullptr, nullptr,           SQL_PRED_BASIC,      true, false, 0, 0},
            {"DOUBLE",   SQL_DOUBLE,      15,         nullptr, nullptr,           SQL_PRED_BASIC,      true, false,-1,-1},
            {"DATE",     SQL_TYPE_DATE,   10,         nullptr, nullptr,           SQL_PRED_BASIC,      false,false,-1,-1},
            {"TIMESTAMP",SQL_TYPE_TIMESTAMP,23,       nullptr, nullptr,           SQL_PRED_BASIC,      false,false, 3, 3},
        };
        // An ODBC 2 application asks for SQL_DATE (9) or SQL_TIMESTAMP (11); each
        // means the one type of that name.
        const int wanted=data_type==SQL_DATE ? SQL_TYPE_DATE : data_type==SQL_TIMESTAMP ? SQL_TYPE_TIMESTAMP : data_type;
        const auto opt=[](const char* v)->CatalogCell { return v ? CatalogCell(std::string(v)) : std::nullopt; };
        const auto scale_cell=[](int v)->CatalogCell { return v<0 ? std::nullopt : CatalogCell(number(v)); };
        for (const auto& t:rows) {
            if (wanted!=SQL_ALL_TYPES && wanted!=t.type) continue;
            const bool date=t.type==SQL_TYPE_DATE, stamp=t.type==SQL_TYPE_TIMESTAMP;
            catalog_row(r,{std::string(t.name), number(app_type(h,SQLSMALLINT(t.type))), number(t.size), opt(t.quote), opt(t.quote), opt(t.create),
                           number(SQL_NULLABLE), number(t.quote ? SQL_TRUE : SQL_FALSE), number(t.searchable),
                           t.numeric ? CatalogCell(number(SQL_FALSE)) : std::nullopt, number(t.fixed ? SQL_TRUE : SQL_FALSE),
                           t.numeric ? CatalogCell(number(SQL_FALSE)) : std::nullopt, std::string(t.name),
                           scale_cell(t.min_scale), scale_cell(t.max_scale), number(date || stamp ? SQL_DATETIME : t.type),
                           date ? CatalogCell(number(SQL_CODE_DATE)) : stamp ? CatalogCell(number(SQL_CODE_TIMESTAMP)) : std::nullopt,
                           t.numeric ? CatalogCell(number(10)) : std::nullopt, std::nullopt});
        }
        return open_catalog(h,std::move(r));
    });
}

// ---- Parameter markers (ODBC-012) -------------------------------------------
// SQLsel has no bind slot: it parses SQL text. So a bound value is rendered as
// a typed literal and substituted for its marker. The literal contains NO quote
// or backslash character: text is split into quoted runs of safe characters
// and CHR(n) for every other character, e.g. O'Brien -> ('O' + CHR(39) + 'Brien').
// SQLsel's keyword scanners and its expression lexer disagree about backslash
// escapes (measured 2026-12-03), so a literal that contains neither is the only
// form both read identically; a value cannot end the literal early.
namespace {
// Marker positions, outside quotes, by the same toggle rule as SQLsel's
// find_kw / split_csv (a doubled quote toggles twice).
std::vector<size_t> marker_positions(const std::string& sql) {
    std::vector<size_t> out; bool in_s=false, in_d=false;
    for (size_t i=0;i<sql.size();++i) {
        const char c=sql[i];
        if (c=='\'' && !in_d) { in_s=!in_s; continue; }
        if (c=='"' && !in_s) { in_d=!in_d; continue; }
        if (!in_s && !in_d && c=='?') out.push_back(i);
    }
    return out;
}
bool char_sql_type(SQLSMALLINT t) {
    return t==SQL_CHAR || t==SQL_VARCHAR || t==SQL_LONGVARCHAR || t==SQL_WCHAR || t==SQL_WVARCHAR || t==SQL_WLONGVARCHAR;
}
bool numeric_sql_type(SQLSMALLINT t) {
    return t==SQL_TINYINT || t==SQL_SMALLINT || t==SQL_INTEGER || t==SQL_BIGINT || t==SQL_DECIMAL ||
           t==SQL_NUMERIC || t==SQL_FLOAT || t==SQL_REAL || t==SQL_DOUBLE;
}
bool date_sql_type(SQLSMALLINT t) { return t==SQL_TYPE_DATE || t==SQL_DATE; }
// WM-11: .NET binds every DateTime as a timestamp (AddWithValue).
bool timestamp_sql_type(SQLSMALLINT t) { return t==SQL_TYPE_TIMESTAMP || t==SQL_TIMESTAMP; }
// WM-10b: bytes for a binary memo column.
bool binary_sql_type(SQLSMALLINT t) { return t==SQL_BINARY || t==SQL_VARBINARY || t==SQL_LONGVARBINARY; }
bool data_at_exec(const ParamBinding& b) {
    if (!b.indicator) return false;
    const SQLLEN ind=*b.indicator;
    return ind==SQL_DATA_AT_EXEC || ind<=SQL_LEN_DATA_AT_EXEC_OFFSET;
}
SQLSMALLINT default_c_type(SQLSMALLINT sql) {
    if (char_sql_type(sql)) return sql==SQL_WCHAR || sql==SQL_WVARCHAR || sql==SQL_WLONGVARCHAR ? SQL_C_WCHAR : SQL_C_CHAR;
    switch (sql) {
    case SQL_TINYINT: return SQL_C_STINYINT; case SQL_SMALLINT: return SQL_C_SSHORT;
    case SQL_INTEGER: return SQL_C_SLONG; case SQL_BIGINT: return SQL_C_SBIGINT;
    case SQL_FLOAT: case SQL_DOUBLE: return SQL_C_DOUBLE; case SQL_REAL: return SQL_C_FLOAT;
    case SQL_TYPE_DATE: case SQL_DATE: return SQL_C_TYPE_DATE; case SQL_BIT: return SQL_C_BIT;
    case SQL_TYPE_TIMESTAMP: case SQL_TIMESTAMP: return SQL_C_TYPE_TIMESTAMP;
    case SQL_BINARY: case SQL_VARBINARY: case SQL_LONGVARBINARY: return SQL_C_BINARY;
    default: return SQL_C_CHAR; // DECIMAL / NUMERIC travel as text, keeping every digit
    }
}
struct ParamValue {
    // 0.3.8: Wide = SQL_C_WCHAR text with a character above U+007F, kept as
    // UTF-16 in `wide` until bind_markers knows where the value goes.
    enum Kind { Null, Text, Integer, Real, Date, Bit, Bytes, Timestamp, Wide } kind=Null;
    x64text::wtext wide;
    std::string text; long long integer=0; double real=0; int y=0,m=0,d=0; bool bit=false;
    int hh=0,mi=0,ss=0; unsigned long fraction=0;   // WM-11: Timestamp
};
// A failure returns false after fail() has recorded the diagnostic.
bool read_param(Handle& h, SQLUSMALLINT number, const ParamBinding& b, ParamValue& v) {
    const auto where=u" (parameter "+x64text::number(number)+u")";
    SQLLEN ind=b.indicator ? *b.indicator : SQL_NTS;
    const void* value=b.value;
    if (data_at_exec(b)) {
        // WM-10b: the value is what SQLPutData collected, read as a buffer of
        // exactly that many bytes.
        if (h.dae_null[number]) { v.kind=ParamValue::Null; return true; }
        const auto it=h.dae_data.find(number);
        if (it==h.dae_data.end()) { fail(&h,"HY000",(u"No data was sent for a data-at-execution parameter"+where).c_str()); return false; }
        value=it->second.data(); ind=SQLLEN(it->second.size());
        static const char empty=0;
        if (!value) value=&empty;
    } else {
        if (b.indicator && ind==SQL_NULL_DATA) { v.kind=ParamValue::Null; return true; }
        if (!value) { fail(&h,"HY009",(u"Null parameter value without SQL_NULL_DATA"+where).c_str()); return false; }
    }
    switch (b.c_type) {
    case SQL_C_BINARY: {
        if (ind<0) { fail(&h,"HY090",(u"A binary parameter needs its length in bytes"+where).c_str()); return false; }
        v.kind=ParamValue::Bytes; v.text.assign(static_cast<const char*>(value),size_t(ind)); break;
    }
    case SQL_C_CHAR: {
        const char* p=static_cast<const char*>(value);
        size_t n=0;
        if (ind==SQL_NTS) { const size_t cap=b.buffer_length>0 ? size_t(b.buffer_length) : size_t(INT32_MAX); while (n<cap && p[n]) ++n; }
        else if (ind<0) { fail(&h,"HY090",(u"Invalid parameter length"+where).c_str()); return false; }
        else n=size_t(ind);
        v.kind=ParamValue::Text; v.text.assign(p,n); break;
    }
    case SQL_C_WCHAR: {
        const SQLWCHAR* p=static_cast<const SQLWCHAR*>(value);
        size_t n=0;
        if (ind==SQL_NTS) { const size_t cap=b.buffer_length>0 ? size_t(b.buffer_length)/sizeof(SQLWCHAR) : size_t(INT32_MAX); while (n<cap && p[n]) ++n; }
        else if (ind<0 || ind%SQLLEN(sizeof(SQLWCHAR))) { fail(&h,"HY090",(u"Invalid parameter length"+where).c_str()); return false; }
        else n=size_t(ind)/sizeof(SQLWCHAR);
        // 0.3.8 (MW1): a value with a character above U+007F is no longer
        // refused here (22018 until 0.3.7). It stays UTF-16 until bind_markers
        // knows where it goes; SQLWCHAR units become UTF-16 first (iODBC's are
        // four bytes).
        const auto text16=x64text::from_sql(p,n);
        if (std::any_of(text16.begin(),text16.end(),[](x64text::wch c){return c>127;})) {
            v.kind=ParamValue::Wide; v.wide=text16; break;
        }
        v.kind=ParamValue::Text;
        v.text.assign(text16.begin(),text16.end());
        break;
    }
    case SQL_C_SLONG: case SQL_C_LONG: v.kind=ParamValue::Integer; v.integer=*static_cast<const SQLINTEGER*>(value); break;
    case SQL_C_ULONG: v.kind=ParamValue::Integer; v.integer=*static_cast<const SQLUINTEGER*>(value); break;
    case SQL_C_SSHORT: case SQL_C_SHORT: v.kind=ParamValue::Integer; v.integer=*static_cast<const SQLSMALLINT*>(value); break;
    case SQL_C_USHORT: v.kind=ParamValue::Integer; v.integer=*static_cast<const SQLUSMALLINT*>(value); break;
    case SQL_C_STINYINT: case SQL_C_TINYINT: v.kind=ParamValue::Integer; v.integer=*static_cast<const SQLSCHAR*>(value); break;
    case SQL_C_UTINYINT: v.kind=ParamValue::Integer; v.integer=*static_cast<const SQLCHAR*>(value); break;
    case SQL_C_SBIGINT: v.kind=ParamValue::Integer; v.integer=*static_cast<const SQLBIGINT*>(value); break;
    case SQL_C_UBIGINT: {
        const auto u=*static_cast<const SQLUBIGINT*>(value);
        if (u>SQLUBIGINT(LLONG_MAX)) { fail(&h,"22003",(u"Unsigned value out of range"+where).c_str()); return false; }
        v.kind=ParamValue::Integer; v.integer=static_cast<long long>(u); break;
    }
    case SQL_C_NUMERIC: {   // DQ-0235 step 5: exact digits, carried as text
        SQL_NUMERIC_STRUCT in; std::memcpy(&in,value,sizeof in);
        const auto described=h.param_desc.find(number);
        const int scale=described!=h.param_desc.end() && described->second.scale>=0 ? described->second.scale : in.scale;
        if (scale<-dottalk::expr::kExactMaxDigits || scale>dottalk::expr::kExactMaxDigits || !numeric_struct_text(in,scale,v.text)) {
            fail(&h,"22003",(u"The numeric structure holds more than 38 digits"+where).c_str()); return false;
        }
        v.kind=ParamValue::Text; break;
    }
    case SQL_C_DOUBLE: v.kind=ParamValue::Real; v.real=*static_cast<const double*>(value); break;
    case SQL_C_FLOAT: v.kind=ParamValue::Real; v.real=*static_cast<const float*>(value); break;
    case SQL_C_TYPE_DATE: case SQL_C_DATE: {
        const auto& s=*static_cast<const SQL_DATE_STRUCT*>(value);
        v.kind=ParamValue::Date; v.y=s.year; v.m=s.month; v.d=s.day; break;
    }
    case SQL_C_TYPE_TIMESTAMP: case SQL_C_TIMESTAMP: {
        const auto& s=*static_cast<const SQL_TIMESTAMP_STRUCT*>(value);
        v.kind=ParamValue::Timestamp; v.y=s.year; v.m=s.month; v.d=s.day;
        v.hh=s.hour; v.mi=s.minute; v.ss=s.second; v.fraction=s.fraction; break;
    }
    case SQL_C_BIT: {
        const auto c=*static_cast<const unsigned char*>(value);
        if (c>1) { fail(&h,"22018",(u"Bit value must be 0 or 1"+where).c_str()); return false; }
        v.kind=ParamValue::Bit; v.bit=c!=0; break;
    }
    default: fail(&h,"HYC00",(u"C parameter type is not implemented"+where).c_str()); return false;
    }
    return true;
}
bool valid_date(int y, int m, int d) {
    return y>=1 && y<=9999 && m>=1 && m<=12 && d>=1 && d<=31 &&
        std::chrono::year_month_day{std::chrono::year{y},std::chrono::month{unsigned(m)},std::chrono::day{unsigned(d)}}.ok();
}
std::string text_literal(const std::string& s) {
    std::string out="(", run;
    bool first=true;
    const auto emit=[&](const std::string& part){ if (!first) out+=" + "; out+=part; first=false; };
    for (unsigned char c:s) {
        if (c>=0x20 && c<0x7F && c!='\'' && c!='"' && c!='\\') { run+=char(c); continue; }
        if (!run.empty()) { emit("'"+run+"'"); run.clear(); }
        emit("CHR("+std::to_string(unsigned(c))+")");
    }
    if (!run.empty() || first) emit("'"+run+"'");
    return out+")";
}
// Plain decimal: optional sign, digits, optional fraction. No exponent (the
// SQLsel lexer reads 1E3 as 1 followed by stray text, measured 2026-12-03).
bool decimal_text(std::string s, std::string& out) {
    const auto a=s.find_first_not_of(' '), z=s.find_last_not_of(' ');
    if (a==std::string::npos) return false;
    s=s.substr(a,z-a+1);
    size_t i=0; std::string sign;
    if (s[i]=='+' || s[i]=='-') { if (s[i]=='-') sign="-"; ++i; }
    const size_t digits_start=i;
    while (i<s.size() && std::isdigit(static_cast<unsigned char>(s[i]))) ++i;
    size_t whole=i-digits_start, frac=0;
    if (i<s.size() && s[i]=='.') { ++i; const size_t f=i; while (i<s.size() && std::isdigit(static_cast<unsigned char>(s[i]))) ++i; frac=i-f; }
    if (i!=s.size() || whole+frac==0) return false;
    std::string body=s.substr(digits_start);
    if (!whole) body="0"+body;
    if (body.back()=='.') body.pop_back();
    out=sign+body;
    return true;
}
std::string number_literal(const std::string& n) { return n[0]=='-' ? "("+n+")" : n; }
// WM-11: a Date or Timestamp value as ISO text: YYYY-MM-DD at midnight, else
// YYYY-MM-DD hh:mm:ss. DQ-0250 step 5: a fraction follows with every digit it
// was given (up to nanoseconds); the engine rounds it to the millisecond where
// it is stored, with warning 01S07 (ruling MS-c), and compares it exactly.
bool timestamp_text(const ParamValue& v, std::string& out) {
    if (!valid_date(v.y,v.m,v.d)) return false;
    char buf[32];
    if (v.kind==ParamValue::Date || (!v.hh && !v.mi && !v.ss && !v.fraction)) {
        std::snprintf(buf,sizeof buf,"%04d-%02d-%02d",v.y,v.m,v.d);
    } else {
        if (v.hh<0 || v.hh>23 || v.mi<0 || v.mi>59 || v.ss<0 || v.ss>59 || v.fraction>999999999) return false;
        std::snprintf(buf,sizeof buf,"%04d-%02d-%02d %02d:%02d:%02d",v.y,v.m,v.d,v.hh,v.mi,v.ss);
    }
    out=buf;
    if (v.kind==ParamValue::Timestamp && v.fraction) {
        std::snprintf(buf,sizeof buf,".%09lu",v.fraction);
        out+=buf; out.erase(out.find_last_not_of('0')+1);
    }
    return true;
}
// Renders one value for the marker's declared SQL type. Returns false after fail().
// WM-10b: bytes do not become a literal. They are kept in `bytes` and the
// SQL gets the core's token for them (sqlsel::byte_value_token).
struct ByteValues {
    std::string prefix; std::vector<std::string> values;
    // 0.3.8: Unicode text values (sqlsel::WideTextScope), their own prefix.
    std::string wide_prefix; std::vector<sqlsel::WideTextValue> wide;
};
bool render_param(Handle& h, SQLUSMALLINT number, SQLSMALLINT sql, const ParamValue& v, std::string& out,
                  ByteValues& bytes) {
    const auto where=u" (parameter "+x64text::number(number)+u")";
    const auto refuse=[&](const char* state, const x64text::wch* what){ fail(&h,state,(what+where).c_str()); return false; };
    if (v.kind==ParamValue::Null) { out="NULL"; return true; }
    if (binary_sql_type(sql) != (v.kind==ParamValue::Bytes))
        return refuse("07006",u"A binary value binds only to a binary parameter (SQL_C_BINARY to BINARY, VARBINARY or LONGVARBINARY)");
    if (v.kind==ParamValue::Bytes) {
        out=text_literal(sqlsel::byte_value_token(bytes.prefix,bytes.values.size()));
        bytes.values.push_back(v.text);
        return true;
    }
    char date_text[11];
    if (char_sql_type(sql)) {
        switch (v.kind) {
        case ParamValue::Text: out=text_literal(v.text); return true;
        case ParamValue::Integer: out=text_literal(std::to_string(v.integer)); return true;
        case ParamValue::Bit: out=text_literal(v.bit ? "1" : "0"); return true;
        case ParamValue::Date:
            if (!valid_date(v.y,v.m,v.d)) return refuse("22007",u"Invalid calendar date");
            std::snprintf(date_text,sizeof date_text,"%04d-%02d-%02d",v.y,v.m,v.d); out=text_literal(date_text); return true;
        case ParamValue::Timestamp: {
            std::string iso;
            if (!timestamp_text(v,iso)) return refuse("22007",u"Invalid date or time of day");
            out=text_literal(iso); return true;
        }
        default: break;
        }
        if (!std::isfinite(v.real)) return refuse("22003",u"Numeric value out of range");
        char buf[64]; const auto r=std::to_chars(buf,buf+sizeof buf,v.real);
        out=text_literal(std::string(buf,r.ptr)); return true;
    }
    if (numeric_sql_type(sql)) {
        std::string n;
        switch (v.kind) {
        case ParamValue::Text: if (!decimal_text(v.text,n)) return refuse("22018",u"Value is not a number"); break;
        case ParamValue::Integer: n=std::to_string(v.integer); break;
        case ParamValue::Bit: n=v.bit ? "1" : "0"; break;
        case ParamValue::Real: {
            if (!std::isfinite(v.real)) return refuse("22003",u"Numeric value out of range");
            char buf[400]; const auto r=std::to_chars(buf,buf+sizeof buf,v.real,std::chars_format::fixed);
            if (r.ec!=std::errc{}) return refuse("22003",u"Numeric value out of range");
            n.assign(buf,r.ptr); break;
        }
        default: return refuse("07006",u"A date or timestamp cannot be bound to a numeric parameter");
        }
        out=number_literal(n); return true;
    }
    if (date_sql_type(sql)) {
        int y=v.y,m=v.m,d=v.d;
        if (v.kind==ParamValue::Text) {
            std::string t=v.text; const auto a=t.find_first_not_of(' '), z=t.find_last_not_of(' ');
            t=a==std::string::npos ? std::string() : t.substr(a,z-a+1);
            if (t.size()!=10 || t[4]!='-' || t[7]!='-' || (t.substr(0,4)+t.substr(5,2)+t.substr(8,2)).find_first_not_of("0123456789")!=std::string::npos)
                return refuse("22007",u"Date text must be yyyy-mm-dd");
            y=std::stoi(t.substr(0,4)); m=std::stoi(t.substr(5,2)); d=std::stoi(t.substr(8,2));
        } else if (v.kind==ParamValue::Timestamp) {
            // WM-11: a timestamp at midnight is a date; any time of day would be
            // lost, so it is refused, never cut.
            if (v.hh || v.mi || v.ss || v.fraction)
                return refuse("22008",u"A date parameter does not hold a time of day");
        } else if (v.kind!=ParamValue::Date) return refuse("07006",u"Only a date or yyyy-mm-dd text binds to a date parameter");
        if (!valid_date(y,m,d)) return refuse("22007",u"Invalid calendar date");
        std::snprintf(date_text,sizeof date_text,"%04d%02d%02d",y,m,d);
        out="('"+std::string(date_text)+"')"; return true;
    }
    if (timestamp_sql_type(sql)) {
        // WM-11: rendered as the ISO text the SQL datetime rule reads (scoping
        // s15.2): midnight as YYYY-MM-DD, which a D field and a T field both
        // take; else YYYY-MM-DD hh:mm:ss[.fff...], which a T field takes as UTC
        // and a D field refuses 22007. A T field holds milliseconds: the engine
        // rounds finer digits and says so (01S07).
        std::string iso;
        if (v.kind==ParamValue::Timestamp || v.kind==ParamValue::Date) {
            if (!timestamp_text(v,iso)) return refuse("22007",u"Invalid date or time of day");
        } else if (v.kind==ParamValue::Text) {
            iso=v.text;
        } else return refuse("07006",u"Only a date, a timestamp or text binds to a timestamp parameter");
        out=text_literal(iso); return true;
    }
    if (sql==SQL_BIT) {
        bool b{};
        if (v.kind==ParamValue::Bit) b=v.bit;
        else if (v.kind==ParamValue::Integer && (v.integer==0 || v.integer==1)) b=v.integer==1;
        else if (v.kind==ParamValue::Text && (v.text=="0" || v.text=="1")) b=v.text=="1";
        else return refuse("22018",u"A bit parameter takes 0 or 1");
        out=b ? ".T." : ".F."; return true;
    }
    return refuse("HYC00",u"SQL parameter type is not implemented");
}
// Returns the SQL with every marker replaced, or false after fail().
// The first WHERE keyword outside quotes, or npos.
size_t top_level_where(const std::string& sql) {
    bool in_s=false, in_d=false;
    for (size_t i=0;i<sql.size();++i) {
        const char c=sql[i];
        if (c=='\'' && !in_d) { in_s=!in_s; continue; }
        if (c=='"' && !in_s) { in_d=!in_d; continue; }
        if (in_s || in_d || i+5>sql.size()) continue;
        if ((i==0 || !std::isalnum(static_cast<unsigned char>(sql[i-1]))) &&
            (i+5==sql.size() || !std::isalnum(static_cast<unsigned char>(sql[i+5])))) {
            std::string w=sql.substr(i,5);
            for (auto& ch:w) ch=char(std::toupper(static_cast<unsigned char>(ch)));
            if (w=="WHERE") return i;
        }
    }
    return std::string::npos;
}
std::string leading_verb(const std::string& sql);
std::string new_wide_prefix();
// DQ-0243. A Unicode value that is COMPARED has to become the bytes the table
// holds: its code page, or UTF-8 in a table that names another page and holds
// UTF-8 all the same (Chinook, Northwind). Before this the driver read and
// compared both as the machine's page, wrong on both sides but consistent, and
// a client that finds a row again by its old values (Access, .NET's command
// builder) depended on that.
//
// The page of the table the statement names after UPDATE, FROM, INTO or JOIN;
// nothing when it names none that opens, or several whose pages differ.
std::optional<xbase::codepage::TablePage> statement_page(const x64odbc::Session& session, const std::string& sql) {
    std::optional<xbase::codepage::TablePage> page;
    std::vector<std::string> words;
    std::string word;
    const auto flush=[&]{ if(!word.empty()) { words.push_back(word); word.clear(); } };
    for(size_t i=0;i<sql.size();++i) {
        const char c=sql[i];
        if(c=='\'') {                      // a literal is one word that names nothing
            flush();
            while(++i<sql.size() && sql[i]!='\'') {}
            words.push_back("'");
        } else if(c=='"') {                // a quoted name keeps its spaces
            flush();
            while(++i<sql.size() && sql[i]!='"') word+=sql[i];
            flush();
        } else if(std::isalnum(static_cast<unsigned char>(c)) || c=='_' || c=='$' || c=='.' || c=='/') word+=c;
        else { flush(); if(c==',' || c=='(' || c==')') words.push_back(std::string(1,c)); }
    }
    flush();
    const auto upper=[](std::string s){ for(auto& c:s) c=char(std::toupper(static_cast<unsigned char>(c))); return s; };
    const auto add=[&](const std::string& name) {
        xbase::codepage::TablePage found;
        try { found=session.text_page(name); } catch(const std::exception&) { return true; }
        const bool forced=found.source==xbase::codepage::Source::Override;
        if(page && (page->page!=found.page || forced!=(page->source==xbase::codepage::Source::Override))) return false;
        page=found; return true;
    };
    bool in_from=false;
    for(size_t i=0;i<words.size();++i) {
        const auto w=upper(words[i]);
        const bool names=w=="UPDATE" || w=="INTO" || w=="JOIN" || w=="FROM";
        if(w=="FROM") in_from=true;
        else if(w=="WHERE" || w=="GROUP" || w=="ORDER" || w=="HAVING" || w=="SELECT") in_from=false;
        if((names || (in_from && w==",")) && i+1<words.size() && words[i+1]!="(" && !add(words[i+1])) return std::nullopt;
    }
    return page;
}
bool bind_markers(Handle& h, const Handle& dbc, std::string& sql, ByteValues& bytes) {
    const auto markers=marker_positions(sql);
    if (markers.empty()) return true;
    // WM-10b: a byte value is stored only as the whole value of a binary memo
    // column. The core refuses it anywhere a value is stored; a comparison
    // would not refuse it, so the marker must stand where values are stored:
    // an INSERT, or an UPDATE's SET list before its WHERE.
    const auto verb=leading_verb(sql);
    const size_t where_at=verb=="UPDATE" ? top_level_where(sql) : std::string::npos;
    std::string out; size_t from=0;
    std::optional<xbase::codepage::TablePage> page;   // DQ-0243, asked once, by the first value that needs it
    bool page_asked=false;
    for (size_t i=0;i<markers.size();++i) {
        const auto number=static_cast<SQLUSMALLINT>(i+1);
        const auto it=h.params.find(number);
        if (it==h.params.end()) { fail(&h,"07002",(u"Parameter "+x64text::number(number)+u" is not bound").c_str()); return false; }
        ParamValue v; std::string literal;
        if (!read_param(h,number,it->second,v)) return false;
        if (v.kind==ParamValue::Bytes && !(verb=="INSERT" || (verb=="UPDATE" && markers[i]<where_at))) {
            fail(&h,"07006",(u"A binary parameter is accepted only as a value INSERT or UPDATE stores (parameter "+x64text::number(number)+u")").c_str());
            return false;
        }
        if (v.kind==ParamValue::Wide) {
            // 0.3.8 (MW1). Where a value is stored and the parameter is text,
            // the store step picks the bytes by the target column (memo UTF-8,
            // C field its table's code page); the SQL carries a token for it.
            // Anywhere else (a WHERE, a number, a date) the value is the code
            // page of the statement's table (DQ-0243, statement_page), or the
            // ANSI code page when that is not one page.
            // Only a marker that IS the stored value -- after '=' / '(' / ',' and
            // before ',' / ')' / the WHERE / the end -- carries the token; one
            // inside an expression (UPPER(?), ? || 'x') becomes code page text, as
            // in a WHERE, since the expression has to see the characters.
            const auto prev=sql.find_last_not_of(" \t\r\n",markers[i]? markers[i]-1 : 0);
            const auto next=sql.find_first_not_of(" \t\r\n",markers[i]+1);
            bool opens_values=false;   // '(' right after VALUES
            if (prev!=std::string::npos && sql[prev]=='(' && prev>0) {
                const auto k=sql.find_last_not_of(" \t\r\n",prev-1);
                if (k!=std::string::npos && k>=5) {
                    std::string w=sql.substr(k-5,6);
                    for (auto& ch:w) ch=char(std::toupper(static_cast<unsigned char>(ch)));
                    opens_values=w=="VALUES" && (k<6 || !std::isalnum(static_cast<unsigned char>(sql[k-6])));
                }
            }
            const bool after=prev!=std::string::npos &&
                (verb=="UPDATE" ? sql[prev]=='=' : (opens_values || sql[prev]==','));
            const bool before=next==std::string::npos || next==where_at || sql[next]==';' ||
                (verb=="UPDATE" ? sql[next]==',' : (sql[next]==',' || sql[next]==')'));
            const bool alone=markers[i]>0 && after && before;
            const bool store=alone && (verb=="INSERT" || (verb=="UPDATE" && markers[i]<where_at));
            sqlsel::WideTextValue w;
            w.ansi_ok=x64odbc_platform::utf16_to_ansi(v.wide,w.ansi);
            if (store && char_sql_type(it->second.sql_type)) {
                if (!x64text::utf16_to_utf8(v.wide,w.utf8)) {
                    fail(&h,"22018",(u"Unpaired surrogate in a Unicode parameter (parameter "+x64text::number(number)+u")").c_str());
                    return false;
                }
                if (bytes.wide_prefix.empty()) bytes.wide_prefix=new_wide_prefix();
                literal=text_literal(sqlsel::wide_text_token(bytes.wide_prefix,bytes.wide.size()));
                bytes.wide.push_back(std::move(w));
                out.append(sql,from,markers[i]-from); out+=' '; out+=literal; out+=' ';
                from=markers[i]+1;
                continue;
            }
            if (!page_asked) { page=statement_page(*dbc.session,sql); page_asked=true; }
            const bool utf8_ok=x64text::utf16_to_utf8(v.wide,w.utf8);
            if (page && xbase::codepage::supported(page->page))
                w.ansi_ok=utf8_ok && xbase::codepage::encode(page->page,w.utf8,w.ansi);
            if (!w.ansi_ok) {
                fail(&h,"22018",(u"The value has a character the table's code page cannot hold (parameter "+x64text::number(number)+u")").c_str());
                return false;
            }
            // `column = ?` and `column <> ?` also know the UTF-8 form, which a
            // table without an override may hold: IN (page bytes, UTF-8 bytes).
            const bool whole=next==std::string::npos || std::string_view("+-*/|%").find(sql[next])==std::string_view::npos;
            const bool compared=verb!="INSERT" && (verb!="UPDATE" || (where_at!=std::string::npos && markers[i]>where_at));
            const bool forced=page && page->source==xbase::codepage::Source::Override;
            if (compared && whole && utf8_ok && !forced && w.utf8!=w.ansi && char_sql_type(it->second.sql_type) &&
                markers[i]>0 && prev!=std::string::npos && prev>from) {
                const char before_op=sql[prev-1];
                const bool equal=sql[prev]=='=' && std::string_view("<>!=").find(before_op)==std::string_view::npos;
                const bool differs=(sql[prev]=='>' && before_op=='<') || (sql[prev]=='=' && before_op=='!');
                if (equal || differs) {
                    out.append(sql,from,(equal ? prev : prev-1)-from);
                    out+=(equal ? " IN (" : " NOT IN (")+text_literal(w.ansi)+", "+text_literal(w.utf8)+") ";
                    from=markers[i]+1;
                    continue;
                }
            }
            v.kind=ParamValue::Text; v.text=std::move(w.ansi);
        }
        if (!render_param(h,number,it->second.sql_type,v,literal,bytes)) return false;
        out.append(sql,from,markers[i]-from); out+=' '; out+=literal; out+=' ';
        from=markers[i]+1;
    }
    out.append(sql,from,std::string::npos);
    sql=std::move(out);
    return true;
}
}
X64_ODBC_API SQLBindParameter(SQLHSTMT id, SQLUSMALLINT number, SQLSMALLINT io, SQLSMALLINT c_type, SQLSMALLINT sql_type,
                              SQLULEN column_size, SQLSMALLINT digits, SQLPOINTER value, SQLLEN buffer_length, SQLLEN* indicator) {
    DriverTrace trace("SQLBindParameter",SQL_HANDLE_STMT,id);
    return call(id,SQL_HANDLE_STMT,[&](Handle& h)->SQLRETURN {
        if (!number) return fail(&h,"07009",u"Parameter numbers start at 1");
        if (io!=SQL_PARAM_INPUT) {
            if (io==SQL_PARAM_INPUT_OUTPUT || io==SQL_PARAM_OUTPUT) return fail(&h,"HYC00",u"Only input parameters are supported");
            return fail(&h,"HY105",u"Invalid parameter type");
        }
        if (buffer_length<0) return fail(&h,"HY090",u"Negative buffer length");
        if (!value && !indicator) return fail(&h,"HY009",u"Value and indicator are both null");
        if (!char_sql_type(sql_type) && !numeric_sql_type(sql_type) && !date_sql_type(sql_type) && sql_type!=SQL_BIT &&
            !binary_sql_type(sql_type) && !timestamp_sql_type(sql_type))
            return fail(&h,"HYC00",u"SQL parameter type is not implemented");
        if (c_type==SQL_C_DEFAULT) c_type=default_c_type(sql_type);
        if (!supported_param_c_type(c_type)) return fail(&h,"HYC00",u"C parameter type is not implemented");
        h.param_desc.erase(number);
        h.params[number]={c_type,sql_type,column_size,digits,value,buffer_length,indicator};
        return SQL_SUCCESS;
    });
}
X64_ODBC_API SQLNumParams(SQLHSTMT id, SQLSMALLINT* count) {
    DriverTrace trace("SQLNumParams",SQL_HANDLE_STMT,id);
    return call(id,SQL_HANDLE_STMT,[&](Handle& h)->SQLRETURN {
        if (h.prepared_sql.empty()) return fail(&h,"HY010",u"No prepared statement");
        const std::string sql(h.prepared_sql.begin(),h.prepared_sql.end()); // prepared SQL is ASCII-checked
        const auto n=marker_positions(sql).size();
        if (n>SHRT_MAX) return fail(&h,"HY000",u"Too many parameter markers");
        if (count) *count=static_cast<SQLSMALLINT>(n);
        return SQL_SUCCESS;
    });
}
namespace {
// ODBC-015 (Cascade ERP in Excel, 2026-12-03). SQLsel types a projected or
// computed numeric column only roughly: a projection of an x64 N(20,6) field
// arrived as N with length 1 and no decimals, and an expression as N with no
// length, while the values are "43.0" and "42.000000". Described as BIGINT,
// .NET and Excel refused the first such value ("input string '3.0' was not in
// a correct format"). The rows are already materialized, so each N column is
// widened to fit every value it actually holds: decimals to the most fraction
// digits seen, length to the widest value. A stored N(5,0) column holding
// integers is left exactly as declared.
void fit_numeric_columns(sqlsel::QueryResult& r) {
    for (size_t i=0;i<r.columns.size();++i) {
        auto& c=r.columns.mut()[i];   // B2: an explicit write detaches the shared header
        if (c.ftype!='N') continue;
        int digits=0, fraction=0;
        for (const auto& row:r.rows) {
            if (row.cell_kind(i)!=dottalk::TupleCellKind::Present || i>=row.values.size()) continue;
            const auto& v=row.values[i];
            const auto dot=v.find('.');
            int whole=0, frac=0;
            for (size_t k=0;k<v.size();++k)
                if (v[k]>='0' && v[k]<='9') { if (dot!=std::string::npos && k>dot) ++frac; else ++whole; }
            digits=std::max(digits,whole); fraction=std::max(fraction,frac);
        }
        if (fraction>c.fdec) c.fdec=fraction;
        const int needed=digits+c.fdec+(c.fdec ? 1 : 0)+1;   // sign and point
        if (c.flen<needed) c.flen=needed;
    }
}
}
namespace {
std::string leading_verb(const std::string& sql) {
    size_t i=0; while(i<sql.size() && std::isspace(static_cast<unsigned char>(sql[i]))) ++i;
    std::string word;
    while(i<sql.size() && std::isalpha(static_cast<unsigned char>(sql[i])))
        word+=static_cast<char>(std::toupper(static_cast<unsigned char>(sql[i++])));
    return word;
}
bool dml_verb(const std::string& w) { return w=="INSERT" || w=="UPDATE" || w=="DELETE"; }
// OW11: transaction control is the API's, never SQL text.
bool transaction_verb(const std::string& w) {
    return w=="BEGIN" || w=="COMMIT" || w=="ROLLBACK" || w=="START" || w=="END" ||
           w=="SAVEPOINT" || w=="RELEASE";
}
// A ';' outside quotes that is not trailing: a second statement.
bool stacked(const std::string& sql) {
    bool in_s=false, in_d=false;
    for (size_t i=0;i<sql.size();++i) {
        const char c=sql[i];
        if (c=='\'' && !in_d) { in_s=!in_s; continue; }
        if (c=='"' && !in_s) { in_d=!in_d; continue; }
        if (c==';' && !in_s && !in_d)
            return sql.find_first_not_of(" \t\r\n;",i)!=std::string::npos;
    }
    return false;
}
// WM-10b: a per-statement prefix for byte-value tokens. The nonce makes a
// token in the SQL text itself unguessable, so only this driver's own
// substitutions name bytes.
std::string new_byte_prefix() {
    static std::mt19937_64 gen{std::random_device{}() ^ (x64odbc_platform::clock_bits() << 20)};
    static std::uint64_t counter = 0;
    char buf[48];
    std::snprintf(buf,sizeof buf,"%016llx%08llx",static_cast<unsigned long long>(gen()),
                  static_cast<unsigned long long>(++counter));
    return std::string("\x1F" "x64bytes:")+buf+":";
}
// 0.3.8: as new_byte_prefix, for Unicode text tokens (a different word, so a
// text token is never taken for bytes nor bytes for text).
std::string new_wide_prefix() {
    std::string p=new_byte_prefix();
    p.replace(p.find("x64bytes"),8,"x64wtext");
    return p;
}
// WM-10b: the size SQLPutData copies for a fixed-length C type, 0 for a
// variable-length one (CHAR, WCHAR, BINARY).
size_t fixed_c_size(SQLSMALLINT c) {
    switch (c) {
    case SQL_C_SLONG: case SQL_C_LONG: case SQL_C_ULONG: case SQL_C_FLOAT: return 4;
    case SQL_C_SSHORT: case SQL_C_SHORT: case SQL_C_USHORT: return 2;
    case SQL_C_STINYINT: case SQL_C_TINYINT: case SQL_C_UTINYINT: case SQL_C_BIT: return 1;
    case SQL_C_SBIGINT: case SQL_C_UBIGINT: case SQL_C_DOUBLE: return 8;
    case SQL_C_TYPE_DATE: case SQL_C_DATE: return sizeof(SQL_DATE_STRUCT);
    case SQL_C_TYPE_TIMESTAMP: case SQL_C_TIMESTAMP: return sizeof(SQL_TIMESTAMP_STRUCT);
    case SQL_C_NUMERIC: return sizeof(SQL_NUMERIC_STRUCT);
    default: return 0;
    }
}
}
X64_ODBC_API SQLExecDirectW(SQLHSTMT id, SQLWCHAR* input, SQLINTEGER length) {
    DriverTrace trace("SQLExecDirectW",SQL_HANDLE_STMT,id);
    return call(id,SQL_HANDLE_STMT,[&](Handle& h)->SQLRETURN {
        h.prepared_sql.clear();
        h.row_count=-1;
        auto* dbc=find(h.parent,SQL_HANDLE_DBC);
        if(!dbc || !dbc->session) return fail(&h,"08003",u"Connection is not open");
        if(h.result.ok && !h.described_only) return fail(&h,"24000",u"Close the active cursor before executing again");
        if(h.described_only) { h.result={}; h.base_tables.clear(); h.labels.clear(); h.described_only=false; }
        if(!input) return fail(&h,"HY009",u"Null SQL text");
        if(length<0 && length!=SQL_NTS) return fail(&h,"HY090",u"Invalid SQL length");
        const size_t n=length==SQL_NTS ? x64text::sql_len(input) : static_cast<size_t>(length);
        std::string sql; sql.reserve(n);
        for(size_t i=0;i<n;++i) {
            if(input[i]==0 || input[i]>127) return fail(&h,"HYC00",u"This slice accepts ASCII SQL text only");
            sql+=static_cast<char>(input[i]);
        }
        if(h.need_data) return fail(&h,"HY010",u"A data-at-execution statement is waiting for SQLParamData");
        // WM-10b: a parameter whose data comes later. Ask for it first; the
        // last SQLParamData runs this statement with what SQLPutData sent.
        if(!h.dae_running) {
            std::vector<SQLUSMALLINT> later;
            const auto markers=marker_positions(sql);
            for(size_t i=0;i<markers.size();++i) {
                const auto it=h.params.find(static_cast<SQLUSMALLINT>(i+1));
                if(it!=h.params.end() && data_at_exec(it->second)) later.push_back(static_cast<SQLUSMALLINT>(i+1));
            }
            if(!later.empty()) {
                h.need_data=true; h.dae_sql=sql; h.dae_params=std::move(later);
                h.dae_next=0; h.dae_current=-1; h.dae_data.clear(); h.dae_null.clear();
                return SQL_NEED_DATA;
            }
        }
        ByteValues bytes; bytes.prefix=new_byte_prefix();
        if(!bind_markers(h,*dbc,sql,bytes)) return SQL_ERROR;
        DriverTrace::note("sql",sql);
        const auto verb=leading_verb(sql);
        if(transaction_verb(verb))
            return fail(&h,"0A000",u"Transaction control is not accepted as SQL text; use SQLEndTran or SQL_ATTR_AUTOCOMMIT");
        if(dml_verb(verb)) {
            // WM-7 (AIF-177): INSERT, UPDATE and DELETE run in the connection's
            // own DML context. Autocommit: each statement commits on its own.
            if(!dbc->session->read_write() || dbc->access_read_only)
                return fail(&h,"25006",u"The connection is read-only; writing needs ACCESS=READWRITE and no READONLY=1");
            if(stacked(sql)) return fail(&h,"0A000",u"One statement per call");
            const sqlsel::ByteValueScope byte_scope(bytes.prefix,std::move(bytes.values));
            const sqlsel::WideTextScope wide_scope(bytes.wide_prefix,std::move(bytes.wide));
            auto dml=dbc->session->execute_dml(sql);
            DriverTrace::note("result",dml.has_error() ? std::string("error") : std::to_string(dml.affected)+" rows");
            for(const auto& d:dml.diagnostics) if(d.is_error())
                h.diagnostics.push_back({d.sqlstate(),x64odbc_platform::ansi_to_utf16(d.text)});
            if(!h.diagnostics.empty())
                return fail(&h,h.diagnostics.front().first.c_str(),h.diagnostics.front().second.c_str());
            if(dml.has_error()) return fail(&h,"HY000",u"Statement failed without diagnostics");
            h.row_count=static_cast<SQLLEN>(dml.affected);
            // Warnings only, each with its own SQLSTATE: 01000 for a committed
            // transaction whose apply did not finish, 01S07 for a value rounded
            // to its field's decimals (owner ruling 2026-12-09). The core's
            // progress lines are not diagnostics.
            for(const auto& d:dml.diagnostics) if(d.severity==sqlsel::DiagnosticSeverity::Warning)
                h.diagnostics.push_back({d.sqlstate(),x64odbc_platform::ansi_to_utf16(d.text)});
            return h.diagnostics.empty() ? SQL_SUCCESS : SQL_SUCCESS_WITH_INFO;
        }
        auto result=dbc->session->execute_select(sql);
        DriverTrace::note("result",result.rows.ok ? std::to_string(result.rows.rows.size())+" rows" : std::string("error"));
        if(!result.rows.ok) {
            for(const auto& d:result.diagnostics) if(d.is_error())
                h.diagnostics.push_back({d.sqlstate(),x64odbc_platform::ansi_to_utf16(d.text)});
            if(h.diagnostics.empty()) return fail(&h,"HY000",u"SELECT failed without diagnostics");
            return fail(&h,h.diagnostics.front().first.c_str(),h.diagnostics.front().second.c_str());
        }
        for(const auto& c:result.rows.columns)
            if(std::string("CNFDLIYBTMW").find(c.ftype)==std::string::npos) return fail(&h,"0A000",u"Result type is unsupported by this read-only slice");
        fit_numeric_columns(result.rows);
        h.result=std::move(result.rows); h.next_row=0; h.current_row=size_t(-1); h.offsets.clear();
        h.base_tables=dbc->session->last_select_base_tables();
        h.labels=dbc->session->last_select_labels();
        h.text_table=dbc->session->last_select_text_table();
        h.catalog_result=false;
        for(const auto& d:result.diagnostics) if(!d.is_error())
            h.diagnostics.push_back({d.sqlstate(),x64odbc_platform::ansi_to_utf16(d.text)});
        return h.diagnostics.empty() ? SQL_SUCCESS : SQL_SUCCESS_WITH_INFO;
    });
}
X64_ODBC_API SQLPrepareW(SQLHSTMT id, SQLWCHAR* input, SQLINTEGER length) {
    return call(id,SQL_HANDLE_STMT,[&](Handle& h)->SQLRETURN {
        if(h.result.ok && !h.described_only) return fail(&h,"24000",u"Close the active cursor before preparing");
        if(h.described_only) { h.result={}; h.base_tables.clear(); h.labels.clear(); h.described_only=false; }
        h.prepared_sql.clear();
        if(!input) return fail(&h,"HY009",u"Null SQL text");
        if(length<0 && length!=SQL_NTS) return fail(&h,"HY090",u"Invalid SQL length");
        wtext sql=x64text::from_sql(input,length==SQL_NTS ? x64text::sql_len(input) : size_t(length));
        if(std::any_of(sql.begin(),sql.end(),[](x64text::wch c){return c==0 || c>127;}))
            return fail(&h,"HYC00",u"ASCII SQL text required");
        auto leading=trim(sql);
        for(auto& c:leading) c=x64text::upper_ascii(c);
        // WM-7: INSERT, UPDATE and DELETE prepare too; the access check is at
        // execution, where the statement runs.
        const auto starts=[&](const x64text::wch* w) {
            const size_t n=x64text::length(w);
            return leading.size()>=n && leading.compare(0,n,w)==0 && (leading.size()==n || x64text::is_space(leading[n]));
        };
        if(!starts(u"SELECT") && !starts(u"INSERT") && !starts(u"UPDATE") && !starts(u"DELETE"))
            return fail(&h,"0A000",u"Only SELECT, INSERT, UPDATE and DELETE can be prepared");
        // Syntax and resolver validation are deferred to the shared executor.
        // Parameter markers are bound at SQLExecute (ODBC-012, bind_markers).
        h.prepared_sql=std::move(sql); return SQL_SUCCESS;
    });
}
X64_ODBC_API SQLExecute(SQLHSTMT id) {
    return call(id,SQL_HANDLE_STMT,[&](Handle& h)->SQLRETURN {
        if(h.prepared_sql.empty()) return fail(&h,"HY010",u"No prepared statement");
        auto saved=h.prepared_sql;
        auto sql=x64text::to_sql<SQLWCHAR>(saved);
        const auto rc=SQLExecDirectW(id,sql.data(),SQLINTEGER(sql.size()));
        h.prepared_sql=std::move(saved);
        return rc;
    });
}
// WM-10b (AIF-177): data-at-execution (ODBC's chunked input, the twin of D7's
// chunked SQLGetData). SQLParamData names the next waiting parameter by the
// value pointer the application bound; after the last one it runs the
// statement. SQLPutData appends one piece to the named parameter.
X64_ODBC_API SQLParamData(SQLHSTMT id, SQLPOINTER* value) {
    DriverTrace trace("SQLParamData",SQL_HANDLE_STMT,id);
    return call(id,SQL_HANDLE_STMT,[&](Handle& h)->SQLRETURN {
        if(!h.need_data) return fail(&h,"HY010",u"No data-at-execution parameter is waiting");
        if(h.dae_next<h.dae_params.size()) {
            const auto n=h.dae_params[h.dae_next++];
            h.dae_current=n;
            if(value) *value=h.params[n].value;
            return SQL_NEED_DATA;
        }
        h.need_data=false; h.dae_current=-1;
        const wtext sql(h.dae_sql.begin(),h.dae_sql.end());
        auto saved=h.prepared_sql;
        h.dae_running=true;
        auto text=x64text::to_sql<SQLWCHAR>(sql);
        const auto rc=SQLExecDirectW(id,text.data(),SQLINTEGER(text.size()));
        h.dae_running=false;
        h.prepared_sql=std::move(saved);
        h.dae_data.clear(); h.dae_null.clear(); h.dae_params.clear();
        return rc;
    });
}
X64_ODBC_API SQLPutData(SQLHSTMT id, SQLPOINTER data, SQLLEN length) {
    DriverTrace trace("SQLPutData",SQL_HANDLE_STMT,id);
    return call(id,SQL_HANDLE_STMT,[&](Handle& h)->SQLRETURN {
        if(!h.need_data || h.dae_current<0) return fail(&h,"HY010",u"SQLParamData must name a parameter before SQLPutData");
        const auto n=static_cast<SQLUSMALLINT>(h.dae_current);
        const auto& b=h.params[n];
        auto& buf=h.dae_data[n];
        if(length==SQL_NULL_DATA) {
            if(!buf.empty()) return fail(&h,"HY011",u"NULL cannot follow data already sent for this parameter");
            h.dae_null[n]=true; return SQL_SUCCESS;
        }
        if(h.dae_null[n]) return fail(&h,"HY011",u"NULL was already sent for this parameter");
        if(!data && length!=0) return fail(&h,"HY009",u"Null data pointer");
        size_t bytes=0;
        if(const size_t fixed=fixed_c_size(b.c_type)) {
            if(!buf.empty()) return fail(&h,"HY019",u"A fixed-length value is sent in one piece");
            bytes=fixed;
        } else if(length==SQL_NTS) {
            if(b.c_type==SQL_C_BINARY) return fail(&h,"HY090",u"A binary piece needs its length in bytes");
            bytes=b.c_type==SQL_C_WCHAR ? x64text::sql_len(static_cast<const SQLWCHAR*>(data))*sizeof(SQLWCHAR)
                                        : std::strlen(static_cast<const char*>(data));
        } else if(length<0) {
            return fail(&h,"HY090",u"Invalid piece length");
        } else {
            bytes=size_t(length);
        }
        if(bytes) buf.append(static_cast<const char*>(data),bytes);
        return SQL_SUCCESS;
    });
}
X64_ODBC_API SQLCancel(SQLHSTMT id) {
    DriverTrace trace("SQLCancel",SQL_HANDLE_STMT,id);
    return call(id,SQL_HANDLE_STMT,[&](Handle& h)->SQLRETURN {
        // Nothing runs asynchronously; the one thing to cancel is a statement
        // waiting for its data-at-execution values.
        h.need_data=false; h.dae_running=false; h.dae_current=-1;
        h.dae_data.clear(); h.dae_null.clear(); h.dae_params.clear();
        return SQL_SUCCESS;
    });
}
// WM-11 (AIF-177): ODBC lets a client describe a prepared SELECT before it
// executes it, and .NET's OdbcCommandBuilder does exactly that (SchemaOnly).
// Run the SELECT to learn its columns and keep only the description: no rows,
// no open cursor. A SELECT that cannot run yet (a marker not bound, data at
// execution) stays undescribed, as before: 0 columns.
void describe_prepared(SQLHSTMT id, Handle& h) {
    if (h.result.ok || h.prepared_sql.empty() || h.need_data) return;
    wtext lead=trim(h.prepared_sql);
    for (auto& c:lead) c=x64text::upper_ascii(c);
    if (lead.compare(0,6,u"SELECT")!=0) return;
    auto saved=h.prepared_sql;
    auto diagnostics=h.diagnostics;
    auto text=x64text::to_sql<SQLWCHAR>(saved);
    const auto rc=SQLExecDirectW(id,text.data(),SQLINTEGER(text.size()));
    h.prepared_sql=std::move(saved);
    h.diagnostics=std::move(diagnostics);
    if (rc==SQL_SUCCESS || rc==SQL_SUCCESS_WITH_INFO) {
        h.result.rows.clear(); h.next_row=0; h.current_row=size_t(-1); h.offsets.clear();
        h.described_only=true;
    } else {
        h.result={}; h.base_tables.clear(); h.labels.clear();
    }
}
X64_ODBC_API SQLNumResultCols(SQLHSTMT id, SQLSMALLINT* count) {
    return call(id,SQL_HANDLE_STMT,[&](Handle& h)->SQLRETURN {
        if(!count) return fail(&h,"HY009",u"Null column count");
        describe_prepared(id,h);
        if(h.result.columns.size()>SHRT_MAX) return fail(&h,"HY000",u"Too many columns");
        *count=static_cast<SQLSMALLINT>(h.result.columns.size()); return SQL_SUCCESS;
    });
}
X64_ODBC_API SQLDescribeColW(SQLHSTMT id, SQLUSMALLINT column, SQLWCHAR* name, SQLSMALLINT capacity,
    SQLSMALLINT* length, SQLSMALLINT* type, SQLULEN* size, SQLSMALLINT* scale, SQLSMALLINT* nullable) {
    return call(id,SQL_HANDLE_STMT,[&](Handle& h)->SQLRETURN {
        describe_prepared(id,h);
        if(!column || column>h.result.columns.size()) return fail(&h,"07009",u"Invalid column number");
        const auto& c=h.result.columns[column-1];
        const auto f=result_facts(h,column-1);
        if(type) *type=app_type(h,f.concise);
        if(size) *size=f.size;
        if(scale) *scale=static_cast<SQLSMALLINT>(c.ftype=='Y' ? 4 : c.ftype=='T' ? 3 : c.fdec);
        if(nullable) *nullable=result_nullability(h,column);
        return text(&h,result_label(c),name,capacity,length);
    });
}
X64_ODBC_API SQLBindCol(SQLHSTMT id, SQLUSMALLINT column, SQLSMALLINT type, SQLPOINTER data, SQLLEN capacity, SQLLEN* indicator) {
    return call(id,SQL_HANDLE_STMT,[&](Handle& h)->SQLRETURN {
        if(!column) return fail(&h,"07009",u"Bookmarks are unsupported");
        if(capacity<0) return fail(&h,"HY090",u"Negative buffer length");
        if(data && !supported_column_c_type(type))
            return fail(&h,"HYC00",u"C target type is not implemented");
        h.row_desc.erase(column);   // a new binding starts with no descriptor precision or scale
        if(!data) h.bindings.erase(column); else h.bindings[column]={type,data,capacity,indicator};
        return SQL_SUCCESS;
    });
}
X64_ODBC_API SQLFetch(SQLHSTMT id) {
    return call(id,SQL_HANDLE_STMT,[&](Handle& h)->SQLRETURN {
        if(!h.result.ok) return fail(&h,"24000",u"No open cursor");
        h.offsets.clear(); h.current_row=size_t(-1);
        if(h.rows_fetched) *h.rows_fetched=0;
        if(h.next_row>=h.result.rows.size() || (h.max_rows && h.next_row>=h.max_rows)) return SQL_NO_DATA;
        h.current_row=h.next_row++;
        SQLRETURN rc=SQL_SUCCESS;
        // ROWS_FETCHED / ROW_STATUS describe the one-row rowset; set them on
        // every return below, success or error.
        struct Report { Handle& h; SQLRETURN& rc; ~Report() {
            if(h.rows_fetched) *h.rows_fetched=rc==SQL_ERROR ? 0 : 1;
            if(h.row_status) *h.row_status=rc==SQL_ERROR ? SQL_ROW_ERROR : rc==SQL_SUCCESS_WITH_INFO ? SQL_ROW_SUCCESS_WITH_INFO : SQL_ROW_SUCCESS;
        } } report{h,rc};
        auto& row=h.result.rows[h.current_row];
        const auto* dbc=find(h.parent,SQL_HANDLE_DBC);
        for(size_t i=0;i<h.result.columns.size();++i) {
            const auto type=h.result.columns[i].ftype;
            // Owner ruling 2026-12-05 (AIF-177): a blank N or F field has no
            // number to give, so it reads as SQL NULL, always, with no
            // diagnostic. Unlike D1's blank D/L, no connection policy applies.
            // Until then it read as empty text or failed 22018, and Access
            // threw on the row (Cascade Employees, Items, GL_Accounts...).
            if((type=='N' || type=='F') && row.cell_kind(i)==dottalk::TupleCellKind::Present &&
                row.values[i].find_first_not_of(' ')==std::string::npos) {
                if(row.cell_kinds.empty()) row.cell_kinds.resize(row.values.size(),dottalk::TupleCellKind::Present);
                row.cell_kinds[i]=dottalk::TupleCellKind::Null;
                continue;
            }
            if((type=='D' || type=='T' || type=='L') && row.cell_kind(i)==dottalk::TupleCellKind::Present &&
                row.values[i].find_first_not_of(' ')==std::string::npos) {
                if(!dbc || !dbc->blank_as_null) {
                    h.current_row=size_t(-1);
                    return rc=fail(&h,type=='L' ? "22018" : "22007",u"Blank date/logical is not NULL; explicit blank policy required");
                }
                if(row.cell_kinds.empty()) row.cell_kinds.resize(row.values.size(),dottalk::TupleCellKind::Present);
                row.cell_kinds[i]=dottalk::TupleCellKind::Null;
                h.diagnostics.push_back({"01000",u"Blank date/logical returned as NULL by connection policy"});
                rc=SQL_SUCCESS_WITH_INFO;
            }
        }
        if(h.retrieve_data==SQL_RD_ON) for(const auto& [column,b]:h.bindings) {
            const auto described=h.row_desc.find(column);
            auto r=copy_cell(h,column,b.type,b.data,b.capacity,b.indicator,false,
                             described==h.row_desc.end() ? nullptr : &described->second);
            if(r==SQL_ERROR) return rc=r;
            if(r==SQL_SUCCESS_WITH_INFO) rc=r;
        }
        return rc;
    });
}
// 0.3.4 (AIF-177): DBeaver's JDBC-ODBC bridge reads every row with
// SQLFetchScroll(SQL_FETCH_NEXT) and never calls SQLFetch. The Driver Manager
// does not map SQLFetchScroll to SQLFetch for an ODBC 3 driver, so without
// this export every DBeaver result set failed IM001 on its first row. The
// cursor is forward-only and its rowset is one row (ROW_ARRAY_SIZE is
// substituted with 1), so SQL_FETCH_NEXT is SQLFetch, ROWS_FETCHED_PTR and
// ROW_STATUS_PTR included; every other orientation is HY106.
X64_ODBC_API SQLFetchScroll(SQLHSTMT id, SQLSMALLINT orientation, SQLLEN) {
    DriverTrace trace("SQLFetchScroll",SQL_HANDLE_STMT,id);
    if (orientation==SQL_FETCH_NEXT) return SQLFetch(id);
    return call(id,SQL_HANDLE_STMT,[&](Handle& h)->SQLRETURN {
        return fail(&h,"HY106",u"Fetch type out of range: the cursor is forward-only, only SQL_FETCH_NEXT is supported");
    });
}
X64_ODBC_API SQLGetData(SQLHSTMT id, SQLUSMALLINT column, SQLSMALLINT type, SQLPOINTER data, SQLLEN capacity, SQLLEN* indicator) {
    return call(id,SQL_HANDLE_STMT,[&](Handle& h)->SQLRETURN {
        if(type!=SQL_ARD_TYPE) return copy_cell(h,column,type,data,capacity,indicator,true);
        // DQ-0235 step 5: the type, precision and scale SQLSetDescField set.
        const auto described=h.row_desc.find(column);
        if(described==h.row_desc.end()) return fail(&h,"07009",u"SQL_ARD_TYPE needs a type set with SQLSetDescField");
        return copy_cell(h,column,described->second.type,data,capacity,indicator,true,&described->second);
    });
}
X64_ODBC_API SQLCloseCursor(SQLHSTMT id) {
    return call(id,SQL_HANDLE_STMT,[&](Handle& h)->SQLRETURN {
        if(!h.result.ok) return fail(&h,"24000",u"No open cursor");
        h.result={}; h.base_tables.clear(); h.labels.clear(); h.current_row=size_t(-1); h.next_row=0; h.offsets.clear(); return SQL_SUCCESS;
    });
}
X64_ODBC_API SQLRowCount(SQLHSTMT id, SQLLEN* count) {
    return call(id,SQL_HANDLE_STMT,[&](Handle& h)->SQLRETURN {
        if(!count) return fail(&h,"HY009",u"Null row count");
        // WM-7: the exact rows of the last INSERT, UPDATE or DELETE (Access and
        // .NET read 0 as a write conflict); -1 after a SELECT, as before.
        *count=h.row_count; return SQL_SUCCESS;
    });
}
X64_ODBC_API SQLMoreResults(SQLHSTMT id) {
    return call(id,SQL_HANDLE_STMT,[&](Handle& h)->SQLRETURN {
        h.result={}; h.base_tables.clear(); h.labels.clear(); h.current_row=size_t(-1); h.next_row=0; h.offsets.clear(); return SQL_NO_DATA;
    });
}
