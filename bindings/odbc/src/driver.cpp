// @dottalk.file v1
// subsystem: bindings
// layer: driver
// owns: experimental ODBC connection and diagnostic ABI
// project: project.x64base.odbc
// lane: AIF-177
// owner: member.derald
// status: experimental
// @dottalk.contract X64BASE_ODBC_SPIKE_CONTRACT_V1
#include <windows.h>
#include <sql.h>
#include <sqlext.h>
#include "session.hpp"
#include <algorithm>
#include <climits>
#include <charconv>
#include <cmath>
#include <map>
#include <cstring>
#include <cwctype>
#include <cstdio>
#include <cwchar>
#include <limits>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

namespace {
// Opt-in developer trace: API names and opaque IDs only, never input strings.
struct DriverTrace {
    const char* function;
    SQLSMALLINT type;
    SQLHANDLE id;
    void write(const char* edge) noexcept {
        wchar_t path[32768]{};
        const auto n = GetEnvironmentVariableW(L"X64BASE_ODBC_TRACE", path, 32768);
        if (!n || n >= 32768) return;
        FILE* out{};
        if (_wfopen_s(&out,path,L"a") == 0 && out) {
            std::fprintf(out,"%s %s type=%d id=%p\n",edge,function,type,id);
            std::fclose(out);
        }
    }
    DriverTrace(const char* f, SQLSMALLINT t, SQLHANDLE h) : function(f),type(t),id(h) { write("enter"); }
    ~DriverTrace() { write("leave"); }
};
struct Binding { SQLSMALLINT type; SQLPOINTER data; SQLLEN capacity; SQLLEN* indicator; };
struct Handle {
    sqlsel::QueryResult result;
    size_t next_row = 0;
    size_t current_row = static_cast<size_t>(-1);
    std::map<SQLUSMALLINT,Binding> bindings;
    std::map<SQLUSMALLINT,size_t> offsets;
    std::vector<std::pair<std::string,std::wstring>> diagnostics;
    SQLSMALLINT type{};
    SQLHANDLE parent{};
    SQLINTEGER version{SQL_OV_ODBC3};
    SQLRETURN returned{SQL_SUCCESS};
    SQLHDESC descriptors[4]{}; // ARD, APD, IRD, IPD; owned by a statement
    std::unique_ptr<x64odbc::Session> session;
    char state[6]{};
    wchar_t message[256]{};
};
std::recursive_mutex mutex;
std::unordered_map<SQLHANDLE, std::unique_ptr<Handle>> handles;
std::uintptr_t serial = 1;
Handle* find(SQLHANDLE h, SQLSMALLINT type) {
    auto it = handles.find(h);
    return it != handles.end() && it->second->type == type ? it->second.get() : nullptr;
}
void clear(Handle* h) { if (h) { h->state[0] = 0; h->message[0] = 0; h->diagnostics.clear(); h->returned = SQL_SUCCESS; } }
SQLRETURN fail(Handle* h, const char* state, const wchar_t* message) {
    if (!h) return SQL_INVALID_HANDLE;
    h->returned = SQL_ERROR;
    std::copy_n(state, 5, h->state); h->state[5] = 0;
    std::wcsncpy(h->message, message, 255); h->message[255] = 0;
    return SQL_ERROR;
}
template<class F> SQLRETURN call(SQLHANDLE id, SQLSMALLINT type, F fn) noexcept {
    try {
        std::lock_guard<std::recursive_mutex> lock(mutex);
        auto* h = find(id, type);
        if (!h) return SQL_INVALID_HANDLE;
         clear(h);
        try { const auto result = fn(*h); if (auto* current = find(id,type)) current->returned = result; return result; }
        catch (const std::bad_alloc&) { return fail(h, "HY001", L"Memory allocation failed"); }
        catch (...) { return fail(h, "HY000", L"Internal driver failure"); }
    } catch (...) { return SQL_ERROR; }
}
// ODBC W functions use UTF-16 on Windows. Character counts are explicit here;
// SQLGetInfoW converts its byte capacity before calling this helper.
SQLRETURN text(Handle* h, const std::wstring& value, SQLWCHAR* out,
               SQLSMALLINT capacity, SQLSMALLINT* length) {
    if (capacity < 0) return fail(h, "HY090", L"Invalid buffer length");
    if (value.size() > static_cast<size_t>(SHRT_MAX)) return fail(h, "HY090", L"Result too long");
    if (length) *length = static_cast<SQLSMALLINT>(value.size());
    if (!out) return SQL_SUCCESS;
    const size_t count = capacity > 0 ? std::min(value.size(), static_cast<size_t>(capacity - 1)) : 0;
    if (capacity > 0) { std::copy_n(value.data(), count, out); out[count] = 0; }
    if (count < value.size()) {
        fail(h, "01004", L"String data right truncated"); return SQL_SUCCESS_WITH_INFO;
    }
    return SQL_SUCCESS;
}
std::wstring trim(std::wstring s) {
    const auto first = s.find_first_not_of(L" \t\r\n");
    if (first == std::wstring::npos) return {};
    return s.substr(first, s.find_last_not_of(L" \t\r\n") - first + 1);
}
bool parse(const std::wstring& input, std::wstring& root, std::wstring& driver) {
    bool seen_root = false, seen_driver = false;
    if (input.find(L'\0') != std::wstring::npos) return false;
    size_t pos = 0;
    while (pos < input.size()) {
        while (pos < input.size() && (input[pos] == L';' || iswspace(input[pos]))) ++pos;
        if (pos == input.size()) break;
        const auto eq = input.find(L'=', pos);
        if (eq == std::wstring::npos) return false;
        auto key = trim(input.substr(pos, eq - pos));
        for (auto& c : key) c = static_cast<wchar_t>(towupper(c));
        pos = eq + 1;
        while (pos < input.size() && iswspace(input[pos])) ++pos;
        std::wstring value;
        if (pos < input.size() && input[pos] == L'{') {
            ++pos; bool closed = false;
            while (pos < input.size()) {
                if (input[pos] == L'}') {
                    if (pos + 1 < input.size() && input[pos + 1] == L'}') { value += L'}'; pos += 2; }
                    else { ++pos; closed = true; break; }
                } else value += input[pos++];
            }
            if (!closed) return false;
            while (pos < input.size() && iswspace(input[pos])) ++pos;
            if (pos < input.size() && input[pos] != L';') return false;
        } else {
            auto end = input.find(L';', pos);
            if (end == std::wstring::npos) end = input.size();
            value = trim(input.substr(pos, end - pos)); pos = end;
        }
        if (key == L"DATABASE" || key == L"DBQ") {
            if (seen_root || value.empty()) return false;
            seen_root = true; root = std::move(value);
        } else if (key == L"DRIVER") {
            if (seen_driver || value.empty()) return false;
            seen_driver = true; driver = std::move(value);
        } else if (key != L"APP") return false; // APP is descriptive; credentials are not ignored
    }
    return seen_root && seen_driver;
}
std::wstring brace(const std::wstring& s) {
    std::wstring out = L"{";
    for (auto c : s) { out += c; if (c == L'}') out += c; }
    return out + L"}";
}
bool supported(SQLUSMALLINT id) {
    switch (id) {
    case SQL_API_SQLALLOCHANDLE: case SQL_API_SQLFREEHANDLE: case SQL_API_SQLFREESTMT:
    case SQL_API_SQLSETENVATTR: case SQL_API_SQLGETENVATTR:
    case SQL_API_SQLDRIVERCONNECT: case SQL_API_SQLDISCONNECT:
    case SQL_API_SQLSETCONNECTATTR: case SQL_API_SQLGETCONNECTATTR:
    case SQL_API_SQLGETDIAGREC: case SQL_API_SQLGETDIAGFIELD: case SQL_API_SQLGETINFO: case SQL_API_SQLGETFUNCTIONS:
    case SQL_API_SQLEXECDIRECT: case SQL_API_SQLNUMRESULTCOLS: case SQL_API_SQLDESCRIBECOL:
    case SQL_API_SQLFETCH: case SQL_API_SQLGETDATA: case SQL_API_SQLBINDCOL:
    case SQL_API_SQLCLOSECURSOR: case SQL_API_SQLROWCOUNT: case SQL_API_SQLMORERESULTS:
    case SQL_API_SQLGETSTMTATTR: case SQL_API_SQLGETDESCFIELD:
        return true;
    default: return false;
    }
}
}
#define X64_ODBC_API SQLRETURN SQL_API

