// @dottalk.file v1
// subsystem: bindings
// layer: test
// owns: Windows Driver Manager connection lifecycle proof
// project: project.x64base.odbc
// lane: AIF-177
// owner: member.derald
// status: experimental
// @dottalk.contract X64BASE_ODBC_SPIKE_CONTRACT_V1
#include <windows.h>
#include <sql.h>
#include <sqlext.h>
#include <chrono>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string>

namespace fs = std::filesystem;
void require(bool condition, const char* message) { if (!condition) throw std::runtime_error(message); }
// Driver Manager requires a registered driver name on Windows. Redirect its
// HKLM/HKCU view in this process only to a fresh volatile scratch key; never
// install a machine/user ODBC driver or change existing ODBC configuration.
class RegistrySandbox {
    HKEY root_{};
    std::wstring path_;
    bool machine_{false}, user_{false};
public:
    RegistrySandbox(const std::wstring& driver, const std::wstring& suffix) {
        path_ = L"Software\\x64base\\ODBCConnectionTests\\" + suffix;
        DWORD disposition{};
        require(RegCreateKeyExW(HKEY_CURRENT_USER, path_.c_str(), 0, nullptr, REG_OPTION_VOLATILE,
            KEY_ALL_ACCESS, nullptr, &root_, &disposition) == ERROR_SUCCESS, "Scratch registry creation failed");
        if (disposition != REG_CREATED_NEW_KEY) { RegCloseKey(root_); root_=nullptr; throw std::runtime_error("Registry scratch collision"); }
        try {
            HKEY entry{};
            require(RegCreateKeyExW(root_, L"SOFTWARE\\ODBC\\ODBCINST.INI\\x64base-connection-test", 0,
                nullptr, REG_OPTION_VOLATILE, KEY_ALL_ACCESS, nullptr, &entry, nullptr) == ERROR_SUCCESS,
                "Sandbox driver key failed");
            const auto result = RegSetValueExW(entry, L"Driver", 0, REG_SZ,
                reinterpret_cast<const BYTE*>(driver.c_str()), static_cast<DWORD>((driver.size()+1)*sizeof(wchar_t)));
            RegCloseKey(entry);
            require(result == ERROR_SUCCESS, "Sandbox driver path failed");
            require(RegOverridePredefKey(HKEY_LOCAL_MACHINE, root_) == ERROR_SUCCESS, "HKLM test view failed"); machine_ = true;
            require(RegOverridePredefKey(HKEY_CURRENT_USER, root_) == ERROR_SUCCESS, "HKCU test view failed"); user_ = true;
        } catch (...) { cleanup(); throw; }
    }
    void cleanup() noexcept {
        if (user_) { RegOverridePredefKey(HKEY_CURRENT_USER,nullptr); user_=false; }
        if (machine_) { RegOverridePredefKey(HKEY_LOCAL_MACHINE,nullptr); machine_=false; }
        if (root_) { RegCloseKey(root_); root_=nullptr; RegDeleteTreeW(HKEY_CURRENT_USER,path_.c_str()); }
    }
    ~RegistrySandbox() { cleanup(); }
    void verify_cleanup() {
        cleanup();
        HKEY check{};
        const auto result = RegOpenKeyExW(HKEY_CURRENT_USER,path_.c_str(),0,KEY_READ,&check);
        if (check) RegCloseKey(check);
        require(result == ERROR_FILE_NOT_FOUND, "Scratch registry was not removed");
    }
};
std::wstring diag(SQLSMALLINT type, SQLHANDLE handle) {
    SQLWCHAR state[6]{}, message[512]{}; SQLINTEGER native{}; SQLSMALLINT n{};
    const auto dr = SQLGetDiagRecW(type, handle, 1, state, &native, message, 512, &n); if (!SQL_SUCCEEDED(dr)) { std::wcerr << L"diag rc=" << dr << L" state=" << state << L" text=" << message << L"\n"; return L"no diagnostic"; }
    return std::wstring(state) + L": " + message;
}
void ok(SQLRETURN rc, SQLSMALLINT type, SQLHANDLE handle, const char* message) {
    if (!SQL_SUCCEEDED(rc)) { std::wcerr << diag(type, handle) << L'\n'; throw std::runtime_error(message); }
}
std::wstring braces(const std::wstring& s) {
    std::wstring out = L"{"; for (auto c : s) { out += c; if (c == L'}') out += c; } return out + L"}";
}
SQLRETURN connect(SQLHDBC dbc, const std::wstring& driver, const fs::path& root,
                  SQLWCHAR* output = nullptr, SQLSMALLINT capacity = 0, SQLSMALLINT* n = nullptr) {
    auto input = L"DRIVER=" + braces(driver) + L";DATABASE=" + braces(root.wstring()) + L";";
    return SQLDriverConnectW(dbc, nullptr, input.data(), SQL_NTS, output, capacity, n, SQL_DRIVER_NOPROMPT);
}
int wmain(int argc, wchar_t** argv) {
    if (argc != 2) return 2;
    static_assert(sizeof(void*) == 8);
    const auto root = fs::temp_directory_path() / (L"x64odbc-dm-" +
        std::to_wstring(std::chrono::steady_clock::now().time_since_epoch().count()));
    if (!fs::create_directory(root)) return 2;
    fs::create_directory(root / L"a"); fs::create_directory(root / L"b");
    if (GetEnvironmentVariableW(L"X64BASE_ODBC_TRACE",nullptr,0)==0)
        SetEnvironmentVariableW(L"X64BASE_ODBC_TRACE", (root / L"driver-trace.log").c_str());
    SQLHENV env{}; SQLHDBC a{}, b{}; SQLHSTMT stmt{};
    try {
        RegistrySandbox registry(argv[1], root.filename().wstring());
        const std::wstring driver = L"x64base-connection-test";
        ok(SQLAllocHandle(SQL_HANDLE_ENV, SQL_NULL_HANDLE, &env), SQL_HANDLE_ENV, env, "ENV allocation failed");
        ok(SQLSetEnvAttr(env, SQL_ATTR_ODBC_VERSION, reinterpret_cast<SQLPOINTER>(SQL_OV_ODBC3), 0), SQL_HANDLE_ENV, env, "ENV version failed");
        ok(SQLAllocHandle(SQL_HANDLE_DBC, env, &a), SQL_HANDLE_ENV, env, "DBC A failed");
        ok(SQLAllocHandle(SQL_HANDLE_DBC, env, &b), SQL_HANDLE_ENV, env, "DBC B failed");
        for (auto dbc : {a,b})
            ok(SQLSetConnectAttrW(dbc, SQL_ATTR_ACCESS_MODE, reinterpret_cast<SQLPOINTER>(SQL_MODE_READ_ONLY), 0), SQL_HANDLE_DBC, dbc, "read-only attr failed");
        SQLWCHAR output[1024]{}; SQLSMALLINT length{};
        ok(connect(a, driver, root / L"a", output, 1024, &length), SQL_HANDLE_DBC, a, "Driver Manager connect A failed");
        require(length > 0 && std::wstring(output).find(L"DATABASE=") != std::wstring::npos, "No completed connection string");
        const std::wstring completed = output;
        require(completed.find(L"DRIVER=") != std::wstring::npos, "Completed string cannot select driver");
        ok(connect(b, driver, root / L"b"), SQL_HANDLE_DBC, b, "Driver Manager connect B failed");
        SQLUINTEGER access{};
        ok(SQLGetConnectAttrW(a, SQL_ATTR_ACCESS_MODE, &access, sizeof(access), nullptr), SQL_HANDLE_DBC, a, "Access query failed");
        require(access == SQL_MODE_READ_ONLY, "Connection advertised writable access");
        require(SQLSetConnectAttrW(a, SQL_ATTR_ACCESS_MODE, reinterpret_cast<SQLPOINTER>(SQL_MODE_READ_WRITE), 0) == SQL_SUCCESS_WITH_INFO, "Missing read-only substitution warning");
        require(diag(SQL_HANDLE_DBC,a).substr(0,5) == L"01S02", "Wrong access-mode substitution diagnostic");
        ok(SQLGetConnectAttrW(a,SQL_ATTR_ACCESS_MODE,&access,sizeof(access),nullptr),SQL_HANDLE_DBC,a,"Effective access read failed");
        require(access==SQL_MODE_READ_ONLY,"Read/write substitution enabled writes");
        require(SQLSetConnectAttrW(a,SQL_ATTR_LOGIN_TIMEOUT,reinterpret_cast<SQLPOINTER>(7),0)==SQL_SUCCESS_WITH_INFO,
            "Missing login-timeout substitution warning");
        ok(SQLGetConnectAttrW(a,SQL_ATTR_LOGIN_TIMEOUT,&access,sizeof(access),nullptr),SQL_HANDLE_DBC,a,"Timeout query failed");
        require(access==0,"Timeout readback contradicted substitution");
        require(SQLSetConnectAttrW(a,SQL_ATTR_AUTOCOMMIT,reinterpret_cast<SQLPOINTER>(SQL_AUTOCOMMIT_OFF),0)==SQL_ERROR,
            "Transactions unexpectedly enabled");
        SQLWCHAR origin[32]{};
        ok(SQLGetDiagFieldW(SQL_HANDLE_DBC,a,1,SQL_DIAG_CLASS_ORIGIN,origin,sizeof(origin),nullptr),SQL_HANDLE_DBC,a,"Class origin failed");
        require(std::wstring(origin)==L"ISO 9075","HY class origin is not ISO");
        SQLHDESC explicit_desc{};
        require(SQLAllocHandle(SQL_HANDLE_DESC,a,&explicit_desc)==SQL_ERROR,"Explicit descriptor unexpectedly allocated");
        require(diag(SQL_HANDLE_DBC,a).substr(0,5)==L"HY092","Explicit descriptor lacks diagnostic");
        SQLUSMALLINT available = 99;
        ok(SQLGetFunctions(a, SQL_API_SQLEXECDIRECT, &available), SQL_HANDLE_DBC, a, "Capability query failed");
        require(available == SQL_FALSE, "Unimplemented query capability advertised");
        SQLWCHAR readonly[2]{};
        ok(SQLGetInfoW(a, SQL_DATA_SOURCE_READ_ONLY, readonly, sizeof(readonly), &length), SQL_HANDLE_DBC,a,"Read-only info failed");
        require(std::wstring(readonly) == L"Y", "Read-only info incorrect");
        ok(SQLAllocHandle(SQL_HANDLE_STMT, a, &stmt), SQL_HANDLE_DBC, a, "Statement allocation failed");
        ok(SQLFreeHandle(SQL_HANDLE_STMT, stmt), SQL_HANDLE_STMT, stmt, "Statement free failed"); stmt = nullptr;
        ok(SQLAllocHandle(SQL_HANDLE_STMT, a, &stmt), SQL_HANDLE_DBC, a, "Second statement allocation failed");
        SQLHDESC descriptors[4]{};
        const SQLINTEGER attributes[] = {SQL_ATTR_APP_ROW_DESC,SQL_ATTR_APP_PARAM_DESC,
            SQL_ATTR_IMP_ROW_DESC,SQL_ATTR_IMP_PARAM_DESC};
        for (int i=0;i<4;++i) {
            ok(SQLGetStmtAttrW(stmt,attributes[i],&descriptors[i],sizeof(SQLHDESC),nullptr),
                SQL_HANDLE_STMT,stmt,"Implicit descriptor lookup failed");
            require(descriptors[i] != SQL_NULL_HDESC,"Null implicit descriptor");
            for (int j=0;j<i;++j) require(descriptors[i]!=descriptors[j],"Shared implicit descriptors");
            SQLSMALLINT alloc{};
            ok(SQLGetDescFieldW(descriptors[i],0,SQL_DESC_ALLOC_TYPE,&alloc,0,nullptr),
                SQL_HANDLE_DESC,descriptors[i],"Descriptor ownership lookup failed");
            require(alloc==SQL_DESC_ALLOC_AUTO,"Descriptor ownership is not automatic");
        }
        ok(SQLDisconnect(a), SQL_HANDLE_DBC,a,"Disconnect A failed");
        stmt = nullptr; // SQLDisconnect automatically drops its statements.
        ok(SQLGetConnectAttrW(b,SQL_ATTR_ACCESS_MODE,&access,sizeof(access),nullptr),SQL_HANDLE_DBC,b,"A disconnect damaged B");
        require(connect(a,driver,root / L"missing") == SQL_ERROR,"Missing data root connected");
        const auto missing_diag = diag(SQL_HANDLE_DBC,a);
        if (missing_diag.substr(0,5) != L"08001") std::wcerr << missing_diag << L'\n';
        require(missing_diag.substr(0,5) == L"08001","Wrong missing-root diagnostic");
        SQLWCHAR diagnostic_buffer[3]{}; SQLWCHAR state[6]{}; SQLSMALLINT diag_length{};
        require(SQLGetDiagRecW(SQL_HANDLE_DBC,a,1,state,nullptr,diagnostic_buffer,3,&diag_length) == SQL_SUCCESS_WITH_INFO,
            "Diagnostic truncation not signaled");
        require(std::wstring(state) == L"08001" && diag_length > 2 && diagnostic_buffer[2] == 0, "Diagnostic length/termination incorrect");
        require(diag(SQL_HANDLE_DBC,a).substr(0,5) == L"08001", "Diagnostic read overwrote original record");
        auto replay = completed;
        ok(SQLDriverConnectW(a,nullptr,replay.data(),SQL_NTS,nullptr,0,nullptr,SQL_DRIVER_NOPROMPT),
            SQL_HANDLE_DBC,a,"Completed-string replay failed");
        ok(SQLDisconnect(a),SQL_HANDLE_DBC,a,"Replay disconnect failed");
        for (const auto completion : {SQL_DRIVER_COMPLETE,SQL_DRIVER_COMPLETE_REQUIRED}) {
            auto alias = L"DRIVER="+braces(driver)+L";DBQ="+braces((root/L"a").wstring())+L";APP=connection-test;";
            ok(SQLDriverConnectW(a,nullptr,alias.data(),SQL_NTS,nullptr,0,nullptr,completion),
                SQL_HANDLE_DBC,a,"Complete DBQ/APP connection failed");
            ok(SQLDisconnect(a),SQL_HANDLE_DBC,a,"DBQ disconnect failed");
        }
        auto unknown = completed + L"PWD=not-a-real-secret;";
        require(SQLDriverConnectW(a,nullptr,unknown.data(),SQL_NTS,nullptr,0,nullptr,SQL_DRIVER_NOPROMPT) == SQL_ERROR,
            "Unknown credential option silently accepted");
        require(diag(SQL_HANDLE_DBC,a).find(L"not-a-real-secret") == std::wstring::npos, "Diagnostic leaked input");
        for (int i=0; i<10; ++i) {
            ok(connect(a,driver,root / L"a"),SQL_HANDLE_DBC,a,"Reconnect failed");
            ok(SQLDisconnect(a),SQL_HANDLE_DBC,a,"Repeated disconnect failed");
        }
        ok(SQLDisconnect(b),SQL_HANDLE_DBC,b,"Disconnect B failed");
        ok(SQLFreeHandle(SQL_HANDLE_DBC,a),SQL_HANDLE_DBC,a,"Free A failed"); a = nullptr;
        ok(SQLFreeHandle(SQL_HANDLE_DBC,b),SQL_HANDLE_DBC,b,"Free B failed"); b = nullptr;
        ok(SQLFreeHandle(SQL_HANDLE_ENV,env),SQL_HANDLE_ENV,env,"Free ENV failed"); env = nullptr;
        registry.verify_cleanup();
        fs::remove_all(root); // exclusively created test directory only
        std::cout << "PASS: Windows x64 ODBC Driver Manager loaded development DLL through process-local registry view; two connections; read-only attributes; truthful capabilities; statement handles; diagnostics; invalid root; reconnect lifecycle; no installed driver or DSN\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "FAIL: " << e.what() << '\n';
        if (stmt) SQLFreeHandle(SQL_HANDLE_STMT,stmt);
        for (auto dbc : {a,b}) if (dbc) { SQLDisconnect(dbc); SQLFreeHandle(SQL_HANDLE_DBC,dbc); }
        if (env) SQLFreeHandle(SQL_HANDLE_ENV,env);
        std::wcerr << L"Fixture retained: " << root.wstring() << L'\n';
        return 1;
    }
}
