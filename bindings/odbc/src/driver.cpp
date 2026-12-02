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
struct Handle {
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
void clear(Handle* h) { if (h) { h->state[0] = 0; h->message[0] = 0; h->returned = SQL_SUCCESS; } }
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
        if (option == SQL_CLOSE || option == SQL_UNBIND || option == SQL_RESET_PARAMS) return SQL_SUCCESS;
        return fail(&h,"HY092",L"Invalid statement cleanup option");
    });
}
X64_ODBC_API SQLGetStmtAttrW(SQLHSTMT id, SQLINTEGER attr, SQLPOINTER value, SQLINTEGER, SQLINTEGER* length) {
    DriverTrace trace("SQLGetStmtAttrW",SQL_HANDLE_STMT,id);
    return call(id,SQL_HANDLE_STMT,[&](Handle& h) -> SQLRETURN {
        if (!value) return fail(&h,"HY009",L"Null statement attribute output");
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
            *static_cast<SQLSMALLINT*>(value)=field==SQL_DESC_ALLOC_TYPE ? SQL_DESC_ALLOC_AUTO : 0;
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
        if (record != 1 || !h->state[0]) return SQL_NO_DATA;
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
        if (field == SQL_DIAG_NUMBER) { if (!output) return SQL_ERROR; *static_cast<SQLINTEGER*>(output) = h->state[0] ? 1 : 0; return SQL_SUCCESS; }
        if (field == SQL_DIAG_RETURNCODE) { if (!output) return SQL_ERROR; *static_cast<SQLRETURN*>(output) = h->returned; return SQL_SUCCESS; }
        if (record < 1) return SQL_ERROR;
        if (record != 1 || !h->state[0]) return SQL_NO_DATA;
        if (field == SQL_DIAG_NATIVE) { if (!output) return SQL_ERROR; *static_cast<SQLINTEGER*>(output) = 0; return SQL_SUCCESS; }
        std::wstring value;
        if (field == SQL_DIAG_MESSAGE_TEXT) value = h->message;
        else if (field == SQL_DIAG_CLASS_ORIGIN)
            value = std::strncmp(h->state,"IM",2)==0 ? L"ODBC 3.0" : L"ISO 9075";
        else if (field == SQL_DIAG_SUBCLASS_ORIGIN) {
            // Only ODBC-defined subclasses this driver can currently emit.
            const bool odbc = std::strncmp(h->state,"IM",2)==0 ||
                std::strcmp(h->state,"01S02")==0 || std::strcmp(h->state,"HY110")==0;
            value=odbc ? L"ODBC 3.0" : L"ISO 9075";
        }
        else if (field == SQL_DIAG_CONNECTION_NAME || field == SQL_DIAG_SERVER_NAME) value = L"";
        else if (field == SQL_DIAG_SQLSTATE) for (int i=0;i<5;++i) value += h->state[i];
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
        case SQL_DBMS_NAME: answer = L"x64base development connection slice"; break;
        case SQL_DATA_SOURCE_READ_ONLY: answer = L"Y"; break;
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