// Required Unicode-driver discovery export. Named DSNs are not implemented in
// this development slice; advertise SQLConnect as unsupported in GetFunctions.
X64_ODBC_API SQLConnectW(SQLHDBC id, SQLWCHAR*, SQLSMALLINT, SQLWCHAR*, SQLSMALLINT,
                        SQLWCHAR*, SQLSMALLINT) {
    DriverTrace trace("SQLConnectW",SQL_HANDLE_DBC,id);
    return call(id, SQL_HANDLE_DBC, [&](Handle& h) -> SQLRETURN {
        return fail(&h, "HYC00", L"Use DSN-less SQLDriverConnectW with DATABASE");
    });
}

X64_ODBC_API SQLAllocHandle(SQLSMALLINT type, SQLHANDLE parent, SQLHANDLE* out) {
    DriverTrace trace("SQLAllocHandle",type,parent);
    try {
        std::lock_guard<std::recursive_mutex> lock(mutex);
        if (!out) return type == SQL_HANDLE_ENV ? SQL_ERROR : fail(find(parent,
            type == SQL_HANDLE_DBC ? SQL_HANDLE_ENV : SQL_HANDLE_DBC), "HY009", L"Null output handle");
        *out = SQL_NULL_HANDLE;
        Handle* p = nullptr;
        if (type == SQL_HANDLE_ENV) { if (parent) return SQL_INVALID_HANDLE; }
        else if (type == SQL_HANDLE_DBC) { p = find(parent, SQL_HANDLE_ENV); if (!p) return SQL_INVALID_HANDLE; }
        else if (type == SQL_HANDLE_STMT) {
            p = find(parent, SQL_HANDLE_DBC); if (!p) return SQL_INVALID_HANDLE;
            clear(p); if (!p->session) return fail(p, "08003", L"Connection not open");
        } else if (type == SQL_HANDLE_DESC) {
            p=find(parent,SQL_HANDLE_DBC); if (!p) return SQL_INVALID_HANDLE;
            clear(p); return fail(p,"HY092",L"Explicit descriptor allocation is unsupported");
        } else return SQL_ERROR;
        clear(p);
        if (serial == std::numeric_limits<std::uintptr_t>::max()) return fail(p, "HY001", L"Handle space exhausted");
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
                handles.erase(id); return fail(p,"HY001",L"Descriptor allocation failed");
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
        if (type == SQL_HANDLE_DESC) return fail(h,"HY017",L"Implicit descriptors cannot be freed directly");
        if (type != SQL_HANDLE_STMT) for (const auto& item : handles)
            if (item.second->parent == id) return fail(h, "HY010", L"Free child handles first");
        if (h->session) return fail(h, "HY010", L"Disconnect before freeing connection");
        if (type == SQL_HANDLE_STMT) for (auto descriptor : h->descriptors) handles.erase(descriptor);
        handles.erase(id); return SQL_SUCCESS;
    } catch (...) { return SQL_ERROR; }
}
X64_ODBC_API SQLFreeStmt(SQLHSTMT id, SQLUSMALLINT option) {
    DriverTrace trace("SQLFreeStmt",SQL_HANDLE_STMT,id);
    if (option == SQL_DROP) return SQLFreeHandle(SQL_HANDLE_STMT,id);
    return call(id,SQL_HANDLE_STMT,[&](Handle& h) -> SQLRETURN {
        if (option == SQL_CLOSE) { h.result={}; h.next_row=0; h.current_row=size_t(-1); h.offsets.clear(); return SQL_SUCCESS; }
        if (option == SQL_UNBIND) { h.bindings.clear(); return SQL_SUCCESS; }
        if (option == SQL_RESET_PARAMS) return SQL_SUCCESS;
        return fail(&h,"HY092",L"Invalid statement cleanup option");
    });
}
X64_ODBC_API SQLGetStmtAttrW(SQLHSTMT id, SQLINTEGER attr, SQLPOINTER value, SQLINTEGER, SQLINTEGER* length) {
    DriverTrace trace("SQLGetStmtAttrW",SQL_HANDLE_STMT,id);
    return call(id,SQL_HANDLE_STMT,[&](Handle& h) -> SQLRETURN {
        if (!value) return fail(&h,"HY009",L"Null statement attribute output");
        if(attr==SQL_ATTR_CURSOR_TYPE || attr==SQL_ATTR_CONCURRENCY || attr==SQL_ATTR_ROW_ARRAY_SIZE || attr==SQL_ATTR_ROW_BIND_TYPE) {
            *static_cast<SQLULEN*>(value)=attr==SQL_ATTR_CURSOR_TYPE ? SQL_CURSOR_FORWARD_ONLY : attr==SQL_ATTR_CONCURRENCY ? SQL_CONCUR_READ_ONLY : attr==SQL_ATTR_ROW_ARRAY_SIZE ? 1 : SQL_BIND_BY_COLUMN;
            if(length) *length=sizeof(SQLULEN); return SQL_SUCCESS;
        }
        int slot = -1;
        if (attr == SQL_ATTR_APP_ROW_DESC) slot=0;
        else if (attr == SQL_ATTR_APP_PARAM_DESC) slot=1;
        else if (attr == SQL_ATTR_IMP_ROW_DESC) slot=2;
        else if (attr == SQL_ATTR_IMP_PARAM_DESC) slot=3;
        if (slot < 0) return fail(&h,"HYC00",L"Statement attribute not implemented");
        *static_cast<SQLHDESC*>(value)=h.descriptors[slot];
        if (length) *length=sizeof(SQLHDESC); return SQL_SUCCESS;
    });
}
X64_ODBC_API SQLGetDescFieldW(SQLHDESC id, SQLSMALLINT record, SQLSMALLINT field,
                            SQLPOINTER value, SQLINTEGER, SQLINTEGER* length) {
    DriverTrace trace("SQLGetDescFieldW",SQL_HANDLE_DESC,id);
    return call(id,SQL_HANDLE_DESC,[&](Handle& h) -> SQLRETURN {
        if (!value) return fail(&h,"HY009",L"Null descriptor field output");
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
        (void)record;
        return fail(&h,"HYC00",L"Descriptor field not implemented");
    });
}
X64_ODBC_API SQLSetEnvAttr(SQLHENV id, SQLINTEGER attr, SQLPOINTER value, SQLINTEGER) {
    DriverTrace trace("SQLSetEnvAttr",SQL_HANDLE_ENV,id);
    return call(id, SQL_HANDLE_ENV, [&](Handle& h) -> SQLRETURN {
        if (attr != SQL_ATTR_ODBC_VERSION) return fail(&h, "HYC00", L"Unsupported environment attribute");
        const auto v = reinterpret_cast<std::uintptr_t>(value);
        if (v != SQL_OV_ODBC3 && v != SQL_OV_ODBC3_80) return fail(&h, "HYC00", L"ODBC 3.x required");
        h.version = static_cast<SQLINTEGER>(v); return SQL_SUCCESS;
    });
}
X64_ODBC_API SQLGetEnvAttr(SQLHENV id, SQLINTEGER attr, SQLPOINTER value, SQLINTEGER, SQLINTEGER* length) {
    DriverTrace trace("SQLGetEnvAttr",SQL_HANDLE_ENV,id);
    return call(id, SQL_HANDLE_ENV, [&](Handle& h) -> SQLRETURN {
        if (attr != SQL_ATTR_ODBC_VERSION) return fail(&h, "HYC00", L"Unsupported environment attribute");
        if (!value) return fail(&h, "HY009", L"Null attribute output");
        *static_cast<SQLINTEGER*>(value) = h.version; if (length) *length = sizeof(SQLINTEGER); return SQL_SUCCESS;
    });
}
X64_ODBC_API SQLDriverConnectW(SQLHDBC id, SQLHWND, SQLWCHAR* input, SQLSMALLINT length,
                         SQLWCHAR* output, SQLSMALLINT capacity, SQLSMALLINT* output_length, SQLUSMALLINT completion) {
    DriverTrace trace("SQLDriverConnectW",SQL_HANDLE_DBC,id);
    return call(id, SQL_HANDLE_DBC, [&](Handle& h) -> SQLRETURN {
        if (h.session) return fail(&h, "08002", L"Connection already open");
        if (completion == SQL_DRIVER_PROMPT) return fail(&h, "HYC00", L"Interactive connection is unsupported");
        if (completion != SQL_DRIVER_NOPROMPT && completion != SQL_DRIVER_COMPLETE && completion != SQL_DRIVER_COMPLETE_REQUIRED)
            return fail(&h,"HY110",L"Invalid driver completion value");
        if (!input) return fail(&h, "HY009", L"Null connection string");
        if ((length < 0 && length != SQL_NTS) || capacity < 0) return fail(&h, "HY090", L"Invalid string length");
        const auto n = length == SQL_NTS ? wcsnlen_s(input, 8193) : static_cast<size_t>(length);
        if (n > 8192) return fail(&h, "HY090", L"Connection string exceeds development limit");
        std::wstring root, driver;
        if (!parse(std::wstring(input, n), root, driver)) return fail(&h, "HY000", L"Expected DRIVER and one DATABASE; unknown options are refused");
        std::unique_ptr<x64odbc::Session> session;
        try { session = std::make_unique<x64odbc::Session>(std::filesystem::path(root)); }
        catch (const x64odbc::Error&) { return fail(&h, "08001", L"Cannot open data root"); }
        const auto result = text(&h, L"DRIVER=" + brace(driver) + L";DATABASE=" + brace(root) + L";", output, capacity, output_length);
        if (result == SQL_ERROR) return result;
        h.session = std::move(session); return result;
    });
}
X64_ODBC_API SQLDisconnect(SQLHDBC id) {
    DriverTrace trace("SQLDisconnect",SQL_HANDLE_DBC,id);
    return call(id, SQL_HANDLE_DBC, [&](Handle& h) -> SQLRETURN {
        if (!h.session) return fail(&h, "08003", L"Connection not open");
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
X64_ODBC_API SQLSetConnectAttrW(SQLHDBC id, SQLINTEGER attr, SQLPOINTER value, SQLINTEGER) {
    DriverTrace trace("SQLSetConnectAttrW",SQL_HANDLE_DBC,id);
    return call(id, SQL_HANDLE_DBC, [&](Handle& h) -> SQLRETURN {
        const auto v = reinterpret_cast<std::uintptr_t>(value);
        if (attr == SQL_ATTR_ACCESS_MODE) {
            if (v == SQL_MODE_READ_ONLY) return SQL_SUCCESS;
            if (v != SQL_MODE_READ_WRITE) return fail(&h,"HY024",L"Invalid access mode");
            fail(&h,"01S02",L"Access mode substituted with read-only"); return SQL_SUCCESS_WITH_INFO;
        }
        if (attr == SQL_ATTR_AUTOCOMMIT) return v == SQL_AUTOCOMMIT_ON ? SQL_SUCCESS : fail(&h, "HYC00", L"Transactions are unsupported");
        if (attr == SQL_ATTR_LOGIN_TIMEOUT) {
            if (v == 0) return SQL_SUCCESS;
            fail(&h,"01S02",L"Login timeout substituted with zero"); return SQL_SUCCESS_WITH_INFO;
        }
        return fail(&h, "HYC00", L"Unsupported connection attribute");
    });
}
X64_ODBC_API SQLGetConnectAttrW(SQLHDBC id, SQLINTEGER attr, SQLPOINTER value, SQLINTEGER, SQLINTEGER* length) {
    DriverTrace trace("SQLGetConnectAttrW",SQL_HANDLE_DBC,id);
    return call(id, SQL_HANDLE_DBC, [&](Handle& h) -> SQLRETURN {
        if (!value) return fail(&h, "HY009", L"Null attribute output");
        SQLUINTEGER result{};
        if (attr == SQL_ATTR_ACCESS_MODE) result = SQL_MODE_READ_ONLY;
        else if (attr == SQL_ATTR_AUTOCOMMIT) result = SQL_AUTOCOMMIT_ON;
        else if (attr == SQL_ATTR_CONNECTION_DEAD) result = h.session ? SQL_CD_FALSE : SQL_CD_TRUE;
        else if (attr != SQL_ATTR_LOGIN_TIMEOUT) return fail(&h, "HYC00", L"Unsupported connection attribute");
        *static_cast<SQLUINTEGER*>(value) = result; if (length) *length = sizeof(result); return SQL_SUCCESS;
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
        const wchar_t* diag_message=h->diagnostics.empty() ? h->message : h->diagnostics[record-1].second.c_str();
        if (field == SQL_DIAG_NATIVE) { if (!output) return SQL_ERROR; *static_cast<SQLINTEGER*>(output) = 0; return SQL_SUCCESS; }
        std::wstring value;
        if (field == SQL_DIAG_MESSAGE_TEXT) value = diag_message;
        else if (field == SQL_DIAG_CLASS_ORIGIN)
            value = std::strncmp(diag_state,"IM",2)==0 ? L"ODBC 3.0" : L"ISO 9075";
        else if (field == SQL_DIAG_SUBCLASS_ORIGIN) {
            // Only ODBC-defined subclasses this driver can currently emit.
            const bool odbc = std::strncmp(diag_state,"IM",2)==0 ||
                std::strcmp(diag_state,"01S02")==0 || std::strcmp(diag_state,"HY110")==0;
            value=odbc ? L"ODBC 3.0" : L"ISO 9075";
        }
        else if (field == SQL_DIAG_CONNECTION_NAME || field == SQL_DIAG_SERVER_NAME) value = L"";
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
        if (capacity < 0) return fail(&h, "HY090", L"Invalid info buffer length");
        const wchar_t* answer = nullptr;
        switch (info) {
        case SQL_DRIVER_ODBC_VER: answer = L"03.80"; break;
        case SQL_DRIVER_VER: answer = L"00.01.0000"; break;
        case SQL_DRIVER_NAME: answer = L"x64base_odbc.dll"; break;
        case SQL_DBMS_NAME: answer = L"x64base experimental read-only SQL"; break;
        case SQL_DATA_SOURCE_READ_ONLY: answer = L"Y"; break;
        case SQL_GETDATA_EXTENSIONS:
            if (!value) return fail(&h,"HY009",L"Null info output");
            *static_cast<SQLUINTEGER*>(value)=SQL_GD_ANY_COLUMN | SQL_GD_ANY_ORDER | SQL_GD_BOUND;
            if(length) *length=sizeof(SQLUINTEGER); return SQL_SUCCESS;
        case SQL_TXN_CAPABLE:
            if (!value) return fail(&h, "HY009", L"Null info output");
            *static_cast<SQLUSMALLINT*>(value) = SQL_TC_NONE;
            if (length) *length = sizeof(SQLUSMALLINT); return SQL_SUCCESS;
        default: return fail(&h, "HYC00", L"Info type is not implemented");
        }
        SQLSMALLINT chars{};
        const auto result = text(&h, answer, static_cast<SQLWCHAR*>(value), capacity / sizeof(SQLWCHAR), &chars);
        if (length) *length = chars * sizeof(SQLWCHAR); return result;
    });
}
X64_ODBC_API SQLGetFunctions(SQLHDBC id, SQLUSMALLINT function, SQLUSMALLINT* result) {
    DriverTrace trace("SQLGetFunctions",SQL_HANDLE_DBC,id);
    return call(id, SQL_HANDLE_DBC, [&](Handle& h) -> SQLRETURN {
        if (!result) return fail(&h, "HY009", L"Null function output");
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
SQLSMALLINT sql_type(const dottalk::TupleColumn& c) {
    return c.ftype == 'N' ? (c.fdec ? SQL_DOUBLE : SQL_BIGINT) : SQL_CHAR;
}
SQLRETURN copy_cell(Handle& h, SQLUSMALLINT column, SQLSMALLINT type,
                    SQLPOINTER output, SQLLEN capacity, SQLLEN* indicator, bool chunks) {
    if (!h.result.ok || h.current_row >= h.result.rows.size()) return fail(&h,"24000",L"No current result row");
    if (!column || column > h.result.columns.size()) return fail(&h,"07009",L"Invalid column number");
    if (capacity < 0) return fail(&h,"HY090",L"Negative buffer length");
    if (!output) return fail(&h,"HY009",L"Null data buffer");
    auto& offset=h.offsets[column];
    if (chunks && offset==size_t(-1)) return SQL_NO_DATA;
    const auto& row=h.result.rows[h.current_row];
    if (row.cell_kind(column-1)!=dottalk::TupleCellKind::Present) {
        if (!indicator) return fail(&h,"22002",L"NULL requires an indicator");
        *indicator=SQL_NULL_DATA; if(chunks) offset=size_t(-1); return SQL_SUCCESS;
    }
    const auto& value=row.values[column-1];
    if (type==SQL_C_DEFAULT) type=sql_type(h.result.columns[column-1])==SQL_CHAR ? SQL_C_CHAR :
        sql_type(h.result.columns[column-1])==SQL_BIGINT ? SQL_C_SBIGINT : SQL_C_DOUBLE;
    if (type==SQL_C_CHAR || type==SQL_C_WCHAR) {
        if(type==SQL_C_WCHAR && std::any_of(value.begin(),value.end(),[](unsigned char c){return c>127;}))
            return fail(&h,"22018",L"Non-ASCII text encoding is not defined by this slice");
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
        if(n<remain || !slots) { fail(&h,"01004",L"String data right truncated"); return SQL_SUCCESS_WITH_INFO; }
        return SQL_SUCCESS;
    }
    const auto first=value.find_first_not_of(' '), last=value.find_last_not_of(' ');
    if(first==std::string::npos) return fail(&h,"22018",L"Blank numeric value is not NULL");
    const std::string number=value.substr(first,last-first+1);
    if(type==SQL_C_SBIGINT || type==SQL_C_SLONG) {
        long long n{}; auto parsed=std::from_chars(number.data(),number.data()+number.size(),n);
        if(parsed.ec==std::errc::result_out_of_range) return fail(&h,"22003",L"Numeric value out of range");
        if(parsed.ec!=std::errc{} || parsed.ptr!=number.data()+number.size()) return fail(&h,"22018",L"Invalid integral value");
        if(type==SQL_C_SLONG) {
            if(n<INT32_MIN || n>INT32_MAX) return fail(&h,"22003",L"32-bit numeric overflow");
            *static_cast<SQLINTEGER*>(output)=static_cast<SQLINTEGER>(n); if(indicator) *indicator=sizeof(SQLINTEGER);
        } else { *static_cast<SQLBIGINT*>(output)=n; if(indicator) *indicator=sizeof(SQLBIGINT); }
    } else if(type==SQL_C_DOUBLE) {
        double n{}; auto parsed=std::from_chars(number.data(),number.data()+number.size(),n);
        if(parsed.ec==std::errc::result_out_of_range || !std::isfinite(n)) return fail(&h,"22003",L"Numeric value out of range");
        if(parsed.ec!=std::errc{} || parsed.ptr!=number.data()+number.size()) return fail(&h,"22018",L"Invalid numeric value");
        *static_cast<double*>(output)=n; if(indicator) *indicator=sizeof(double);
    } else return fail(&h,"HYC00",L"C target type is not implemented");
    if(chunks) offset=size_t(-1);
    return SQL_SUCCESS;
}
}
X64_ODBC_API SQLExecDirectW(SQLHSTMT id, SQLWCHAR* input, SQLINTEGER length) {
    return call(id,SQL_HANDLE_STMT,[&](Handle& h)->SQLRETURN {
        auto* dbc=find(h.parent,SQL_HANDLE_DBC);
        if(!dbc || !dbc->session) return fail(&h,"08003",L"Connection is not open");
        if(h.result.ok) return fail(&h,"24000",L"Close the active cursor before executing again");
        if(!input) return fail(&h,"HY009",L"Null SQL text");
        if(length<0 && length!=SQL_NTS) return fail(&h,"HY090",L"Invalid SQL length");
        const size_t n=length==SQL_NTS ? std::wcslen(input) : static_cast<size_t>(length);
        std::string sql; sql.reserve(n);
        for(size_t i=0;i<n;++i) {
            if(input[i]==0 || input[i]>127) return fail(&h,"HYC00",L"This slice accepts ASCII SQL text only");
            sql+=static_cast<char>(input[i]);
        }
        auto result=dbc->session->execute_select(sql);
        if(!result.rows.ok) {
            for(const auto& d:result.diagnostics) if(d.is_error())
                h.diagnostics.push_back({d.sqlstate(),std::wstring(d.text.begin(),d.text.end())});
            if(h.diagnostics.empty()) return fail(&h,"HY000",L"SELECT failed without diagnostics");
            return fail(&h,h.diagnostics.front().first.c_str(),h.diagnostics.front().second.c_str());
        }
        for(const auto& c:result.rows.columns)
            if(c.ftype!='C' && c.ftype!='N') return fail(&h,"0A000",L"Result type is unsupported by this read-only slice");
        h.result=std::move(result.rows); h.next_row=0; h.current_row=size_t(-1); h.offsets.clear();
        return SQL_SUCCESS;
    });
}
X64_ODBC_API SQLNumResultCols(SQLHSTMT id, SQLSMALLINT* count) {
    return call(id,SQL_HANDLE_STMT,[&](Handle& h)->SQLRETURN {
        if(!count) return fail(&h,"HY009",L"Null column count");
        if(h.result.columns.size()>SHRT_MAX) return fail(&h,"HY000",L"Too many columns");
        *count=static_cast<SQLSMALLINT>(h.result.columns.size()); return SQL_SUCCESS;
    });
}
X64_ODBC_API SQLDescribeColW(SQLHSTMT id, SQLUSMALLINT column, SQLWCHAR* name, SQLSMALLINT capacity,
    SQLSMALLINT* length, SQLSMALLINT* type, SQLULEN* size, SQLSMALLINT* scale, SQLSMALLINT* nullable) {
    return call(id,SQL_HANDLE_STMT,[&](Handle& h)->SQLRETURN {
        if(!column || column>h.result.columns.size()) return fail(&h,"07009",L"Invalid column number");
        const auto& c=h.result.columns[column-1];
        if(type) *type=sql_type(c); if(size) *size=c.ftype=='N' ? (c.fdec ? 15 : 19) : std::max(1,c.flen);
        if(scale) *scale=static_cast<SQLSMALLINT>(c.fdec);
        if(nullable) *nullable=c.nullable ? SQL_NULLABLE : SQL_NULLABLE_UNKNOWN;
        return text(&h,std::wstring(c.name.begin(),c.name.end()),name,capacity,length);
    });
}
X64_ODBC_API SQLBindCol(SQLHSTMT id, SQLUSMALLINT column, SQLSMALLINT type, SQLPOINTER data, SQLLEN capacity, SQLLEN* indicator) {
    return call(id,SQL_HANDLE_STMT,[&](Handle& h)->SQLRETURN {
        if(!column) return fail(&h,"07009",L"Bookmarks are unsupported");
        if(capacity<0) return fail(&h,"HY090",L"Negative buffer length");
        if(data && type!=SQL_C_CHAR && type!=SQL_C_WCHAR && type!=SQL_C_SBIGINT && type!=SQL_C_SLONG && type!=SQL_C_DOUBLE && type!=SQL_C_DEFAULT)
            return fail(&h,"HYC00",L"C target type is not implemented");
        if(!data) h.bindings.erase(column); else h.bindings[column]={type,data,capacity,indicator};
        return SQL_SUCCESS;
    });
}
X64_ODBC_API SQLFetch(SQLHSTMT id) {
    return call(id,SQL_HANDLE_STMT,[&](Handle& h)->SQLRETURN {
        if(!h.result.ok) return fail(&h,"24000",L"No open cursor");
        h.offsets.clear(); h.current_row=size_t(-1);
        if(h.next_row>=h.result.rows.size()) return SQL_NO_DATA;
        h.current_row=h.next_row++;
        SQLRETURN rc=SQL_SUCCESS;
        for(const auto& [column,b]:h.bindings) {
            auto r=copy_cell(h,column,b.type,b.data,b.capacity,b.indicator,false);
            if(r==SQL_ERROR) return r;
            if(r==SQL_SUCCESS_WITH_INFO) rc=r;
        }
        return rc;
    });
}
X64_ODBC_API SQLGetData(SQLHSTMT id, SQLUSMALLINT column, SQLSMALLINT type, SQLPOINTER data, SQLLEN capacity, SQLLEN* indicator) {
    return call(id,SQL_HANDLE_STMT,[&](Handle& h){return copy_cell(h,column,type,data,capacity,indicator,true);});
}
X64_ODBC_API SQLCloseCursor(SQLHSTMT id) {
    return call(id,SQL_HANDLE_STMT,[&](Handle& h)->SQLRETURN {
        if(!h.result.ok) return fail(&h,"24000",L"No open cursor");
        h.result={}; h.current_row=size_t(-1); h.next_row=0; h.offsets.clear(); return SQL_SUCCESS;
    });
}
X64_ODBC_API SQLRowCount(SQLHSTMT id, SQLLEN* count) {
    return call(id,SQL_HANDLE_STMT,[&](Handle& h)->SQLRETURN {
        if(!count) return fail(&h,"HY009",L"Null row count");
        *count=-1; return SQL_SUCCESS; // SELECT row count is unspecified, not a DML count.
    });
}
X64_ODBC_API SQLMoreResults(SQLHSTMT id) {
    return call(id,SQL_HANDLE_STMT,[&](Handle& h)->SQLRETURN {
        h.result={}; h.current_row=size_t(-1); h.next_row=0; h.offsets.clear(); return SQL_NO_DATA;
    });
}
