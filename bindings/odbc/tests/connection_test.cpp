// @dottalk.file v1
// subsystem: bindings
// layer: test
// owns: Driver Manager connection lifecycle proof (Windows DM; unixODBC since AIF-203 L3)
// project: project.x64base.odbc
// lane: AIF-177
// owner: member.derald
// status: experimental
// @dottalk.contract X64BASE_ODBC_SPIKE_CONTRACT_V1
// Before windows.h, whose macros clash with a constant in cnx.hpp.
#include "cnx/cnx.hpp"
#include "xindex/attach.hpp"
#include "xindex/index_manager.hpp"
#if defined(_WIN32)
#include <windows.h>
#endif
#include "fixture.hpp"
#include "xbase_locks.hpp"
#include <sql.h>
#include <sqlext.h>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <cstdint>
#include <iostream>
#include <stdexcept>
#include <cstdlib>
#include <string>
#include <vector>

namespace fs = std::filesystem;
void require(bool condition, const char* message) { if (!condition) throw std::runtime_error(message); }
// AIF-203 L3: one test for both Driver Managers. Wide text is the platform's
// 2-byte SQLWCHAR: wchar_t on Windows, char16_t-sized unsigned short in
// unixODBC. W("...") spells a literal of that width, Q() hands it to the API,
// S() reads an API buffer back, and out() prints it.
#if defined(_WIN32)
using wch = wchar_t;
#define W(s) L##s
#else
using wch = char16_t;
#define W(s) u##s
#endif
using wstr = std::basic_string<wch>;
static_assert(sizeof(SQLWCHAR) == sizeof(wch), "the test assumes a 2-byte SQLWCHAR");
SQLWCHAR* Q(const wch* s) { return reinterpret_cast<SQLWCHAR*>(const_cast<wch*>(s)); }
wstr S(const SQLWCHAR* p) { return wstr(reinterpret_cast<const wch*>(p)); }
std::size_t wlen(const wch* p) { return std::char_traits<wch>::length(p); }
wstr ptext(const fs::path& p) {
#if defined(_WIN32)
    return p.wstring();
#else
    return p.u16string();
#endif
}
std::string out(const wstr& w) {   // UTF-16 to UTF-8, for messages only
    std::string r;
    for (std::size_t i = 0; i < w.size(); ++i) {
        std::uint32_t c = static_cast<std::uint16_t>(w[i]);
        if (c >= 0xD800 && c < 0xDC00 && i + 1 < w.size()) c = 0x10000 + ((c - 0xD800) << 10) + (static_cast<std::uint16_t>(w[++i]) - 0xDC00);
        if (c < 0x80) r += char(c);
        else if (c < 0x800) { r += char(0xC0 | (c >> 6)); r += char(0x80 | (c & 0x3F)); }
        else if (c < 0x10000) { r += char(0xE0 | (c >> 12)); r += char(0x80 | ((c >> 6) & 0x3F)); r += char(0x80 | (c & 0x3F)); }
        else { r += char(0xF0 | (c >> 18)); r += char(0x80 | ((c >> 12) & 0x3F)); r += char(0x80 | ((c >> 6) & 0x3F)); r += char(0x80 | (c & 0x3F)); }
    }
    return r;
}
std::string out(const SQLWCHAR* p) { return out(S(p)); }
// A read-only fixture file, so the driver must never need to write it.
void set_readonly(const fs::path& p, bool on) {
#if defined(_WIN32)
    require(SetFileAttributesW(p.c_str(), on ? FILE_ATTRIBUTE_READONLY : FILE_ATTRIBUTE_NORMAL) != 0, "Fixture attribute change");
#else
    std::error_code ec;
    fs::permissions(p, on ? fs::perms::owner_read | fs::perms::group_read | fs::perms::others_read
                          : fs::perms::owner_read | fs::perms::owner_write | fs::perms::group_read | fs::perms::others_read,
                    fs::perm_options::replace, ec);
    require(!ec, "Fixture attribute change");
#endif
}
#if defined(_WIN32)
// Driver Manager requires a registered driver name on Windows. Redirect its
// HKLM/HKCU view in this process only to a fresh volatile scratch key; never
// install a machine/user ODBC driver or change existing ODBC configuration.
class RegistrySandbox {
    HKEY root_{};
    wstr path_;
    bool machine_{false}, user_{false};
public:
    RegistrySandbox(const wstr& driver, const wstr& suffix) {
        path_ = W("Software\\x64base\\ODBCConnectionTests\\") + suffix;
        DWORD disposition{};
        require(RegCreateKeyExW(HKEY_CURRENT_USER, path_.c_str(), 0, nullptr, REG_OPTION_VOLATILE,
            KEY_ALL_ACCESS, nullptr, &root_, &disposition) == ERROR_SUCCESS, "Scratch registry creation failed");
        if (disposition != REG_CREATED_NEW_KEY) { RegCloseKey(root_); root_=nullptr; throw std::runtime_error("Registry scratch collision"); }
        try {
            HKEY entry{};
            require(RegCreateKeyExW(root_, W("SOFTWARE\\ODBC\\ODBCINST.INI\\x64base-connection-test"), 0,
                nullptr, REG_OPTION_VOLATILE, KEY_ALL_ACCESS, nullptr, &entry, nullptr) == ERROR_SUCCESS,
                "Sandbox driver key failed");
            const auto result = RegSetValueExW(entry, W("Driver"), 0, REG_SZ,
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
using DriverSandbox = RegistrySandbox;
#else
// unixODBC reads driver registrations from $ODBCSYSINI/$ODBCINSTINI and data
// sources from $ODBCINI. Point all three at a fresh directory inside the
// test's own root, so nothing in /etc or the user's home is read or changed.
class IniSandbox {
    fs::path dir_;
    bool done_{false};
public:
    IniSandbox(const fs::path& root, const std::string& driver) : dir_(root / "odbcini") {
        require(fs::create_directory(dir_), "Scratch ini directory creation failed");
        { std::ofstream f(dir_ / "odbcinst.ini"); f << "[x64base-connection-test]\nDriver=" << driver << "\n"; require(bool(f), "Scratch odbcinst.ini"); }
        { std::ofstream f(dir_ / "odbc.ini"); require(bool(f), "Scratch odbc.ini"); }
        require(setenv("ODBCSYSINI", dir_.c_str(), 1) == 0, "ODBCSYSINI");
        require(setenv("ODBCINSTINI", "odbcinst.ini", 1) == 0, "ODBCINSTINI");
        require(setenv("ODBCINI", (dir_ / "odbc.ini").c_str(), 1) == 0, "ODBCINI");
    }
    void verify_cleanup() {
        if (done_) return;
        done_ = true;
        unsetenv("ODBCSYSINI"); unsetenv("ODBCINSTINI"); unsetenv("ODBCINI");
        fs::remove_all(dir_);
        require(!fs::exists(dir_), "Scratch ini directory was not removed");
    }
    ~IniSandbox() { try { verify_cleanup(); } catch (...) {} }
};
using DriverSandbox = IniSandbox;
#endif
wstr diag(SQLSMALLINT type, SQLHANDLE handle) {
    SQLWCHAR state[6]{}, message[512]{}; SQLINTEGER native{}; SQLSMALLINT n{};
    const auto dr = SQLGetDiagRecW(type, handle, 1, state, &native, message, 512, &n); if (!SQL_SUCCEEDED(dr)) { std::cerr << "diag rc=" << dr << " state=" << out(state) << " text=" << out(message) << "\n"; return W("no diagnostic"); }
    return S(state) + W(": ") + S(message);
}
void ok(SQLRETURN rc, SQLSMALLINT type, SQLHANDLE handle, const char* message) {
    if (!SQL_SUCCEEDED(rc)) { std::cerr << out(diag(type, handle)) << '\n'; throw std::runtime_error(message); }
}
wstr braces(const wstr& s) {
    wstr out = W("{"); for (auto c : s) { out += c; if (c == W('}')) out += c; } return out + W("}");
}
SQLRETURN connect(SQLHDBC dbc, const wstr& driver, const fs::path& root,
                  SQLWCHAR* output = nullptr, SQLSMALLINT capacity = 0, SQLSMALLINT* n = nullptr) {
    auto input = W("DRIVER=") + braces(driver) + W(";DATABASE=") + braces(ptext(root)) + W(";");
    return SQLDriverConnectW(dbc, nullptr, Q(input.data()), SQL_NTS, output, capacity, n, SQL_DRIVER_NOPROMPT);
}
// DQ-0243: C text by the code page its TABLE names, over the Driver Manager:
// read, stored, and found again by the value read (how Access and .NET's
// command builder write a row back).
void text_fixture(const fs::path& dbf, unsigned char header_page, const std::string& name, const char* override_page = nullptr) {
    std::string error;
    if (!xbase::dbf_create::create_dbf(dbf.string(),{{"ID",'N',4,0},{"NAME",'C',24,0}},xbase::dbf_create::Flavor::X64,error)) throw std::runtime_error(error);
    { xbase::DbArea area; area.open(dbf.string());
      require(area.appendBlank() && area.set(1,"1") && area.set(2,name) && area.writeCurrent(),"Text fixture row"); }
    patch_byte(dbf,29,header_page);
    if (override_page) std::ofstream(fs::path(dbf).replace_extension(".cpg"),std::ios::binary) << override_page;
}
wstr one_text(SQLHSTMT stmt, const wstr& sql) {
    ok(SQLExecDirectW(stmt,Q(sql.c_str()),SQL_NTS),SQL_HANDLE_STMT,stmt,"Text SELECT");
    ok(SQLFetch(stmt),SQL_HANDLE_STMT,stmt,"Text fetch");
    SQLWCHAR text[64]{}; SQLLEN len{};
    ok(SQLGetData(stmt,1,SQL_C_WCHAR,text,sizeof(text),&len),SQL_HANDLE_STMT,stmt,"Text data");
    ok(SQLCloseCursor(stmt),SQL_HANDLE_STMT,stmt,"Close text cursor");
    wstr s=S(text); while (!s.empty() && s.back()==' ') s.pop_back();
    return s;
}
SQLRETURN with_text(SQLHSTMT stmt, const wstr& sql, std::vector<wstr> values, SQLLEN& rows) {
    std::vector<SQLLEN> lens;
    for (const auto& v : values) lens.push_back(static_cast<SQLLEN>(v.size()*sizeof(wch)));
    for (std::size_t i=0;i<values.size();++i)
        ok(SQLBindParameter(stmt,static_cast<SQLUSMALLINT>(i+1),SQL_PARAM_INPUT,SQL_C_WCHAR,SQL_WVARCHAR,24,0,values[i].data(),lens[i],&lens[i]),
           SQL_HANDLE_STMT,stmt,"Bind text");
    const auto rc=SQLExecDirectW(stmt,Q(sql.c_str()),SQL_NTS);
    rows=-1;
    if (SQL_SUCCEEDED(rc)) SQLRowCount(stmt,&rows);
    else std::cerr << out(sql) << ": " << out(diag(SQL_HANDLE_STMT,stmt)) << '\n';
    SQLFreeStmt(stmt,SQL_RESET_PARAMS);
    return rc;
}
std::string stored_name(const fs::path& dbf) {
    xbase::DbArea area; area.open(dbf.string(),xbase::DbArea::OpenMode::ReadOnly);
    require(area.gotoRec(1) && area.readCurrent(),"Stored row");
    auto s=area.get(2); while (!s.empty() && s.back()==' ') s.pop_back();
    return s;
}
void code_pages(SQLHENV env, const wstr& driver, const fs::path& dir) {
    SQLHDBC dbc{};   // its own: an earlier case left its connection read-only
    ok(SQLAllocHandle(SQL_HANDLE_DBC,env,&dbc),SQL_HANDLE_ENV,env,"Connection for code pages");
    fs::create_directories(dir);
    const wstr antonio=W("Ant\u00F4nio"), guarana=W("Guaran\u00E1"), lodz=W("\u0141\u00F3d\u017A");
    text_fixture(dir/"win.dbf",0x03,"Ant\xF4nio");
    text_fixture(dir/"utf.dbf",0x03,"Ant\xC3\xB4nio");            // stamped 1252, holds UTF-8 (Chinook)
    text_fixture(dir/"dos.dbf",0x02,"Ant\x93nio");
    text_fixture(dir/"blank.dbf",0x00,"Ant\xF4nio");
    text_fixture(dir/"forced.dbf",0x03,"\xA3\xF3" "d\x9F","1250");  // mislabelled, corrected by a .cpg
    text_fixture(dir/"wide.dbf",0x03,"Ant\xC3\xB4nio","UTF-8");
    auto cs=W("DRIVER=")+braces(driver)+W(";DATABASE=")+braces(ptext(dir))+W(";ACCESS=READWRITE;");
    ok(SQLDriverConnectW(dbc,nullptr,Q(cs.data()),SQL_NTS,nullptr,0,nullptr,SQL_DRIVER_NOPROMPT),SQL_HANDLE_DBC,dbc,"Connect code pages");
    SQLHSTMT stmt{};
    ok(SQLAllocHandle(SQL_HANDLE_STMT,dbc,&stmt),SQL_HANDLE_DBC,dbc,"Statement");
    SQLLEN rows{};
    for (const auto* t : {W("win"),W("utf"),W("dos"),W("blank"),W("wide")}) {
        const wstr table=t;
        require(one_text(stmt,W("SELECT NAME FROM ")+table)==antonio,("Read "+out(table)).c_str());
        require(one_text(stmt,W("SELECT UPPER(NAME) FROM ")+table).size()==antonio.size(),("Expression read "+out(table)).c_str());
        // Found again by the value read, for = and for <>.
        ok(with_text(stmt,W("SELECT ID FROM ")+table+W(" WHERE NAME = ?"),{antonio},rows),SQL_HANDLE_STMT,stmt,"Find by text");
        ok(SQLFetch(stmt),SQL_HANDLE_STMT,stmt,"Find by text: no row"); SQLCloseCursor(stmt);
        ok(with_text(stmt,W("SELECT ID FROM ")+table+W(" WHERE ID = 1 AND NAME <> ?"),{antonio},rows),SQL_HANDLE_STMT,stmt,"Exclude by text");
        require(SQLFetch(stmt)==SQL_NO_DATA,"<> matched the same text"); SQLCloseCursor(stmt);
        // Written back the way Access does it, then read.
        ok(with_text(stmt,W("UPDATE ")+table+W(" SET NAME = ? WHERE ID = 1 AND NAME = ?"),{guarana,antonio},rows),SQL_HANDLE_STMT,stmt,"Write back");
        require(rows==1,("Write back found no row in "+out(table)).c_str());
        require(one_text(stmt,W("SELECT NAME FROM ")+table)==guarana,("Read back "+out(table)).c_str());
    }
    require(one_text(stmt,W("SELECT NAME FROM forced"))==lodz,"Override read");
    ok(with_text(stmt,W("UPDATE forced SET NAME = ? WHERE NAME = ?"),{lodz+lodz,lodz},rows),SQL_HANDLE_STMT,stmt,"Override write");
    require(rows==1 && one_text(stmt,W("SELECT NAME FROM forced"))==lodz+lodz,"Override read back");
    // The bytes on disk are the table's own page, not the machine's.
    require(stored_name(dir/"win.dbf")=="Guaran\xE1","1252 bytes stored");
    require(stored_name(dir/"dos.dbf")=="Guaran\xA0","850 bytes stored");
    require(stored_name(dir/"wide.dbf")=="Guaran\xC3\xA1","UTF-8 bytes stored under a UTF-8 override");
    require(stored_name(dir/"forced.dbf")=="\xA3\xF3" "d\x9F\xA3\xF3" "d\x9F","1250 bytes stored");
    // A character the page has no byte for is refused, and nothing is stored.
    require(with_text(stmt,W("UPDATE dos SET NAME = ? WHERE ID = 1"),{lodz},rows)==SQL_ERROR,"850 stored a letter it does not have");
    require(stored_name(dir/"dos.dbf")=="Guaran\xA0","Refused value changed the row");
    ok(SQLFreeHandle(SQL_HANDLE_STMT,stmt),SQL_HANDLE_STMT,stmt,"Free statement");
    ok(SQLDisconnect(dbc),SQL_HANDLE_DBC,dbc,"Disconnect code pages");
    ok(SQLFreeHandle(SQL_HANDLE_DBC,dbc),SQL_HANDLE_DBC,dbc,"Free code pages connection");
}
// DQ-0235 step 5: exact numbers across the Driver Manager. SQL_C_NUMERIC in
// and out, 38 digits, and money sums and comparisons with no floating error.
SQL_NUMERIC_STRUCT numeric(unsigned long long hi, unsigned long long lo, int scale, bool negative=false) {
    SQL_NUMERIC_STRUCT n{};
    n.precision=38; n.scale=static_cast<SQLSCHAR>(scale); n.sign=negative ? 0 : 1;
    for (int i=0;i<8;++i) { n.val[i]=static_cast<SQLCHAR>(lo>>(8*i)); n.val[8+i]=static_cast<SQLCHAR>(hi>>(8*i)); }
    return n;
}
bool same_number(const SQL_NUMERIC_STRUCT& got, const SQL_NUMERIC_STRUCT& want) {
    return got.scale==want.scale && got.sign==want.sign && std::equal(got.val,got.val+16,want.val);
}
std::string text_of(SQLHSTMT stmt, const wstr& sql) {
    ok(SQLExecDirectW(stmt,Q(sql.c_str()),SQL_NTS),SQL_HANDLE_STMT,stmt,out(sql).c_str());
    ok(SQLFetch(stmt),SQL_HANDLE_STMT,stmt,"Number row");
    char text[64]{}; SQLLEN len{};
    ok(SQLGetData(stmt,1,SQL_C_CHAR,text,sizeof(text),&len),SQL_HANDLE_STMT,stmt,"Number text");
    ok(SQLCloseCursor(stmt),SQL_HANDLE_STMT,stmt,"Close number");
    return len==SQL_NULL_DATA ? "NULL" : text;
}
SQL_NUMERIC_STRUCT number_of(SQLHSTMT stmt, const wstr& sql) {
    ok(SQLExecDirectW(stmt,Q(sql.c_str()),SQL_NTS),SQL_HANDLE_STMT,stmt,out(sql).c_str());
    ok(SQLFetch(stmt),SQL_HANDLE_STMT,stmt,"Number row");
    SQL_NUMERIC_STRUCT n{}; SQLLEN len{};
    ok(SQLGetData(stmt,1,SQL_C_NUMERIC,&n,sizeof(n),&len),SQL_HANDLE_STMT,stmt,"Number structure");
    require(len==SQLLEN(sizeof(n)),"SQL_C_NUMERIC length");
    require(SQLGetData(stmt,1,SQL_C_NUMERIC,&n,sizeof(n),&len)==SQL_NO_DATA,"SQL_C_NUMERIC given twice");
    ok(SQLCloseCursor(stmt),SQL_HANDLE_STMT,stmt,"Close number");
    return n;
}
void exact_numbers(SQLHENV env, const wstr& driver, const fs::path& dir) {
    SQLHDBC dbc{};
    ok(SQLAllocHandle(SQL_HANDLE_DBC,env,&dbc),SQL_HANDLE_ENV,env,"Connection for numbers");
    fs::create_directories(dir);
    std::string error;
    const auto dbf=dir/"money.dbf";
    if (!xbase::dbf_create::create_dbf(dbf.string(),{{"ID",'N',4,0},{"PRICE",'N',12,3},{"CASH",'Y',8,4},{"RATIO",'B',8,0},{"NAME",'C',12,0},{"DAY",'D',8,0}},
        xbase::dbf_create::Flavor::X64,error)) throw std::runtime_error(error);
    { xbase::DbArea area; area.open(dbf.string());
      const char* rows[][6]={{"1","0.100","1.25","0.5","12.50","20240115"},{"2","0.200","-3","2","word","20240115"},{"3","1.005","0","0.1","","20240115"}};
      for (const auto& r : rows) {
          require(area.appendBlank(),"Money row");
          for (int i=0;i<6;++i) require(area.set(i+1,r[i]),"Money value");
          require(area.writeCurrent(),"Money write");
      } }
    auto cs=W("DRIVER=")+braces(driver)+W(";DATABASE=")+braces(ptext(dir))+W(";ACCESS=READWRITE;");
    ok(SQLDriverConnectW(dbc,nullptr,Q(cs.data()),SQL_NTS,nullptr,0,nullptr,SQL_DRIVER_NOPROMPT),SQL_HANDLE_DBC,dbc,"Connect numbers");
    SQLHSTMT stmt{};
    ok(SQLAllocHandle(SQL_HANDLE_STMT,dbc,&stmt),SQL_HANDLE_DBC,dbc,"Statement");
    // The arithmetic itself is the engine's: exact, where it was a double.
    require(text_of(stmt,W("SELECT COUNT(*) FROM money WHERE PRICE * 3 = 0.3"))=="1","0.1 * 3 is 0.3");
    require(text_of(stmt,W("SELECT CAST(PRICE AS DECIMAL(9,2)) FROM money WHERE ID = 3"))=="1.01","1.005 rounds to 1.01");
    require(text_of(stmt,W("SELECT SUM(PRICE) FROM money"))=="1.305","Exact SUM");
    // Read as a structure: the column's decimals, the value's own where it has more.
    require(same_number(number_of(stmt,W("SELECT PRICE FROM money WHERE ID = 3")),numeric(0,1005,3)),"N as a structure");
    require(same_number(number_of(stmt,W("SELECT CASH FROM money WHERE ID = 2")),numeric(0,30000,4,true)),"Y as a structure");
    require(same_number(number_of(stmt,W("SELECT CASH FROM money WHERE ID = 3")),numeric(0,0,4)),"Zero as a structure");
    require(same_number(number_of(stmt,W("SELECT RATIO FROM money WHERE ID = 1")),numeric(0,5,1)),"B as a structure");
    // A B column has no declared decimals; its fractions still compare (AIF-117).
    require(text_of(stmt,W("SELECT COUNT(*) FROM money WHERE RATIO = 0.5"))=="1","B = 0.5");
    require(text_of(stmt,W("SELECT COUNT(*) FROM money WHERE RATIO > 0.1"))=="2","B > 0.1");
    require(text_of(stmt,W("SELECT COUNT(*) FROM money WHERE RATIO * 2 = 1"))=="1","B * 2 = 1");
    require(same_number(number_of(stmt,W("SELECT NAME FROM money WHERE ID = 1")),numeric(0,1250,2)),"Number text as a structure");
    // 38 digits, past any double or 64-bit integer.
    const auto top=numeric(0x4B3B4CA85A86C47AULL,0x098A223FFFFFFFFFULL,0);
    require(same_number(number_of(stmt,W("SELECT ID + 99999999999999999999999999999999999998 FROM money WHERE ID = 1")),top),"38 digits out");
    // Refusals: not a number, a date, no indicator for NULL.
    SQL_NUMERIC_STRUCT n{}; SQLLEN len{};
    const auto refused=[&](const wstr& sql, const wstr& state) {
        ok(SQLExecDirectW(stmt,Q(sql.c_str()),SQL_NTS),SQL_HANDLE_STMT,stmt,"Refusal SELECT");
        ok(SQLFetch(stmt),SQL_HANDLE_STMT,stmt,"Refusal fetch");
        require(SQLGetData(stmt,1,SQL_C_NUMERIC,&n,sizeof(n),&len)==SQL_ERROR && diag(SQL_HANDLE_STMT,stmt).substr(0,5)==state,
                ("SQL_C_NUMERIC refusal: "+out(sql)).c_str());
        SQLCloseCursor(stmt);
    };
    refused(W("SELECT NAME FROM money WHERE ID = 2"),W("22018"));
    refused(W("SELECT DAY FROM money WHERE ID = 1"),W("07006"));
    // The descriptor: a bound column with its own precision and scale.
    SQLHDESC ard{}, apd{};
    ok(SQLGetStmtAttrW(stmt,SQL_ATTR_APP_ROW_DESC,&ard,0,nullptr),SQL_HANDLE_STMT,stmt,"ARD");
    ok(SQLGetStmtAttrW(stmt,SQL_ATTR_APP_PARAM_DESC,&apd,0,nullptr),SQL_HANDLE_STMT,stmt,"APD");
    const auto set=[&](SQLHDESC d, SQLSMALLINT record, SQLSMALLINT field, std::intptr_t value) {
        return SQLSetDescFieldW(d,record,field,reinterpret_cast<SQLPOINTER>(value),0);
    };
    const auto bound=[&](int id, int precision, int scale) {
        ok(SQLBindCol(stmt,1,SQL_C_NUMERIC,&n,sizeof(n),&len),SQL_HANDLE_STMT,stmt,"Bind numeric");
        ok(set(ard,1,SQL_DESC_TYPE,SQL_C_NUMERIC),SQL_HANDLE_DESC,ard,"Descriptor type");
        ok(set(ard,1,SQL_DESC_PRECISION,precision),SQL_HANDLE_DESC,ard,"Descriptor precision");
        ok(set(ard,1,SQL_DESC_SCALE,scale),SQL_HANDLE_DESC,ard,"Descriptor scale");
        ok(set(ard,1,SQL_DESC_DATA_PTR,reinterpret_cast<std::intptr_t>(&n)),SQL_HANDLE_DESC,ard,"Descriptor data");
        const auto sql=W("SELECT PRICE FROM money WHERE ID = ")+wstr(1,static_cast<wch>('0'+id));
        ok(SQLExecDirectW(stmt,Q(sql.c_str()),SQL_NTS),SQL_HANDLE_STMT,stmt,"Bound SELECT");
        const auto rc=SQLFetch(stmt);
        const auto state=rc==SQL_SUCCESS ? W("") : diag(SQL_HANDLE_STMT,stmt).substr(0,5);
        SQLCloseCursor(stmt); SQLFreeStmt(stmt,SQL_UNBIND);
        return state;
    };
    require(bound(3,10,5)==W("") && same_number(n,numeric(0,100500,5)) && n.precision==10,"Wider scale");
    require(bound(3,10,2)==W("01S07") && same_number(n,numeric(0,100,2)),"Narrower scale cuts and says so");
    require(bound(1,10,1)==W("") && same_number(n,numeric(0,1,1)),"Zeros cut without a warning");
    require(bound(3,3,3)==W("22003"),"Precision too small");
    // SQL_ARD_TYPE reads by the descriptor; SQL_C_NUMERIC in SQLGetData does not.
    ok(set(ard,1,SQL_DESC_TYPE,SQL_C_NUMERIC),SQL_HANDLE_DESC,ard,"Descriptor type");
    ok(set(ard,1,SQL_DESC_PRECISION,20),SQL_HANDLE_DESC,ard,"Descriptor precision");
    ok(set(ard,1,SQL_DESC_SCALE,6),SQL_HANDLE_DESC,ard,"Descriptor scale");
    SQLSMALLINT held{};
    ok(SQLGetDescFieldW(ard,1,SQL_DESC_SCALE,&held,0,nullptr),SQL_HANDLE_DESC,ard,"Descriptor scale read"); require(held==6,"Descriptor scale held");
    ok(SQLExecDirectW(stmt,Q(W("SELECT PRICE FROM money WHERE ID = 3")),SQL_NTS),SQL_HANDLE_STMT,stmt,"ARD SELECT");
    ok(SQLFetch(stmt),SQL_HANDLE_STMT,stmt,"ARD fetch");
    ok(SQLGetData(stmt,1,SQL_ARD_TYPE,&n,sizeof(n),&len),SQL_HANDLE_STMT,stmt,"ARD type");
    require(same_number(n,numeric(0,1005000,6)),"SQL_ARD_TYPE scale");
    SQLCloseCursor(stmt); SQLFreeStmt(stmt,SQL_UNBIND);
    require(set(ard,1,SQL_DESC_PRECISION,39)==SQL_ERROR && diag(SQL_HANDLE_DESC,ard).substr(0,5)==W("HY104"),"Precision 39 accepted");
    // Parameters: found, stored, summed, all by exact digits.
    const auto with_number=[&](const wstr& sql, SQL_NUMERIC_STRUCT value, SQLSMALLINT sql_type, int descriptor_scale=-1) {
        SQLLEN size=sizeof(value);
        ok(SQLBindParameter(stmt,1,SQL_PARAM_INPUT,SQL_C_NUMERIC,sql_type,38,static_cast<SQLSMALLINT>(value.scale),&value,sizeof(value),&size),SQL_HANDLE_STMT,stmt,"Bind number");
        if (descriptor_scale>=0) {
            ok(set(apd,1,SQL_DESC_TYPE,SQL_C_NUMERIC),SQL_HANDLE_DESC,apd,"Parameter type");
            ok(set(apd,1,SQL_DESC_PRECISION,38),SQL_HANDLE_DESC,apd,"Parameter precision");
            ok(set(apd,1,SQL_DESC_SCALE,descriptor_scale),SQL_HANDLE_DESC,apd,"Parameter scale");
            ok(set(apd,1,SQL_DESC_DATA_PTR,reinterpret_cast<std::intptr_t>(&value)),SQL_HANDLE_DESC,apd,"Parameter data");
        }
        const auto rc=SQLExecDirectW(stmt,Q(sql.c_str()),SQL_NTS);
        std::string got=SQL_SUCCEEDED(rc) ? "done" : out(diag(SQL_HANDLE_STMT,stmt)).substr(0,5);
        if (SQL_SUCCEEDED(rc) && sql.substr(0,6)==W("SELECT")) {
            char text[64]{}; ok(SQLFetch(stmt),SQL_HANDLE_STMT,stmt,"Parameter row");
            ok(SQLGetData(stmt,1,SQL_C_CHAR,text,sizeof(text),&len),SQL_HANDLE_STMT,stmt,"Parameter answer");
            got=text; SQLCloseCursor(stmt);
        }
        SQLFreeStmt(stmt,SQL_RESET_PARAMS);
        return got;
    };
    require(with_number(W("SELECT COUNT(*) FROM money WHERE PRICE * 3 = ?"),numeric(0,3,1),SQL_DECIMAL)=="1","Exact parameter compare");
    require(with_number(W("SELECT COUNT(*) FROM money WHERE CASH = ?"),numeric(0,30,1,true),SQL_NUMERIC)=="1","Negative parameter");
    require(with_number(W("SELECT COUNT(*) FROM money WHERE PRICE = ?"),numeric(0,1005,0),SQL_DECIMAL,3)=="1","Descriptor scale on a parameter");
    require(with_number(W("SELECT COUNT(*) FROM money WHERE ? - ID = 99999999999999999999999999999999999998"),top,SQL_DECIMAL)=="1","38 digits in");
    require(with_number(W("SELECT ID * ? FROM money WHERE ID = 2"),top,SQL_DECIMAL)=="42000","A 39-digit answer is refused");
    require(with_number(W("SELECT ID FROM money WHERE ID = ?"),numeric(~0ULL,~0ULL,0),SQL_DECIMAL)=="22003","39 digits accepted");
    require(with_number(W("UPDATE money SET PRICE = ? WHERE ID = 1"),numeric(0,12345678901ULL,3),SQL_DECIMAL)=="done","Store a number");
    require(text_of(stmt,W("SELECT PRICE FROM money WHERE ID = 1"))=="12345678.901","Stored digits");
    ok(SQLFreeHandle(SQL_HANDLE_STMT,stmt),SQL_HANDLE_STMT,stmt,"Free statement");
    ok(SQLDisconnect(dbc),SQL_HANDLE_DBC,dbc,"Disconnect numbers");
    ok(SQLFreeHandle(SQL_HANDLE_DBC,dbc),SQL_HANDLE_DBC,dbc,"Free numbers connection");
}
// AIF-117: a logical column alone in WHERE is its value. It used to match every
// row with anything in the field, F included, for SELECT, UPDATE and DELETE.
// A number alone means "not zero"; 0 used to match too.
void logical_alone(SQLHENV env, const wstr& driver, const fs::path& dir) {
    SQLHDBC dbc{};
    ok(SQLAllocHandle(SQL_HANDLE_DBC,env,&dbc),SQL_HANDLE_ENV,env,"Connection for logicals");
    fs::create_directories(dir);
    std::string error;
    const auto dbf=dir/"flags.dbf";
    if (!xbase::dbf_create::create_dbf(dbf.string(),{{"ID",'N',4,0},{"FLAG",'L',1,0},{"QTY",'N',4,0}},
        xbase::dbf_create::Flavor::X64,error)) throw std::runtime_error(error);
    { xbase::DbArea area; area.open(dbf.string());
      const char* rows[][3]={{"1","T","0"},{"2","F","7"},{"3","T","0"},{"4","F","0"},{"5","F","2"}};
      for (const auto& r : rows) {
          require(area.appendBlank(),"Flag row");
          for (int i=0;i<3;++i) require(area.set(i+1,r[i]),"Flag value");
          require(area.writeCurrent(),"Flag write");
      } }
    auto cs=W("DRIVER=")+braces(driver)+W(";DATABASE=")+braces(ptext(dir))+W(";ACCESS=READWRITE;");
    ok(SQLDriverConnectW(dbc,nullptr,Q(cs.data()),SQL_NTS,nullptr,0,nullptr,SQL_DRIVER_NOPROMPT),SQL_HANDLE_DBC,dbc,"Connect logicals");
    SQLHSTMT stmt{};
    ok(SQLAllocHandle(SQL_HANDLE_STMT,dbc,&stmt),SQL_HANDLE_DBC,dbc,"Statement");
    require(text_of(stmt,W("SELECT COUNT(*) FROM flags WHERE FLAG"))=="2","WHERE FLAG");
    require(text_of(stmt,W("SELECT COUNT(*) FROM flags WHERE NOT FLAG"))=="3","WHERE NOT FLAG");
    require(text_of(stmt,W("SELECT COUNT(*) FROM flags WHERE QTY"))=="2","WHERE QTY: not zero");
    require(text_of(stmt,W("SELECT COUNT(*) FROM flags WHERE NOT QTY"))=="3","WHERE NOT QTY: zero");
    const auto changed=[&](const wstr& sql) {
        ok(SQLExecDirectW(stmt,Q(sql.c_str()),SQL_NTS),SQL_HANDLE_STMT,stmt,"Logical write");
        SQLLEN n{};
        ok(SQLRowCount(stmt,&n),SQL_HANDLE_STMT,stmt,"Logical row count");
        SQLFreeStmt(stmt,SQL_CLOSE);
        return n;
    };
    // A number may start with its point (AIF-117); up to 0.3.10 it was read as a column.
    require(text_of(stmt,W("SELECT COUNT(*) FROM flags WHERE QTY > .5"))=="2","WHERE QTY > .5");
    require(text_of(stmt,W("SELECT COUNT(*) FROM flags WHERE QTY > -.5"))=="5","WHERE QTY > -.5");
    require(changed(W("UPDATE flags SET ID = ID + 10 WHERE FLAG"))==2,"UPDATE WHERE FLAG");
    require(text_of(stmt,W("SELECT SUM(ID) FROM flags WHERE ID > 10"))=="24","The true rows changed");
    require(changed(W("DELETE FROM flags WHERE FLAG"))==2,"DELETE WHERE FLAG");
    require(text_of(stmt,W("SELECT SUM(ID) FROM flags"))=="11","The false rows stayed");
    SQLFreeHandle(SQL_HANDLE_STMT,stmt);
    SQLDisconnect(dbc);
    SQLFreeHandle(SQL_HANDLE_DBC,dbc);
}

// DQ-0149 K4: a write that would repeat a UNIQUE key is refused through the
// Driver Manager with SQLSTATE 23000, one statement at a time and at the commit
// of a transaction. The key is declared in the table's own database, as the
// CLI's DDL declares it.
void repeated_key(SQLHENV env, const wstr& driver, const fs::path& dir) {
    const auto dbf=dir/"dbf"; const auto schemas=dir/"schemas";
    fs::create_directories(dbf); fs::create_directories(schemas);
    using Fields=std::vector<xbase::dbf_create::FieldSpec>;
    using Rows=std::vector<std::vector<std::string>>;
    const auto make=[](const fs::path& file, const Fields& fields, const Rows& rows) {
        std::string error;
        if (!xbase::dbf_create::create_dbf(file.string(),fields,xbase::dbf_create::Flavor::X64,error)) throw std::runtime_error(error);
        xbase::DbArea area; area.open(file.string());
        for (const auto& r : rows) {
            require(area.appendBlank(),"Key row");
            for (std::size_t i=0;i<r.size();++i) require(area.set(static_cast<int>(i)+1,r[i]),"Key value");
            require(area.writeCurrent(),"Key write");
        }
    };
    make(schemas/"SYSKEY.dbf",{{"KEY_ID",'N',10,0},{"TABLE_NAME",'C',64,0},{"KEY_NAME",'C',32,0},{"KEY_KIND",'C',8,0},
        {"NULLS",'C',1,0},{"ORIGIN",'C',254,0},{"ACTIVE",'C',1,0},{"VER_AT",'C',20,0},{"BY_MEMBER",'C',48,0}},
        {{"1","LINES","UQ_LINE","UNIQUE","Y","connection_test","T"}});
    make(schemas/"SYSKEYFLD.dbf",{{"KFLD_ID",'N',10,0},{"TABLE_NAME",'C',64,0},{"KEY_NAME",'C',32,0},{"KEY_SEQ",'N',2,0},
        {"FIELD_NAME",'C',32,0},{"ACTIVE",'C',1,0},{"VER_AT",'C',20,0},{"BY_MEMBER",'C',48,0}},
        {{"1","LINES","UQ_LINE","1","PO","T"},{"2","LINES","UQ_LINE","2","LINE","T"}});
    make(dbf/"LINES.dbf",{{"ID",'N',4,0},{"PO",'N',4,0,"",true},{"LINE",'N',4,0,"",true}},{{"1","100","1"},{"2","100","2"}});

    SQLHDBC dbc{};
    ok(SQLAllocHandle(SQL_HANDLE_DBC,env,&dbc),SQL_HANDLE_ENV,env,"Connection for keys");
    auto cs=W("DRIVER=")+braces(driver)+W(";DATABASE=")+braces(ptext(dbf))+W(";ACCESS=READWRITE;");
    ok(SQLDriverConnectW(dbc,nullptr,Q(cs.data()),SQL_NTS,nullptr,0,nullptr,SQL_DRIVER_NOPROMPT),SQL_HANDLE_DBC,dbc,"Connect keys");
    SQLHSTMT stmt{};
    ok(SQLAllocHandle(SQL_HANDLE_STMT,dbc,&stmt),SQL_HANDLE_DBC,dbc,"Statement");
    const auto state_of=[](SQLSMALLINT type, SQLHANDLE handle) {
        SQLWCHAR state[6]{}, text[512]{}; SQLINTEGER native{}; SQLSMALLINT n{};
        SQLGetDiagRecW(type,handle,1,state,&native,text,512,&n);
        return out(state);
    };
    const auto run=[&](const wstr& sql) {
        const auto rc=SQLExecDirectW(stmt,Q(sql.c_str()),SQL_NTS);
        const std::string state=SQL_SUCCEEDED(rc) ? std::string("00000") : state_of(SQL_HANDLE_STMT,stmt);
        SQLFreeStmt(stmt,SQL_CLOSE);
        return state;
    };
    const auto count=[&]{ return text_of(stmt,W("SELECT COUNT(*) FROM LINES")); };
    // SQLStatistics lists the key: one row per field, in key order.
    { wstr table=W("LINES");
      ok(SQLStatisticsW(stmt,nullptr,0,nullptr,0,Q(table.data()),SQL_NTS,SQL_INDEX_ALL,SQL_QUICK),SQL_HANDLE_STMT,stmt,"SQLStatistics");
      const auto cell=[&](SQLUSMALLINT column) {
          SQLWCHAR buffer[128]{}; SQLLEN n{};
          ok(SQLGetData(stmt,column,SQL_C_WCHAR,buffer,sizeof(buffer),&n),SQL_HANDLE_STMT,stmt,"Index cell");
          return n==SQL_NULL_DATA ? std::string("NULL") : out(buffer);
      };
      std::string rows;
      while (SQLFetch(stmt)==SQL_SUCCESS) { rows+=cell(4)+" "; rows+=cell(6)+" "; rows+=cell(8)+" "; rows+=cell(9)+";"; }
      require(rows=="0 UQ_LINE 1 PO;0 UQ_LINE 2 LINE;",("The UNIQUE key as an index: "+rows).c_str());
      SQLFreeStmt(stmt,SQL_CLOSE); }
    require(run(W("INSERT INTO LINES (ID, PO, LINE) VALUES (3, 100, 2)"))=="23000","INSERT of a held key");
    require(run(W("UPDATE LINES SET LINE = 1 WHERE ID = 2"))=="23000","UPDATE onto a held key");
    require(count()=="2","A refused write left rows behind");
    require(run(W("INSERT INTO LINES (ID, PO, LINE) VALUES (3, 100, 3)"))=="00000","INSERT of a free key");
    require(run(W("INSERT INTO LINES (ID, PO, LINE) VALUES (4, 100, NULL), (5, 100, NULL)"))=="00000","NULL parts repeat freely");
    ok(SQLSetConnectAttrW(dbc,SQL_ATTR_AUTOCOMMIT,reinterpret_cast<SQLPOINTER>(static_cast<std::uintptr_t>(SQL_AUTOCOMMIT_OFF)),0),SQL_HANDLE_DBC,dbc,"Manual commit");
    require(run(W("INSERT INTO LINES (ID, PO, LINE) VALUES (6, 100, 6)"))=="00000","First row of the transaction");
    require(run(W("INSERT INTO LINES (ID, PO, LINE) VALUES (7, 100, 1)"))=="00000","A held key is staged; the commit checks it");
    require(SQLEndTran(SQL_HANDLE_DBC,dbc,SQL_COMMIT)==SQL_ERROR,"COMMIT of a held key");
    require(state_of(SQL_HANDLE_DBC,dbc)=="23000","COMMIT of a held key: SQLSTATE");
    require(count()=="5","The whole transaction was rolled back");
    require(run(W("INSERT INTO LINES (ID, PO, LINE) VALUES (6, 100, 6)"))=="00000","The next transaction starts clean");
    ok(SQLEndTran(SQL_HANDLE_DBC,dbc,SQL_COMMIT),SQL_HANDLE_DBC,dbc,"COMMIT of a free key");
    require(count()=="6","Rows after the second transaction");
    SQLFreeHandle(SQL_HANDLE_STMT,stmt);
    SQLDisconnect(dbc);
    // DBeaver adds ReadOnly to a connection marked read-only. It takes write
    // access away, whatever ACCESS says, and never grants it.
    const auto base=W("DRIVER=")+braces(driver)+W(";DATABASE=")+braces(ptext(dbf));
    const auto writes=[&](const wstr& options) {
        auto text=base+options;
        if (!SQL_SUCCEEDED(SQLDriverConnectW(dbc,nullptr,Q(text.data()),SQL_NTS,nullptr,0,nullptr,SQL_DRIVER_NOPROMPT)))
            return state_of(SQL_HANDLE_DBC,dbc);
        ok(SQLAllocHandle(SQL_HANDLE_STMT,dbc,&stmt),SQL_HANDLE_DBC,dbc,"Statement");
        const auto state=run(W("UPDATE LINES SET LINE = 3 WHERE ID = 3"));
        SQLFreeHandle(SQL_HANDLE_STMT,stmt);
        SQLINTEGER n{};
        ok(SQLGetConnectAttrW(dbc,SQL_ATTR_ACCESS_MODE,nullptr,0,&n),SQL_HANDLE_DBC,dbc,"Attribute length without a buffer");
        require(n==sizeof(SQLUINTEGER),"Attribute length");
        SQLDisconnect(dbc);
        return state;
    };
    ok(SQLSetConnectAttrW(dbc,SQL_ATTR_AUTOCOMMIT,reinterpret_cast<SQLPOINTER>(static_cast<std::uintptr_t>(SQL_AUTOCOMMIT_ON)),0),SQL_HANDLE_DBC,dbc,"Autocommit again");
    require(writes(W(";ReadOnly=true;ACCESS=READWRITE;"))=="25006","ReadOnly=true over ACCESS=READWRITE");
    require(writes(W(";ACCESS=READWRITE;ReadOnly=1;"))=="25006","ReadOnly=1 after ACCESS=READWRITE");
    require(writes(W(";ReadOnly=0;"))=="25006","ReadOnly=0 grants nothing");
    require(writes(W(";ReadOnly=false;ACCESS=READWRITE;"))=="00000","ReadOnly=false with ACCESS=READWRITE");
    require(writes(W(";ReadOnly=maybe;"))=="HY000","An unknown ReadOnly value is refused");
    SQLFreeHandle(SQL_HANDLE_DBC,dbc);
}

// A program that ends while a connection is open (it returned from main, or
// failed, without SQLDisconnect) must end cleanly: a saved change stays, in
// the table and in its index, an open transaction is undone, and the next
// program can write the same row. Each case runs in a child process, which is
// this test started again with --exit-child.
// Up to 0.3.16 the driver closed the connection from a static destructor, after
// the engine's own lock and hook tables were gone: access violation at exit.
int exit_child(const wstr& mode, const fs::path& driver, const fs::path& dir) {
    try {
#if defined(_WIN32)
        DriverSandbox registry(driver.wstring(), dir.parent_path().filename().wstring() + W("-exit-") + mode);
#else
        DriverSandbox registry(dir, driver.string());
#endif
        SQLHENV env{}; SQLHDBC dbc{}; SQLHSTMT stmt{};
        ok(SQLAllocHandle(SQL_HANDLE_ENV,SQL_NULL_HANDLE,&env),SQL_HANDLE_ENV,env,"Child ENV");
        ok(SQLSetEnvAttr(env,SQL_ATTR_ODBC_VERSION,reinterpret_cast<SQLPOINTER>(SQL_OV_ODBC3),0),SQL_HANDLE_ENV,env,"Child version");
        ok(SQLAllocHandle(SQL_HANDLE_DBC,env,&dbc),SQL_HANDLE_ENV,env,"Child DBC");
        auto cs=W("DRIVER={x64base-connection-test};DATABASE=")+braces(ptext(dir))+W(";ACCESS=READWRITE;");
        ok(SQLDriverConnectW(dbc,nullptr,Q(cs.data()),SQL_NTS,nullptr,0,nullptr,SQL_DRIVER_NOPROMPT),SQL_HANDLE_DBC,dbc,"Child connect");
        if (mode==W("transaction"))
            ok(SQLSetConnectAttrW(dbc,SQL_ATTR_AUTOCOMMIT,reinterpret_cast<SQLPOINTER>(static_cast<std::uintptr_t>(SQL_AUTOCOMMIT_OFF)),0),
               SQL_HANDLE_DBC,dbc,"Child manual commit");
        ok(SQLAllocHandle(SQL_HANDLE_STMT,dbc,&stmt),SQL_HANDLE_DBC,dbc,"Child statement");
        const wstr sql=mode==W("read") ? W("SELECT ID, NOTES FROM notes")
            : mode==W("indexed") ? W("INSERT INTO rows (ID, LABEL) VALUES (103, 'child')") : W("UPDATE rows SET LABEL = 'child' WHERE ID = 100");
        ok(SQLExecDirectW(stmt,Q(sql.c_str()),SQL_NTS),SQL_HANDLE_STMT,stmt,"Child statement run");
        if (mode==W("read")) ok(SQLFetch(stmt),SQL_HANDLE_STMT,stmt,"Child fetch");
        registry.verify_cleanup();
        return 0;   // on purpose: cursor, transaction and connection stay open
    } catch (const std::exception& e) { std::cerr << "FAIL (child): " << e.what() << '\n'; return 1; }
}
// Mode "indexed": rows.dbf gets a CNX with one tag. index_state() returns the
// entries the file holds, and -1 while it is marked for a rebuild.
long long index_state(const fs::path& cnx, bool create=false) {
    cnxfile::CNXHandle* h=nullptr;
    require(cnxfile::open(cnx.string(),h) && h,"CNX open");
    if (create) require(cnxfile::add_tag(h,"ID") && cnxfile::set_dirty(h,true),"CNX tag");
    std::vector<cnxfile::TagInfo> tags; cnxfile::CNXHeader header{};
    const bool read=cnxfile::read_tagdir(h,tags) && cnxfile::read_header(h,header);
    cnxfile::close(h);
    require(read && tags.size()==1,"CNX read");
    return (header.flags & cnxfile::CNX_HDRF_DIRTY) ? -1 : static_cast<long long>(tags[0].stats_rec);
}
void index_fixture(const fs::path& dir) {
    index_state(dir/"rows.cnx",true);
    xbase::DbArea area; area.open((dir/"rows.dbf").string());
    require(xindex::ensure_manager(area).openCnx((dir/"rows.cnx").string(),{}),"CNX build");
    xindex::detach_manager(area);
    require(index_state(dir/"rows.cnx")==3,"CNX fixture is not complete");
}
void exit_while_connected(SQLHENV env, const wstr& driver, const fs::path& program,
                          const fs::path& driver_file, const fs::path& root) {
    for (const auto* m : {W("read"),W("saved"),W("indexed"),W("transaction")}) {
        const wstr mode=m;
        const auto dir=root/(W("exit-")+mode);
        fs::create_directories(dir);
        sql_fixture(dir,100); memo_fixture(dir,"notes","text");
        if (mode==W("indexed")) index_fixture(dir);
#if defined(_WIN32)
        const auto command=L"\"\""+program.wstring()+L"\" --exit-child "+mode+L" \""+driver_file.wstring()+L"\" \""+dir.wstring()+L"\"\"";
        const int rc=_wsystem(command.c_str());
#else
        const auto command="\""+program.string()+"\" --exit-child "+out(mode)+" \""+driver_file.string()+"\" \""+dir.string()+"\"";
        const int rc=std::system(command.c_str());
#endif
        require(rc==0,("A program that ends while connected ("+out(mode)+") ended with code "+std::to_string(rc)).c_str());
        if (mode==W("indexed")) require(index_state(dir/"rows.cnx")==4,"The saved row is missing from the index after a child");
        SQLHDBC dbc{}; SQLHSTMT stmt{};
        ok(SQLAllocHandle(SQL_HANDLE_DBC,env,&dbc),SQL_HANDLE_ENV,env,"DBC after a child");
        auto cs=W("DRIVER=")+braces(driver)+W(";DATABASE=")+braces(ptext(dir))+W(";ACCESS=READWRITE;");
        ok(SQLDriverConnectW(dbc,nullptr,Q(cs.data()),SQL_NTS,nullptr,0,nullptr,SQL_DRIVER_NOPROMPT),SQL_HANDLE_DBC,dbc,"Connect after a child");
        ok(SQLAllocHandle(SQL_HANDLE_STMT,dbc,&stmt),SQL_HANDLE_DBC,dbc,"Statement after a child");
        const auto label=one_text(stmt,W("SELECT LABEL FROM rows WHERE ID = 100"));
        require(label==(mode==W("saved") ? W("child") : W("abcdef")),("Row after a child ("+out(mode)+"): "+out(label)).c_str());
        ok(SQLExecDirectW(stmt,Q(W("UPDATE rows SET LABEL = 'next' WHERE ID = 100")),SQL_NTS),SQL_HANDLE_STMT,stmt,"Write after a child");
        require(one_text(stmt,W("SELECT LABEL FROM rows WHERE ID = 100"))==W("next"),"Read back after a child");
        SQLFreeHandle(SQL_HANDLE_STMT,stmt);
        ok(SQLDisconnect(dbc),SQL_HANDLE_DBC,dbc,"Disconnect after a child");
        SQLFreeHandle(SQL_HANDLE_DBC,dbc);
        for (const auto& file : fs::directory_iterator(dir))
            require(file.path().filename().string().find(".lock")==std::string::npos,("Lock left behind: "+file.path().filename().string()).c_str());
    }
}

#if defined(_WIN32)
int wmain(int argc, wchar_t** argv) {
#else
int main(int argc, char** argv) {
#endif
    if (argc == 5 && fs::path(argv[1]) == "--exit-child") return exit_child(ptext(argv[2]), argv[3], argv[4]);
    if (argc != 2) return 2;
    static_assert(sizeof(void*) == 8);
    const auto root = fs::temp_directory_path() / ("x64odbc-dm-" +
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    if (!fs::create_directory(root)) return 2;
    fs::create_directory(root / W("a")); fs::create_directory(root / W("b"));
#if defined(_WIN32)
    if (GetEnvironmentVariableW(W("X64BASE_ODBC_TRACE"),nullptr,0)==0)
        SetEnvironmentVariableW(W("X64BASE_ODBC_TRACE"), (root / W("driver-trace.log")).c_str());
#else
    if (!std::getenv("X64BASE_ODBC_TRACE")) setenv("X64BASE_ODBC_TRACE", (root / "driver-trace.log").c_str(), 1);
#endif
    SQLHENV env{}; SQLHDBC a{}, b{}; SQLHSTMT stmt{};
    try {
        sql_fixture(root/W("a"),100); sql_fixture(root/W("b"),4294967296LL);
        const std::string memoText=std::string(10000,'x')+" caf\xc3\xa9 \xf0\x9f\x98\x80 end ";
        memo_fixture(root/W("a"),"notes",memoText);
        const auto memoBefore=sql_bytes(root/W("a/notes.dtx")),memoTableBefore=sql_bytes(root/W("a/notes.dbf"));
        set_readonly(root/W("a/notes.dtx"),true);
        const auto before_a=sql_bytes(root/W("a/rows.dbf")), before_b=sql_bytes(root/W("b/rows.dbf"));
        #if defined(_WIN32)
        DriverSandbox registry(argv[1], root.filename().wstring());
#else
        DriverSandbox registry(root, argv[1]);
#endif
        const wstr driver = W("x64base-connection-test");
        ok(SQLAllocHandle(SQL_HANDLE_ENV, SQL_NULL_HANDLE, &env), SQL_HANDLE_ENV, env, "ENV allocation failed");
        ok(SQLSetEnvAttr(env, SQL_ATTR_ODBC_VERSION, reinterpret_cast<SQLPOINTER>(SQL_OV_ODBC3), 0), SQL_HANDLE_ENV, env, "ENV version failed");
        ok(SQLAllocHandle(SQL_HANDLE_DBC, env, &a), SQL_HANDLE_ENV, env, "DBC A failed");
        ok(SQLAllocHandle(SQL_HANDLE_DBC, env, &b), SQL_HANDLE_ENV, env, "DBC B failed");
        for (auto dbc : {a,b})
            ok(SQLSetConnectAttrW(dbc, SQL_ATTR_ACCESS_MODE, reinterpret_cast<SQLPOINTER>(SQL_MODE_READ_ONLY), 0), SQL_HANDLE_DBC, dbc, "read-only attr failed");
        SQLWCHAR output[1024]{}; SQLSMALLINT length{};
        ok(connect(a, driver, root / W("a"), output, 1024, &length), SQL_HANDLE_DBC, a, "Driver Manager connect A failed");
        require(length > 0 && S(output).find(W("DATABASE=")) != wstr::npos, "No completed connection string");
        const wstr completed = S(output);
        require(completed.find(W("DRIVER=")) != wstr::npos, "Completed string cannot select driver");
        ok(connect(b, driver, root / W("b")), SQL_HANDLE_DBC, b, "Driver Manager connect B failed");
        SQLUINTEGER access{};
        ok(SQLGetConnectAttrW(a, SQL_ATTR_ACCESS_MODE, &access, sizeof(access), nullptr), SQL_HANDLE_DBC, a, "Access query failed");
        require(access == SQL_MODE_READ_ONLY, "Connection advertised writable access");
        require(SQLSetConnectAttrW(a, SQL_ATTR_ACCESS_MODE, reinterpret_cast<SQLPOINTER>(SQL_MODE_READ_WRITE), 0) == SQL_SUCCESS_WITH_INFO, "Missing read-only substitution warning");
        require(diag(SQL_HANDLE_DBC,a).substr(0,5) == W("01S02"), "Wrong access-mode substitution diagnostic");
        ok(SQLGetConnectAttrW(a,SQL_ATTR_ACCESS_MODE,&access,sizeof(access),nullptr),SQL_HANDLE_DBC,a,"Effective access read failed");
        require(access==SQL_MODE_READ_ONLY,"Read/write substitution enabled writes");
        require(SQLSetConnectAttrW(a,SQL_ATTR_LOGIN_TIMEOUT,reinterpret_cast<SQLPOINTER>(7),0)==SQL_SUCCESS_WITH_INFO,
            "Missing login-timeout substitution warning");
        ok(SQLGetConnectAttrW(a,SQL_ATTR_LOGIN_TIMEOUT,&access,sizeof(access),nullptr),SQL_HANDLE_DBC,a,"Timeout query failed");
        require(access==0,"Timeout readback contradicted substitution");
        // WM-7b (AIF-177, s4.2): manual-commit mode is offered; read-only
        // connections may use it (DML is still 25006). Stronger isolation than
        // read committed is refused HYC00, the HY-class error checked next.
        ok(SQLSetConnectAttrW(a,SQL_ATTR_AUTOCOMMIT,reinterpret_cast<SQLPOINTER>(SQL_AUTOCOMMIT_OFF),0),SQL_HANDLE_DBC,a,
            "Manual commit refused");
        SQLUINTEGER autocommit=99;
        ok(SQLGetConnectAttrW(a,SQL_ATTR_AUTOCOMMIT,&autocommit,sizeof(autocommit),nullptr),SQL_HANDLE_DBC,a,"Autocommit query failed");
        require(autocommit==SQL_AUTOCOMMIT_OFF,"Autocommit readback wrong");
        ok(SQLSetConnectAttrW(a,SQL_ATTR_AUTOCOMMIT,reinterpret_cast<SQLPOINTER>(SQL_AUTOCOMMIT_ON),0),SQL_HANDLE_DBC,a,
            "Autocommit restore failed");
        require(SQLSetConnectAttrW(a,SQL_ATTR_TXN_ISOLATION,reinterpret_cast<SQLPOINTER>(SQL_TXN_SERIALIZABLE),0)==SQL_ERROR,
            "Serializable isolation unexpectedly accepted");
        SQLWCHAR origin[32]{};
        ok(SQLGetDiagFieldW(SQL_HANDLE_DBC,a,1,SQL_DIAG_CLASS_ORIGIN,origin,sizeof(origin),nullptr),SQL_HANDLE_DBC,a,"Class origin failed");
        require(S(origin)==W("ISO 9075"),"HY class origin is not ISO");
        SQLHDESC explicit_desc{};
        require(SQLAllocHandle(SQL_HANDLE_DESC,a,&explicit_desc)==SQL_ERROR,"Explicit descriptor unexpectedly allocated");
        require(diag(SQL_HANDLE_DBC,a).substr(0,5)==W("HY092"),"Explicit descriptor lacks diagnostic");
        SQLUSMALLINT available = 99;
        ok(SQLGetFunctions(a, SQL_API_SQLEXECDIRECT, &available), SQL_HANDLE_DBC, a, "Capability query failed");
        require(available == SQL_TRUE, "Read query capability missing");
        SQLWCHAR readonly[2]{};
        ok(SQLGetInfoW(a, SQL_DATA_SOURCE_READ_ONLY, readonly, sizeof(readonly), &length), SQL_HANDLE_DBC,a,"Read-only info failed");
        require(S(readonly) == W("Y"), "Read-only info incorrect");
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
#if !defined(_WIN32)
            // unixODBC follows the ODBC spec here and refuses any IRD read
            // before the statement is prepared (HY007, raised by the Driver
            // Manager; the driver is never called). Windows' DM passes it on.
            if (attributes[i]==SQL_ATTR_IMP_ROW_DESC) {
                require(SQLGetDescFieldW(descriptors[i],0,SQL_DESC_ALLOC_TYPE,&alloc,0,nullptr)==SQL_ERROR
                    && diag(SQL_HANDLE_DESC,descriptors[i]).substr(0,5)==W("HY007"),"unixODBC IRD before prepare");
                continue;
            }
#endif
            ok(SQLGetDescFieldW(descriptors[i],0,SQL_DESC_ALLOC_TYPE,&alloc,0,nullptr),
                SQL_HANDLE_DESC,descriptors[i],"Descriptor ownership lookup failed");
            require(alloc==SQL_DESC_ALLOC_AUTO,"Descriptor ownership is not automatic");
        }
        auto execute=[&](SQLHSTMT st,const wch* query) {ok(SQLExecDirectW(st,Q(query),SQL_NTS),SQL_HANDLE_STMT,st,"Execute SELECT failed");};
        execute(stmt,W("SELECT NOTES FROM notes ORDER BY ID"));
        SQLSMALLINT memoType{};
        ok(SQLDescribeColW(stmt,1,nullptr,0,nullptr,&memoType,nullptr,nullptr,nullptr),SQL_HANDLE_STMT,stmt,"Memo metadata");
        require(memoType==SQL_LONGVARCHAR,"Memo not LONGVARCHAR");
        ok(SQLFetch(stmt),SQL_HANDLE_STMT,stmt,"Memo fetch");
        const wstr expectedMemo=wstr(10000,W('x'))+W(" caf\u00e9 \U0001f600 end ");
        wstr receivedMemo; SQLLEN memoLength{}; SQLWCHAR chunk[65]{};
        while(receivedMemo.size()<expectedMemo.size()) {
            const size_t remain=expectedMemo.size()-receivedMemo.size();
            const auto rc=SQLGetData(stmt,1,SQL_C_WCHAR,chunk,sizeof(chunk),&memoLength);
            require(rc==(remain>64 ? SQL_SUCCESS_WITH_INFO : SQL_SUCCESS),"Memo chunk status");
            require(memoLength==remain*sizeof(SQLWCHAR),"Memo remaining byte length");
            if(rc==SQL_SUCCESS_WITH_INFO) require(diag(SQL_HANDLE_STMT,stmt).substr(0,5)==W("01004"),"Memo chunk diagnostic");
            receivedMemo.append(reinterpret_cast<const wch*>(chunk),std::min<size_t>(remain,64));
        }
        require(receivedMemo==expectedMemo,"Memo UTF-8 payload mismatch");
        require(SQLGetData(stmt,1,SQL_C_WCHAR,chunk,sizeof(chunk),&memoLength)==SQL_NO_DATA,"Memo exhaustion");
        ok(SQLFetch(stmt),SQL_HANDLE_STMT,stmt,"NULL memo fetch");
        ok(SQLGetData(stmt,1,SQL_C_WCHAR,chunk,sizeof(chunk),&memoLength),SQL_HANDLE_STMT,stmt,"NULL memo");
        require(memoLength==SQL_NULL_DATA,"NULL memo became blank");
        ok(SQLFetch(stmt),SQL_HANDLE_STMT,stmt,"Empty memo fetch");
        ok(SQLGetData(stmt,1,SQL_C_WCHAR,chunk,sizeof(chunk),&memoLength),SQL_HANDLE_STMT,stmt,"Empty memo");
        require(memoLength==0 && chunk[0]==0,"Empty memo became NULL");
        require(SQLGetData(stmt,1,SQL_C_WCHAR,chunk,sizeof(chunk),&memoLength)==SQL_NO_DATA,"Empty memo exhaustion");
        ok(SQLCloseCursor(stmt),SQL_HANDLE_STMT,stmt,"Close memo");
        execute(stmt,W("SELECT NOTES FROM notes WHERE ID=1"));
        ok(SQLFetch(stmt),SQL_HANDLE_STMT,stmt,"Narrow memo fetch");
        std::string narrowMemo(memoText.size()+1,'\0');
        ok(SQLGetData(stmt,1,SQL_C_CHAR,narrowMemo.data(),narrowMemo.size(),&memoLength),SQL_HANDLE_STMT,stmt,"Narrow memo");
        require(memoLength==memoText.size() && narrowMemo.substr(0,memoText.size())==memoText,"Narrow memo bytes changed");
        ok(SQLCloseCursor(stmt),SQL_HANDLE_STMT,stmt,"Close narrow memo");
        require(memoBefore==sql_bytes(root/W("a/notes.dtx")) && memoTableBefore==sql_bytes(root/W("a/notes.dbf")),"Memo read changed disk");
        auto labels=[&](const wch* query, std::initializer_list<const wch*> expected,
                        bool empty=false) {
            std::cout << "Label case: " << out(query) << '\n';
            execute(stmt,query);
            SQLSMALLINT count{};
            ok(SQLNumResultCols(stmt,&count),SQL_HANDLE_STMT,stmt,"Label column count");
            require(count==expected.size(),"Label column count mismatch");
            SQLUSMALLINT column=0;
            for(const auto* wanted:expected) {
                ++column;
                SQLWCHAR name[128]{}; SQLSMALLINT length{};
                ok(SQLDescribeColW(stmt,column,name,128,&length,nullptr,nullptr,nullptr,nullptr),
                    SQL_HANDLE_STMT,stmt,"Describe result label");
                require(S(name)==wanted && length==wlen(wanted),"Describe label mismatch");
                for(SQLUSMALLINT attribute:{SQLUSMALLINT(SQL_DESC_NAME),SQLUSMALLINT(SQL_COLUMN_NAME),SQLUSMALLINT(SQL_DESC_LABEL)}) {
                    ok(SQLColAttributeW(stmt,column,attribute,name,sizeof(name),&length,nullptr),
                        SQL_HANDLE_STMT,stmt,"Column label attribute");
                    require(S(name)==wanted && length==wlen(wanted)*sizeof(SQLWCHAR),
                        "Column label attribute mismatch");
                }
            }
            require(SQLFetch(stmt)==(empty ? SQL_NO_DATA : SQL_SUCCESS),"Label query fetch");
            ok(SQLCloseCursor(stmt),SQL_HANDLE_STMT,stmt,"Close label query");
        };
        labels(W("SELECT r.ID FROM rows r WHERE r.ID=100 ORDER BY r.ID"),{W("ID")});
        labels(W("SELECT a.ID, b.ID FROM rows a JOIN rows b ON a.ID=b.ID WHERE a.ID=100"),{W("ID"),W("ID")});
        labels(W("SELECT a.ID AS LEFT_ID, b.ID AS RIGHT_ID FROM rows a JOIN rows b ON a.ID=b.ID"),{W("LEFT_ID"),W("RIGHT_ID")});
        labels(W("SELECT ID AS ITEM_ID FROM rows WHERE ID=0"),{W("ITEM_ID")},true);
        labels(W("SELECT a.ID FROM rows a JOIN rows b ON a.ID=b.ID WHERE a.ID=0"),{W("ID")},true);
        labels(W("SELECT a.ID + 0.5, b.ID + 1 AS NEXT_ID FROM rows a JOIN rows b ON a.ID=b.ID"),{W("a.ID + 0.5"),W("NEXT_ID")});
        // SQL_DESC_BASE_COLUMN_NAME is the field a column copies, also under an
        // AS alias (2026-12-15; it used to return the alias). An expression keeps
        // its old answer, its own text.
        auto base_columns=[&](const wch* query, std::initializer_list<const wch*> expected) {
            std::cout << "Base column case: " << out(query) << '\n';
            execute(stmt,query);
            SQLUSMALLINT column=0;
            for(const auto* wanted:expected) {
                ++column;
                SQLWCHAR name[128]{}; SQLSMALLINT length{};
                ok(SQLColAttributeW(stmt,column,SQL_DESC_BASE_COLUMN_NAME,name,sizeof(name),&length,nullptr),
                    SQL_HANDLE_STMT,stmt,"Base column attribute");
                require(S(name)==wanted && length==wlen(wanted)*sizeof(SQLWCHAR),"Base column name mismatch");
            }
            ok(SQLCloseCursor(stmt),SQL_HANDLE_STMT,stmt,"Close base column query");
        };
        base_columns(W("SELECT ID AS ITEM_ID, LABEL FROM rows ORDER BY ID"),{W("ID"),W("LABEL")});
        base_columns(W("SELECT a.ID AS LEFT_ID, b.ID AS RIGHT_ID FROM rows a JOIN rows b ON a.ID=b.ID"),{W("ID"),W("ID")});
        base_columns(W("SELECT b.ID + 1 AS NEXT_ID FROM rows a JOIN rows b ON a.ID=b.ID"),{W("NEXT_ID")});
        execute(stmt,W("SELECT ID, LABEL FROM rows ORDER BY ID"));
        SQLSMALLINT cols=0;ok(SQLNumResultCols(stmt,&cols),SQL_HANDLE_STMT,stmt,"Column count");require(cols==2,"Wrong column count");
        SQLWCHAR cname[40]{};SQLSMALLINT ctype{},cn{},scale{},nullable{};SQLULEN width{};
        ok(SQLDescribeColW(stmt,2,cname,40,&cn,&ctype,&width,&scale,&nullable),SQL_HANDLE_STMT,stmt,"Describe column");
        require(ctype==SQL_CHAR && width==12 && nullable==SQL_NULLABLE,"C metadata contract");
        // 0.3.3 (SQL Server 7356): SQLDescribeCol, SQLColAttribute and SQLColumns
        // give one nullability answer for a field not declared NULL.
        {
            SQLSMALLINT id_nullable{}; SQLLEN attr_nullable{};
            ok(SQLDescribeColW(stmt,1,cname,40,&cn,&ctype,&width,&scale,&id_nullable),SQL_HANDLE_STMT,stmt,"Describe ID");
            ok(SQLColAttributeW(stmt,1,SQL_DESC_NULLABLE,nullptr,0,nullptr,&attr_nullable),SQL_HANDLE_STMT,stmt,"ID nullable attribute");
            require(id_nullable==SQL_NULLABLE && attr_nullable==SQL_NULLABLE,"Result nullability is not SQL_NULLABLE");
            ok(SQLCloseCursor(stmt),SQL_HANDLE_STMT,stmt,"Close before SQLColumns");
            wstr table_name=W("rows"), any_column=W("%");
            ok(SQLColumnsW(stmt,nullptr,0,nullptr,0,Q(table_name.c_str()),SQL_NTS,Q(any_column.c_str()),SQL_NTS),SQL_HANDLE_STMT,stmt,"SQLColumns rows");
            int described=0;
            while(SQLFetch(stmt)==SQL_SUCCESS) {
                SQLSMALLINT catalog_nullable=-1; SQLLEN ind{}; char is_nullable[8]{};
                ok(SQLGetData(stmt,11,SQL_C_SSHORT,&catalog_nullable,0,&ind),SQL_HANDLE_STMT,stmt,"SQLColumns NULLABLE");
                ok(SQLGetData(stmt,18,SQL_C_CHAR,is_nullable,sizeof(is_nullable),&ind),SQL_HANDLE_STMT,stmt,"SQLColumns IS_NULLABLE");
                require(catalog_nullable==SQL_NULLABLE && std::string(is_nullable)=="YES","SQLColumns nullability disagrees with SQLDescribeCol");
                ++described;
            }
            require(described==2,"SQLColumns rows: wrong column count");
            ok(SQLCloseCursor(stmt),SQL_HANDLE_STMT,stmt,"Close SQLColumns");
            execute(stmt,W("SELECT ID, LABEL FROM rows ORDER BY ID"));
        }
        SQLBIGINT id_value{};SQLLEN id_len{},label_len{};char label[4]{};
        ok(SQLBindCol(stmt,1,SQL_C_SBIGINT,&id_value,sizeof(id_value),&id_len),SQL_HANDLE_STMT,stmt,"Bind numeric");
        ok(SQLFetch(stmt),SQL_HANDLE_STMT,stmt,"Fetch first");require(id_value==100,"First root value");
        require(SQLGetData(stmt,2,SQL_C_CHAR,label,sizeof(label),&label_len)==SQL_SUCCESS_WITH_INFO,"Missing truncation");
        require(label_len==6 && std::string(label)=="abc" && diag(SQL_HANDLE_STMT,stmt).substr(0,5)==W("01004"),"First chunk");
        ok(SQLGetData(stmt,2,SQL_C_CHAR,label,sizeof(label),&label_len),SQL_HANDLE_STMT,stmt,"Second chunk");require(label_len==3 && std::string(label)=="def","Chunk continuation");
        require(SQLGetData(stmt,2,SQL_C_CHAR,label,sizeof(label),&label_len)==SQL_NO_DATA,"Chunk exhaustion");
        SQLHSTMT other{};ok(SQLAllocHandle(SQL_HANDLE_STMT,b,&other),SQL_HANDLE_DBC,b,"Second statement");
        execute(other,W("SELECT ID FROM rows ORDER BY ID"));ok(SQLFetch(other),SQL_HANDLE_STMT,other,"Other fetch");
        SQLBIGINT large{};ok(SQLGetData(other,1,SQL_C_SBIGINT,&large,sizeof(large),nullptr),SQL_HANDLE_STMT,other,"64-bit fetch");require(large==4294967296LL,"Cross-connection contamination");
        ok(SQLFetch(stmt),SQL_HANDLE_STMT,stmt,"Fetch NULL row");
        ok(SQLGetData(stmt,2,SQL_C_CHAR,label,sizeof(label),&label_len),SQL_HANDLE_STMT,stmt,"NULL read");require(label_len==SQL_NULL_DATA,"Stored NULL lost");
        ok(SQLFetch(stmt),SQL_HANDLE_STMT,stmt,"Fetch blank row");
        ok(SQLGetData(stmt,2,SQL_C_CHAR,label,sizeof(label),&label_len),SQL_HANDLE_STMT,stmt,"Blank read");require(label_len==0 && label[0]==0,"Blank became NULL");
        require(SQLFetch(stmt)==SQL_NO_DATA && SQLFetch(stmt)==SQL_NO_DATA,"End cursor");
        require(SQLGetData(stmt,2,SQL_C_CHAR,label,sizeof(label),&label_len)==SQL_ERROR,"GetData without row");
        ok(SQLCloseCursor(stmt),SQL_HANDLE_STMT,stmt,"Close cursor");ok(SQLFreeStmt(stmt,SQL_UNBIND),SQL_HANDLE_STMT,stmt,"Unbind");
        require(SQLExecDirectW(stmt,Q(W("SELECT a.ID FROM rows a INNER JOIN rows b ON a.ID = b.ID")),SQL_NTS)==SQL_SUCCESS_WITH_INFO,"JOIN information not signaled");
        require(diag(SQL_HANDLE_STMT,stmt).substr(0,5)==W("01000"),"JOIN information SQLSTATE");
        SQLINTEGER info_count{};
        ok(SQLGetDiagFieldW(SQL_HANDLE_STMT,stmt,0,SQL_DIAG_NUMBER,&info_count,0,nullptr),SQL_HANDLE_STMT,stmt,"Information count");
        require(info_count>=2,"JOIN information records lost");
        SQLWCHAR info_state[6]{},info_message[512]{};
        for(SQLSMALLINT record=1;record<=info_count;++record) {
            ok(SQLGetDiagRecW(SQL_HANDLE_STMT,stmt,record,info_state,nullptr,info_message,512,nullptr),SQL_HANDLE_STMT,stmt,"Information record");
            require(S(info_state)==W("01000") && info_message[0],"Invalid information record");
        }
        ok(SQLFetch(stmt),SQL_HANDLE_STMT,stmt,"Read-only JOIN");ok(SQLCloseCursor(stmt),SQL_HANDLE_STMT,stmt,"Close JOIN");
        execute(stmt,W("SELECT ID, LABEL FROM rows WHERE ID = 101"));ok(SQLFetch(stmt),SQL_HANDLE_STMT,stmt,"NULL indicator fixture");
        require(SQLGetData(stmt,2,SQL_C_CHAR,label,sizeof(label),nullptr)==SQL_ERROR && diag(SQL_HANDLE_STMT,stmt).substr(0,5)==W("22002"),"NULL without indicator accepted");
        ok(SQLCloseCursor(stmt),SQL_HANDLE_STMT,stmt,"Close NULL fixture");
        execute(stmt,W("SELECT ID FROM rows WHERE ID = 999"));require(SQLFetch(stmt)==SQL_NO_DATA,"Empty result not empty");ok(SQLCloseCursor(stmt),SQL_HANDLE_STMT,stmt,"Close empty");
        execute(stmt,W("SELECT LABEL FROM rows WHERE ID = 100"));ok(SQLFetch(stmt),SQL_HANDLE_STMT,stmt,"Wide fixture");
        SQLWCHAR wide[16]{};ok(SQLGetData(stmt,1,SQL_C_WCHAR,wide,sizeof(wide),&label_len),SQL_HANDLE_STMT,stmt,"Wide data");require(label_len==12 && S(wide)==W("abcdef"),"UTF16 byte length");ok(SQLCloseCursor(stmt),SQL_HANDLE_STMT,stmt,"Close wide");
        SQLINTEGER narrowed_value{};require(SQLGetData(other,1,SQL_C_SLONG,&narrowed_value,sizeof(narrowed_value),nullptr)==SQL_NO_DATA,"Consumed numeric column should be exhausted");
        ok(SQLCloseCursor(other),SQL_HANDLE_STMT,other,"Reopen overflow fixture");execute(other,W("SELECT ID FROM rows ORDER BY ID"));ok(SQLFetch(other),SQL_HANDLE_STMT,other,"Overflow fetch");
        require(SQLGetData(other,1,SQL_C_SLONG,&narrowed_value,sizeof(narrowed_value),nullptr)==SQL_ERROR && diag(SQL_HANDLE_STMT,other).substr(0,5)==W("22003"),"Numeric overflow missing");
        require(SQLExecDirectW(stmt,Q(W("SELECT ID FROM rows; DELETE FROM rows WHERE ID=100")),SQL_NTS)==SQL_ERROR,"Stacked DML accepted");
        xbase::DbArea writer;writer.open((root/W("a/rows.dbf")).string());std::string lock_error;
        xbase::locks::Owner foreign{"dm-test-writer", "member.test"};require(xbase::locks::try_lock_table(writer,foreign,&lock_error),"writer lock fixture");
        require(SQLExecDirectW(stmt,Q(W("SELECT a.ID FROM rows a JOIN rows b ON a.ID=b.ID")),SQL_NTS)==SQL_ERROR && diag(SQL_HANDLE_STMT,stmt).substr(0,5)==W("40001"),"JOIN contention mapping");
        xbase::locks::unlock_table(writer,foreign,&lock_error);writer.close();
        for(const wch* query:{W("DELETE FROM rows WHERE ID = 100"),W("UPDATE rows SET ID = 1 WHERE ID = 100"),W("INSERT INTO rows (ID) VALUES (1)")}) {
            require(SQLExecDirectW(stmt,Q(query),SQL_NTS)==SQL_ERROR,"DML accepted");
            require(diag(SQL_HANDLE_STMT,stmt).substr(0,5)==W("25006"),"DML diagnostic");   // WM-7 (OW2): read-only connection
        }
        require(SQLExecDirectW(stmt,Q(W("SELECT ID FROM missing")),SQL_NTS)==SQL_ERROR,"Missing table accepted");
        require(diag(SQL_HANDLE_STMT,stmt).substr(0,5)==W("42S02"),"Missing table state");
        require(SQLExecDirectW(stmt,Q(W("SELECT nope FROM rows")),SQL_NTS)==SQL_ERROR,"Missing column accepted");
        require(diag(SQL_HANDLE_STMT,stmt).substr(0,5)==W("42S22"),"Missing column state");
        execute(stmt,W("SELECT ID FROM rows WHERE ID IN (SELECT ID FROM rows WHERE ID > 100)"));
        ok(SQLFetch(stmt),SQL_HANDLE_STMT,stmt,"Nested select");
        ok(SQLGetData(stmt,1,SQL_C_SBIGINT,&id_value,sizeof(id_value),nullptr),SQL_HANDLE_STMT,stmt,"Nested value");require(id_value==101,"Nested query incorrect");
        ok(SQLFreeStmt(stmt,SQL_CLOSE),SQL_HANDLE_STMT,stmt,"FreeStmt close");
        ok(SQLFetch(other),SQL_HANDLE_STMT,other,"Other cursor survives first errors");
        ok(SQLFreeHandle(SQL_HANDLE_STMT,other),SQL_HANDLE_STMT,other,"Free second statement");
        require(sql_bytes(root/W("a/rows.dbf"))==before_a && sql_bytes(root/W("b/rows.dbf"))==before_b,"Read/DML refusal changed table bytes");
        std::cout << "Driver Manager read-only SQL metadata, fetch, chunks, NULLs, JOIN, isolation: PASS\n";
        typed_fixture(root/W("a"));
        const auto typed_before=sql_bytes(root/W("a/typed.dbf"));
        execute(stmt,W("SELECT AMOUNT, DAY, FLAG FROM typed"));
        ok(SQLDescribeColW(stmt,1,cname,40,&cn,&ctype,&width,&scale,&nullable),SQL_HANDLE_STMT,stmt,"Decimal metadata");
        require(ctype==SQL_DECIMAL && width==20 && scale==4,"Decimal metadata lost");
        ok(SQLFetch(stmt),SQL_HANDLE_STMT,stmt,"Typed fetch");
        char exact_decimal[32]{}; SQL_DATE_STRUCT date{}; unsigned char bit{};
        ok(SQLGetData(stmt,1,SQL_C_DEFAULT,exact_decimal,sizeof(exact_decimal),&label_len),SQL_HANDLE_STMT,stmt,"Exact decimal");
        require(std::string(exact_decimal)=="12345678901234.5678","Decimal precision lost");
        ok(SQLGetData(stmt,2,SQL_C_TYPE_DATE,&date,sizeof(date),&label_len),SQL_HANDLE_STMT,stmt,"Date conversion");
        require(date.year==2024 && date.month==2 && date.day==29,"Date conversion incorrect");
        ok(SQLGetData(stmt,3,SQL_C_BIT,&bit,sizeof(bit),&label_len),SQL_HANDLE_STMT,stmt,"Logical conversion");
        require(bit==1,"Logical conversion incorrect");
        require(SQLFetch(stmt)==SQL_ERROR && diag(SQL_HANDLE_STMT,stmt).substr(0,5)==W("22007"),"Blank date must fail fetch by default");
        ok(SQLCloseCursor(stmt),SQL_HANDLE_STMT,stmt,"Close typed");
        // Owner ruling 2026-12-05: a blank N reads as NULL under the default policy, no diagnostic.
        execute(stmt,W("SELECT AMOUNT FROM typed"));
        ok(SQLFetch(stmt),SQL_HANDLE_STMT,stmt,"Typed amount first");
        require(SQLFetch(stmt)==SQL_SUCCESS,"Blank numeric must fetch cleanly");
        for(SQLSMALLINT ctarget:{SQL_C_CHAR,SQL_C_DOUBLE}) {
            double dummy{}; char text[32]{};
            ok(SQLGetData(stmt,1,ctarget,ctarget==SQL_C_CHAR ? static_cast<SQLPOINTER>(text) : static_cast<SQLPOINTER>(&dummy),ctarget==SQL_C_CHAR ? sizeof(text) : sizeof(dummy),&label_len),SQL_HANDLE_STMT,stmt,"Blank numeric read");
            require(label_len==SQL_NULL_DATA,"Blank numeric must read as NULL");
            ok(SQLCloseCursor(stmt),SQL_HANDLE_STMT,stmt,"Close blank numeric");
            if(ctarget==SQL_C_CHAR) { execute(stmt,W("SELECT AMOUNT FROM typed")); ok(SQLFetch(stmt),SQL_HANDLE_STMT,stmt,"Refetch"); ok(SQLFetch(stmt),SQL_HANDLE_STMT,stmt,"Refetch blank"); }
        }
        // DQ-0250 step 5: a T column reads as a timestamp, to the millisecond.
        // One column per C type, since SQLGetData gives each value once.
        datetime_fixture(root/W("a"));
        const auto moments_before=sql_bytes(root/W("a/moments.dbf"));
        execute(stmt,W("SELECT MOMENT, MOMENT AS D2, MOMENT AS D3, MOMENT AS D4, MOMENT AS D5 FROM moments ORDER BY ID"));
        ok(SQLDescribeColW(stmt,1,cname,40,&cn,&ctype,&width,&scale,&nullable),SQL_HANDLE_STMT,stmt,"Datetime metadata");
        require(ctype==SQL_TYPE_TIMESTAMP && width==23 && scale==3,"Datetime metadata incorrect");
        for(const auto& [attribute,expected]:std::initializer_list<std::pair<SQLUSMALLINT,SQLLEN>>{
                {SQL_DESC_TYPE,SQL_DATETIME},{SQL_DESC_CONCISE_TYPE,SQL_TYPE_TIMESTAMP},
                {SQL_DESC_DATETIME_INTERVAL_CODE,SQL_CODE_TIMESTAMP},{SQL_DESC_PRECISION,3},{SQL_DESC_SCALE,3},
                {SQL_DESC_LENGTH,23},{SQL_DESC_OCTET_LENGTH,SQLLEN(sizeof(SQL_TIMESTAMP_STRUCT))},{SQL_DESC_DISPLAY_SIZE,23}}) {
            SQLLEN got=-1;
            ok(SQLColAttributeW(stmt,1,attribute,nullptr,0,nullptr,&got),SQL_HANDLE_STMT,stmt,"Datetime attribute");
            require(got==expected,"Datetime attribute incorrect");
        }
        struct Moment { SQL_TIMESTAMP_STRUCT at; const char* text; };
        for(const auto& want:std::initializer_list<Moment>{{{2024,1,15,12,0,0,250000000},"2024-01-15 12:00:00.250"},
                {{2024,1,15,12,0,0,0},"2024-01-15 12:00:00"},{{2023,12,31,23,59,59,999000000},"2023-12-31 23:59:59.999"},
                {{1900,1,1,0,0,0,0},"1900-01-01 00:00:00"}}) {
            ok(SQLFetch(stmt),SQL_HANDLE_STMT,stmt,"Datetime fetch");
            const auto same=[&](const SQL_TIMESTAMP_STRUCT& t) {
                return t.year==want.at.year && t.month==want.at.month && t.day==want.at.day && t.hour==want.at.hour &&
                    t.minute==want.at.minute && t.second==want.at.second && t.fraction==want.at.fraction;
            };
            SQL_TIMESTAMP_STRUCT stamp{};
            ok(SQLGetData(stmt,1,SQL_C_TYPE_TIMESTAMP,&stamp,sizeof(stamp),&label_len),SQL_HANDLE_STMT,stmt,"Datetime conversion");
            require(label_len==SQLLEN(sizeof(stamp)) && same(stamp),"Datetime conversion incorrect");
            stamp={};
            ok(SQLGetData(stmt,2,SQL_C_DEFAULT,&stamp,sizeof(stamp),&label_len),SQL_HANDLE_STMT,stmt,"Datetime default conversion");
            require(same(stamp),"Datetime default conversion incorrect");
            char shown[32]{};
            ok(SQLGetData(stmt,3,SQL_C_CHAR,shown,sizeof(shown),&label_len),SQL_HANDLE_STMT,stmt,"Datetime as text");
            require(std::string(shown)==want.text,"Datetime text incorrect");
            // The date alone: 01S07 when a time of day is left out.
            SQL_DATE_STRUCT day{};
            const bool midnight=!want.at.hour && !want.at.minute && !want.at.second && !want.at.fraction;
            const auto rc=SQLGetData(stmt,4,SQL_C_TYPE_DATE,&day,sizeof(day),&label_len);
            require(midnight ? rc==SQL_SUCCESS : rc==SQL_SUCCESS_WITH_INFO && diag(SQL_HANDLE_STMT,stmt).substr(0,5)==W("01S07"),"Datetime as date diagnostic");
            require(day.year==want.at.year && day.month==want.at.month && day.day==want.at.day,"Datetime as date incorrect");
            double number{};
            require(SQLGetData(stmt,5,SQL_C_DOUBLE,&number,sizeof(number),&label_len)==SQL_ERROR &&
                    diag(SQL_HANDLE_STMT,stmt).substr(0,5)==W("07006"),"Datetime converted to a number");
        }
        require(SQLFetch(stmt)==SQL_ERROR && diag(SQL_HANDLE_STMT,stmt).substr(0,5)==W("22007"),"Blank datetime must fail fetch by default");
        ok(SQLCloseCursor(stmt),SQL_HANDLE_STMT,stmt,"Close datetime");
        // A timestamp parameter compares exactly: .250 finds its row, and a digit
        // finer than a millisecond equals no stored value but still orders.
        {
            const auto count=[&](const wch* sql,SQLUINTEGER fraction) {
                SQL_TIMESTAMP_STRUCT value{2024,1,15,12,0,0,fraction}; SQLLEN value_len=sizeof(value); SQLBIGINT rows=-1;
                ok(SQLBindParameter(stmt,1,SQL_PARAM_INPUT,SQL_C_TYPE_TIMESTAMP,SQL_TYPE_TIMESTAMP,29,9,&value,0,&value_len),SQL_HANDLE_STMT,stmt,"Bind timestamp");
                execute(stmt,sql);
                ok(SQLFetch(stmt),SQL_HANDLE_STMT,stmt,"Timestamp count");
                ok(SQLGetData(stmt,1,SQL_C_SBIGINT,&rows,sizeof(rows),nullptr),SQL_HANDLE_STMT,stmt,"Timestamp count value");
                ok(SQLCloseCursor(stmt),SQL_HANDLE_STMT,stmt,"Close timestamp count");
                ok(SQLFreeStmt(stmt,SQL_RESET_PARAMS),SQL_HANDLE_STMT,stmt,"Reset timestamp");
                return rows;
            };
            const auto* equal=W("SELECT COUNT(*) FROM moments WHERE MOMENT = ?");
            const auto* above=W("SELECT COUNT(*) FROM moments WHERE MOMENT > ?");
            require(count(equal,250000000)==1 && count(equal,0)==1 && count(equal,250000100)==0,"Timestamp parameter equality");
            require(count(above,249999900)==1 && count(above,250000100)==0,"Timestamp parameter order");
        }
        ok(SQLSetConnectAttrW(a,12001,reinterpret_cast<SQLPOINTER>(1),0),SQL_HANDLE_DBC,a,"Blank opt-in");
        SQLUINTEGER blank_policy=9;
        ok(SQLGetConnectAttrW(b,12001,&blank_policy,0,nullptr),SQL_HANDLE_DBC,b,"Other blank policy");
        require(blank_policy==0,"Blank policy leaked across connections");
        execute(stmt,W("SELECT DAY, FLAG FROM typed"));
        ok(SQLFetch(stmt),SQL_HANDLE_STMT,stmt,"Typed first row");
        require(SQLFetch(stmt)==SQL_SUCCESS_WITH_INFO && diag(SQL_HANDLE_STMT,stmt).substr(0,5)==W("01000"),"Blank opt-in diagnostic");
        for(SQLUSMALLINT col:{1,2}) {
            ok(SQLGetData(stmt,col,SQL_C_CHAR,label,sizeof(label),&label_len),SQL_HANDLE_STMT,stmt,"Blank mapped NULL");
            require(label_len==SQL_NULL_DATA,"Blank mapped to sentinel");
        }
        ok(SQLCloseCursor(stmt),SQL_HANDLE_STMT,stmt,"Close blank opt-in");
        execute(stmt,W("SELECT MOMENT FROM moments WHERE ID=5"));
        require(SQLFetch(stmt)==SQL_SUCCESS_WITH_INFO && diag(SQL_HANDLE_STMT,stmt).substr(0,5)==W("01000"),"Blank datetime opt-in diagnostic");
        ok(SQLGetData(stmt,1,SQL_C_CHAR,label,sizeof(label),&label_len),SQL_HANDLE_STMT,stmt,"Blank datetime mapped NULL");
        require(label_len==SQL_NULL_DATA,"Blank datetime mapped to sentinel");
        ok(SQLCloseCursor(stmt),SQL_HANDLE_STMT,stmt,"Close blank datetime");
        require(sql_bytes(root/W("a/moments.dbf"))==moments_before,"Datetime read changed DBF bytes");
        require(sql_bytes(root/W("a/typed.dbf"))==typed_before,"Typed read changed DBF bytes");
        require(SQLExecute(stmt)==SQL_ERROR,"Execute without prepare accepted");
        ok(SQLPrepareW(stmt,Q(W("SELECT ID FROM rows WHERE ID=100")),SQL_NTS),SQL_HANDLE_STMT,stmt,"Prepare SELECT");
        for(int repeat=0;repeat<2;++repeat) {
            ok(SQLExecute(stmt),SQL_HANDLE_STMT,stmt,"Execute prepared SELECT");
            ok(SQLFetch(stmt),SQL_HANDLE_STMT,stmt,"Prepared fetch");
            ok(SQLGetData(stmt,1,SQL_C_SBIGINT,&id_value,sizeof(id_value),nullptr),SQL_HANDLE_STMT,stmt,"Prepared value");
            require(id_value==100,"Prepared query returned wrong root/value");
            require(SQLExecute(stmt)==SQL_ERROR,"Prepared execute accepted open cursor");
            ok(SQLCloseCursor(stmt),SQL_HANDLE_STMT,stmt,"Close prepared cursor");
        }
        // WM-7 (AIF-177): DML prepares; on this read-only connection it executes as 25006.
        ok(SQLPrepareW(stmt,Q(W("DELETE FROM rows WHERE ID=100")),SQL_NTS),SQL_HANDLE_STMT,stmt,"Prepare DML");
        require(SQLExecute(stmt)==SQL_ERROR && diag(SQL_HANDLE_STMT,stmt).substr(0,5)==W("25006"),"Prepared DML on a read-only connection");
        // ODBC-012: a ? marker prepares; executing it unbound is 07002, bound it runs.
        ok(SQLPrepareW(stmt,Q(W("SELECT ID FROM rows WHERE ID=?")),SQL_NTS),SQL_HANDLE_STMT,stmt,"Prepare parameter marker");
        SQLSMALLINT markers{};
        ok(SQLNumParams(stmt,&markers),SQL_HANDLE_STMT,stmt,"Count parameter markers");
        require(markers==1,"SQLNumParams miscounted");
        require(SQLExecute(stmt)==SQL_ERROR,"Unbound parameter marker executed");
        SQLINTEGER wanted=100; SQLLEN wanted_len=sizeof(wanted);
        ok(SQLBindParameter(stmt,1,SQL_PARAM_INPUT,SQL_C_SLONG,SQL_INTEGER,10,0,&wanted,0,&wanted_len),SQL_HANDLE_STMT,stmt,"Bind parameter");
        ok(SQLExecute(stmt),SQL_HANDLE_STMT,stmt,"Execute bound parameter");
        ok(SQLFetch(stmt),SQL_HANDLE_STMT,stmt,"Bound parameter fetch");
        ok(SQLGetData(stmt,1,SQL_C_SBIGINT,&id_value,sizeof(id_value),nullptr),SQL_HANDLE_STMT,stmt,"Bound parameter value");
        require(id_value==100,"Bound parameter selected the wrong row");
        ok(SQLCloseCursor(stmt),SQL_HANDLE_STMT,stmt,"Close bound parameter cursor");
        ok(SQLFreeStmt(stmt,SQL_RESET_PARAMS),SQL_HANDLE_STMT,stmt,"Reset parameters");
        execute(stmt,W("SELECT VALUE FROM precise"));
        ok(SQLFetch(stmt),SQL_HANDLE_STMT,stmt,"Precise B fetch");
        double precise{};
        ok(SQLGetData(stmt,1,SQL_C_DOUBLE,&precise,sizeof(precise),nullptr),SQL_HANDLE_STMT,stmt,"Precise B conversion");
        require(precise==0.12345678901234566,"B lost bits through native 10dp text");
        ok(SQLCloseCursor(stmt),SQL_HANDLE_STMT,stmt,"Close precise B");
        execute(stmt,W("SELECT a.VALUE FROM precise a JOIN precise b ON a.VALUE=b.VALUE"));
        ok(SQLFetch(stmt),SQL_HANDLE_STMT,stmt,"Precise B JOIN fetch");
        ok(SQLGetData(stmt,1,SQL_C_DOUBLE,&precise,sizeof(precise),nullptr),SQL_HANDLE_STMT,stmt,"Precise B JOIN conversion");
        require(precise==0.12345678901234566,"B JOIN lost bits");
        ok(SQLCloseCursor(stmt),SQL_HANDLE_STMT,stmt,"Close precise B JOIN");
        ok(SQLDisconnect(a), SQL_HANDLE_DBC,a,"Disconnect A failed");
        stmt = nullptr; // SQLDisconnect automatically drops its statements.
        ok(SQLGetConnectAttrW(b,SQL_ATTR_ACCESS_MODE,&access,sizeof(access),nullptr),SQL_HANDLE_DBC,b,"A disconnect damaged B");
        require(connect(a,driver,root / W("missing")) == SQL_ERROR,"Missing data root connected");
        const auto missing_diag = diag(SQL_HANDLE_DBC,a);
        if (missing_diag.substr(0,5) != W("08001")) std::cerr << out(missing_diag) << '\n';
        require(missing_diag.substr(0,5) == W("08001"),"Wrong missing-root diagnostic");
        SQLWCHAR diagnostic_buffer[3]{}; SQLWCHAR state[6]{}; SQLSMALLINT diag_length{};
        require(SQLGetDiagRecW(SQL_HANDLE_DBC,a,1,state,nullptr,diagnostic_buffer,3,&diag_length) == SQL_SUCCESS_WITH_INFO,
            "Diagnostic truncation not signaled");
        require(S(state) == W("08001") && diag_length > 2 && diagnostic_buffer[2] == 0, "Diagnostic length/termination incorrect");
        require(diag(SQL_HANDLE_DBC,a).substr(0,5) == W("08001"), "Diagnostic read overwrote original record");
        auto replay = completed;
        ok(SQLDriverConnectW(a,nullptr,Q(replay.data()),SQL_NTS,nullptr,0,nullptr,SQL_DRIVER_NOPROMPT),
            SQL_HANDLE_DBC,a,"Completed-string replay failed");
        ok(SQLDisconnect(a),SQL_HANDLE_DBC,a,"Replay disconnect failed");
        for (const auto completion : {SQL_DRIVER_COMPLETE,SQL_DRIVER_COMPLETE_REQUIRED}) {
            auto alias = W("DRIVER=")+braces(driver)+W(";DBQ=")+braces(ptext(root/W("a")))+W(";APP=connection-test;");
            ok(SQLDriverConnectW(a,nullptr,Q(alias.data()),SQL_NTS,nullptr,0,nullptr,completion),
                SQL_HANDLE_DBC,a,"Complete DBQ/APP connection failed");
            ok(SQLDisconnect(a),SQL_HANDLE_DBC,a,"DBQ disconnect failed");
        }
        auto unknown = completed + W("PWD=not-a-real-secret;");
        require(SQLDriverConnectW(a,nullptr,Q(unknown.data()),SQL_NTS,nullptr,0,nullptr,SQL_DRIVER_NOPROMPT) == SQL_ERROR,
            "Unknown credential option silently accepted");
        require(diag(SQL_HANDLE_DBC,a).find(W("not-a-real-secret")) == wstr::npos, "Diagnostic leaked input");
        for (int i=0; i<10; ++i) {
            ok(connect(a,driver,root / W("a")),SQL_HANDLE_DBC,a,"Reconnect failed");
            ok(SQLDisconnect(a),SQL_HANDLE_DBC,a,"Repeated disconnect failed");
        }
        code_pages(env,driver,root/"pages");
        exact_numbers(env,driver,root/"numbers");
        logical_alone(env,driver,root/"flags");
        repeated_key(env,driver,root/"keys");
        exit_while_connected(env,driver,argv[0],argv[1],root);
        ok(SQLDisconnect(b),SQL_HANDLE_DBC,b,"Disconnect B failed");
        ok(SQLFreeHandle(SQL_HANDLE_DBC,a),SQL_HANDLE_DBC,a,"Free A failed"); a = nullptr;
        ok(SQLFreeHandle(SQL_HANDLE_DBC,b),SQL_HANDLE_DBC,b,"Free B failed"); b = nullptr;
        ok(SQLFreeHandle(SQL_HANDLE_ENV,env),SQL_HANDLE_ENV,env,"Free ENV failed"); env = nullptr;
        registry.verify_cleanup();
        set_readonly(root/W("a/notes.dtx"),false);
        fs::remove_all(root); // exclusively created test directory only
        #if defined(_WIN32)
        std::cout << "PASS: Windows x64 ODBC Driver Manager loaded development DLL through process-local registry view; two connections; read-only attributes; truthful capabilities; statement handles; diagnostics; invalid root; reconnect lifecycle; no installed driver or DSN\n";
#else
        std::cout << "PASS: unixODBC Driver Manager loaded development .so through a temporary ODBCSYSINI; two connections; read-only attributes; truthful capabilities; statement handles; diagnostics; invalid root; reconnect lifecycle; no installed driver or DSN\n";
#endif
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "FAIL: " << e.what() << '\n';
        if (stmt) SQLFreeHandle(SQL_HANDLE_STMT,stmt);
        for (auto dbc : {a,b}) if (dbc) { SQLDisconnect(dbc); SQLFreeHandle(SQL_HANDLE_DBC,dbc); }
        if (env) SQLFreeHandle(SQL_HANDLE_ENV,env);
        std::cerr << "Fixture retained: " << root.string() << '\n';
        return 1;
    }
}
