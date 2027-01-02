// @dottalk.file v1
// subsystem: cli
// layer: command
// owns: 
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

// @dottalk.usage v1
// owner: DOT|DDL
// command: DDL
// category: schema
// status: supported
// noargs: usage
// effect: mixed
// mutates: filesystem schema dbf sidecar
// usage-access: DDL USAGE
// summary:
//   Fetch schema files, validate schema files, and create DBF tables from
//   JSON schema definitions with optional seed rows and sidecar metadata.
//
// usage:
//   DDL USAGE
//   DDL FETCH <url> TO <file>
//   DDL FETCH <url> TO <file> OVERWRITE
//   DDL VALIDATE <schema.json> USING <validator.json>
//   DDL CREATE DBF <out.dbf> FROM <schema.json>
//   DDL CREATE DBF <MSDOS|DBASE|FOX26|FOXPRO|VFP|X64> <out.dbf> FROM <schema.json>
//   DDL CREATE DBF <out.dbf> FROM <schema.json> OVERWRITE
//   DDL CREATE DBF <out.dbf> FROM <schema.json> SEED CSV <path.csv>
//   DDL CREATE DBF <out.dbf> FROM <schema.json> SEED JSON|NDJSON <path>
//   DDL CREATE DBF <out.dbf> FROM <schema.json> SEED GEOJSON|GEOJSONSEQ <path>
//   DDL CREATE DBF <out.dbf> FROM <schema.json> SEED VCARD|VCARDPROP <path.vcf>
//   DDL CREATE DBF <out.dbf> FROM <schema.json> SEED GEDLINE|GEDINDI|GEDFAM|GEDCHILD <path.ged>
//   DDL CREATE DBF <out.dbf> FROM <schema.json> SEED SQLITE <db> TABLE <table>
//   DDL CREATE DBF <out.dbf> FROM <schema.json> [EMIT SIDECARS] SEED ODBC <alias> [LIMIT <n>] TABLE <table>
//   DDL CREATE DBF <out.dbf> FROM <schema.json> [EMIT SIDECARS] SEED ODBC <alias> [LIMIT <n>] QUERY <select ...>
//   DDL CREATE DBF <out.dbf> FROM <schema.json> SEED BLANK <n>
//   DDL CREATE DBF <out.dbf> FROM <schema.json> EMIT SIDECARS
//   DDL CREATE DBF <out.dbf> FROM <schema.json> WITH RULES
//   DDL DISPLAY FROM <schema.json> TO <table.dbf>
//   DDL SCHEMA FROM SQLITE <db> TABLE <table> TO <schema.json>
//   DDL SCHEMA FROM SQLITE <db> TABLE <table> TO <schema.json> OVERWRITE
//
// notes:
//   DDL with no arguments shows usage.
//   FETCH writes a schema-side file and refuses overwrite unless OVERWRITE is supplied.
//   VALIDATE parses both inputs and enforces the in-tree schema_json_v1 contract subset.
//   CREATE DBF writes a DBF file from schema field definitions.
//   A schema's "domains" list and per-field "display" objects (caption, msgid,
//   format, align, width, hidden, help, domain) are stored in the table's own
//   database (schemas/SYSDISPFLD + SYSDISPDOM) after CREATE DBF writes the
//   table; DISPLAY stores them for an existing table. Unknown keys are refused
//   by name and nothing is written until all of it validates. DESCRIBE reports
//   the stored hints with provenance (AIF-201 D2).
//   CREATE DBF defaults to the legacy MSDOS/DBASE flavor unless a flavor token is supplied.
//   CREATE DBF refuses existing output unless OVERWRITE is supplied.
//   CREATE DBF ... OVERWRITE retires the old table's indexes, LMDB envs, memo store
//   and redo journal (the ERASE list) before writing, and names each file it removes.
//   For a table outside the active DBF folder it refuses, naming the files, when a
//   same-named index lies in the shared INDEXES or LMDB roots (it may belong to
//   another table); set DBF, INDEXES and LMDB to the table's own folders first.
//   Relative schema inputs resolve under SCHEMAS.
//   Relative FETCH outputs resolve under SCHEMAS.
//   Relative CREATE DBF outputs resolve under TMP.
//   SCHEMA FROM SQLITE keeps a column's DEFAULT when it is a plain value, today
//   or now; any other is listed in the file's x-sqlite.skipped.
//   A field's "required": true and "default": <value> become REQUIRED and
//   DEFAULT rules of the new table, stored before the SEED so its rows obey
//   them; a refused seed takes them back (AIF-184 RD3). They are stored when the
//   table's database already keeps a rule catalog (SYSRULE/SYSRULEBIND), or when
//   WITH RULES is given, which makes one; otherwise a note says they were not.
//   A default is a plain value, DATE() in a D field or DATETIME() in a T field,
//   and one that does not fit its field is refused before anything is written.
//   WITH RULES goes before SEED ODBC ... QUERY.
//   EMIT SIDECARS writes companion schema, load, and index metadata files;
//   the .ddl.json carries the schema's "relations" as declared.
//   A schema's top-level "primary_key" (an array of ONE field name; x64 stores
//   one key field, never nullable) is stamped into the X64 header after the
//   rows are loaded, as SET UNIQUE FIELD <name> PRIMARY does; the next APPEND
//   mints above the loaded maximum. Any other flavor, a field that is not in
//   the schema, a nullable field or a composite key is refused before anything
//   is written. A field of "type": "AUTOINC" is an integer field that the
//   table numbers (I in VFP, N(10,0) in dBASE and FoxPro 2.6; one per table); the rows of the SEED keep their numbers and
//   the next row gets one more than the highest. VALIDATE checks the same. Keys identify rows for XWP clients
//   (docs/contracts/X64BASE_XWP_V1.md 7.7a) and ODBC SQLPrimaryKeys.
//   A relation in the schema's "relations" list with "enforce": "HARD" and this
//   table as its child becomes a foreign key (AIF-184 FK2): CREATE DBF checks
//   the seeded rows, stores the key in the table's database and prints
//   "foreign key <name>: <fields> -> <parent> (checked on every write)". A
//   seeded row that names no parent record refuses the CREATE with 23000 and
//   the new table is removed. When the parent table does not exist yet, its
//   fields are not a key, or the table has no database, the CREATE goes on and
//   says the key is NOT enforced and which FKEY ADD and FKEY ENFORCE turn it
//   on, so tables may be made in any order. OVERWRITE is refused while rows of
//   another table still refer to the table.
//   SEED CSV reports source_bytes and source_sha256 of the CSV on its OK
//   lines, and <T>.load.json source{} carries them as "bytes" and "sha256"
//   (AIF-206). SEED CSV attaches the memo store as USE does, and the CREATE
//   fails, removing what it wrote, unless IMPORTSQL FILE reached IMPORT: OK. A schema field may carry an optional
//   "source_name" (its column name in the source file); it is validated as a
//   non-empty string and copied into <T>.ddl.json fields[] (AIF-206).
//   SEED ODBC <alias> TABLE <t> | QUERY <select> (AIF-205 C1) loads from a
//   connection the ODBC command opened, through IMPORTSQL FILE ... FORMAT
//   ODBC; QUERY takes the rest of the line, so SEED ODBC comes last. There is
//   no file, so no sha256; load.json source{} records ODBC, the alias, the
//   table or query, and the driver/DBMS and masked connection string. A
//   source with no rows lands as an empty table (an empty table is data).
//   SEED CSV loads the file through IMPORTSQL FILE ... DELIM COMMA (header row,
//   typing, primary-key rules, all-or-nothing). A refused or empty seed removes
//   the new table. REJECTS is refused before anything is written (OI-087).
//
// risk:
//   reads_files: yes
//   writes_files: yes
//   writes_dbf: DDL CREATE DBF
//   writes_sidecars: when EMIT SIDECARS is supplied
//   overwrites_files: only when OVERWRITE is supplied
//   network_fetch: DDL FETCH
//   mutates_table_data: no open table mutation
//
// related:
//   CREATE
//   WORKSPACE
//   USE
//   STRUCT
//   FIELDMGR
//

#include "xbase/table_protect.hpp"
#include "cli/bulk_rows.hpp"
#include "xbase/x64_memo_slot.hpp"   // DQ-0084: type_uses_object_store
#include "cmd_importsql.hpp"
#include "cmd_ddl.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>
#include "xbase.hpp"
#include "xbase/dbf_create.hpp"
#include "xbase/field_name_policy.hpp"
#include "cli/table_companions.hpp"
#include "cli/display_catalog.hpp"
#include "cli/key_catalog.hpp"
#include "cli/display_catalog_read.hpp"
#include "cli/foreign_keys.hpp"
#include "cli/key_index.hpp"
#include "cli/append_support.hpp"
#include "cli/ddl_rules.hpp"
#include "cli/new_row.hpp"
#include "cli/row_key_plan.hpp"
#include "memo/memo_auto.hpp"   // cli_memo::memo_auto_on_use -- SEED CSV memo attach (AIF-206)
#include "security/token_crypto.hpp"   // sha256_hex_file -- SEED source identity (AIF-206)
#include "cli/ddl_schema_sqlite.hpp"    // DDL SCHEMA FROM SQLITE (AIF-206 M3 S2)

#if __has_include("cli/path_resolver.hpp") && __has_include("cli/cmd_setpath.hpp")
  #include "cli/path_resolver.hpp"
  #include "cli/cmd_setpath.hpp"
  #define HAVE_PATHS 1
#else
  #define HAVE_PATHS 0
#endif

#ifdef _WIN32
#include <windows.h>
#include <winhttp.h>
#pragma comment(lib, "winhttp.lib")
#endif

namespace fs = std::filesystem;
using nlohmann::json;
using DbfFlavor = xbase::dbf_create::Flavor;

// ---------- small helpers ---------------------------------------------------

static inline std::string up(std::string s) {
    for (auto& c : s) c = (char)std::toupper((unsigned char)c);
    return s;
}

static inline std::string trim_copy(std::string s) {
    auto is_space = [](unsigned char ch){ return std::isspace(ch) != 0; };
    s.erase(s.begin(), std::find_if(s.begin(), s.end(),
        [&](unsigned char c){ return !is_space(c); }));
    s.erase(std::find_if(s.rbegin(), s.rend(),
        [&](unsigned char c){ return !is_space(c); }).base(), s.end());
    return s;
}

static bool is_digits(const std::string& s) {
    if (s.empty()) return false;
    for (unsigned char ch : s) if (!std::isdigit(ch)) return false;
    return true;
}

static std::string read_word(std::istringstream& iss) {
    std::string w;
    iss >> w;
    return w;
}

static std::string read_pathish(std::istringstream& iss) {
    iss >> std::ws;
    if (iss.peek() == '"' || iss.peek() == '\'') {
        const char q = (char)iss.get();
        std::string out;
        char c = '\0';
        while (iss.get(c)) {
            if (c == q) break;
            out.push_back(c);
        }
        return out;
    }
    std::string w;
    iss >> w;
    return w;
}

static std::string s8(const fs::path& p) {
#if defined(_WIN32)
    auto u = p.u8string();
    return std::string(u.begin(), u.end());
#else
    return p.string();
#endif
}

static fs::path weak_can(const fs::path& p) {
    std::error_code ec;
    fs::path r = fs::weakly_canonical(p, ec);
    return ec ? p : r;
}

static bool file_exists(const fs::path& p) {
    std::error_code ec;
    return fs::exists(p, ec) && !ec && fs::is_regular_file(p, ec) && !ec;
}

static bool ensure_parent_dir(const fs::path& p) {
    std::error_code ec;
    if (!p.parent_path().empty()) fs::create_directories(p.parent_path(), ec);
    return !ec;
}

#if HAVE_PATHS
namespace paths = dottalk::paths;

static inline fs::path schemas_root() { return paths::get_slot(paths::Slot::SCHEMAS); }
static inline fs::path tmp_root()     { return paths::get_slot(paths::Slot::TMP); }
static inline fs::path dbf_root()     { return paths::get_slot(paths::Slot::DBF); }
#else
static inline fs::path schemas_root() { return fs::current_path(); }
static inline fs::path tmp_root()     { return fs::current_path(); }
static inline fs::path dbf_root()     { return fs::current_path(); }
#endif

// Resolve relative input files under SCHEMAS first, then current working directory.
static fs::path resolve_ddl_input(const std::string& raw) {
    fs::path p(raw);
    if (p.is_absolute()) return weak_can(p);

    const fs::path c1 = weak_can(schemas_root() / p);
    if (file_exists(c1)) return c1;

    const fs::path c2 = weak_can(fs::current_path() / p);
    if (file_exists(c2)) return c2;

    return c1;
}

// Relative FETCH output should land under SCHEMAS.
static fs::path resolve_ddl_fetch_output(const std::string& raw) {
    fs::path p(raw);
    if (p.is_absolute()) return weak_can(p);
    return weak_can(schemas_root() / p);
}

// Relative DBF output should land under TMP by default.
static fs::path resolve_ddl_dbf_output(const std::string& raw) {
    fs::path p(raw);
    if (p.is_absolute()) return weak_can(p);
    return weak_can(tmp_root() / p);
}

// Relative CSV inputs for seeding should try TMP, then SCHEMAS, then CWD.
static fs::path resolve_seed_csv_input(const std::string& raw) {
    fs::path p(raw);
    if (p.is_absolute()) return weak_can(p);

    const fs::path t = weak_can(tmp_root() / p);
    if (file_exists(t)) return t;

    const fs::path s = weak_can(schemas_root() / p);
    if (file_exists(s)) return s;

    const fs::path c = weak_can(fs::current_path() / p);
    if (file_exists(c)) return c;

    return t;
}

// Relative rejects files should land under TMP.
static fs::path resolve_rejects_output(const std::string& raw) {
    fs::path p(raw);
    if (p.is_absolute()) return weak_can(p);
    return weak_can(tmp_root() / p);
}

static std::string now_utc_iso() {
    using clock = std::chrono::system_clock;
    const auto t = clock::now();
    std::time_t tt = clock::to_time_t(t);
    std::tm tm{};
#if defined(_WIN32)
    gmtime_s(&tm, &tt);
#else
    gmtime_r(&tt, &tm);
#endif
    std::ostringstream os;
    os << std::put_time(&tm, "%Y-%m-%dT%H:%M:%SZ");
    return os.str();
}

static bool write_text_file(const fs::path& path, const std::string& contents) {
    if (!ensure_parent_dir(path)) return false;
    std::ofstream f(path, std::ios::binary | std::ios::trunc);
    if (!f) return false;
    f << contents;
    return (bool)f;
}

static bool copy_file_safe(const fs::path& src, const fs::path& dst) {
    std::error_code ec;
    if (!dst.parent_path().empty()) fs::create_directories(dst.parent_path(), ec);
    fs::copy_file(src, dst, fs::copy_options::overwrite_existing, ec);
    return !ec;
}

// ---------- URL fetch helpers -----------------------------------------------

#ifdef _WIN32

struct ParsedUrl {
    std::wstring host;
    std::wstring path;
    INTERNET_PORT port = 0;
    bool secure = false;
};

static bool parse_url(const std::string& url, ParsedUrl& out) {
    std::wstring wurl(url.begin(), url.end());

    URL_COMPONENTS uc{};
    wchar_t host[256]{};
    wchar_t path[2048]{};

    uc.dwStructSize = sizeof(uc);
    uc.lpszHostName = host;
    uc.dwHostNameLength = (DWORD)std::size(host);
    uc.lpszUrlPath = path;
    uc.dwUrlPathLength = (DWORD)std::size(path);

    if (!WinHttpCrackUrl(wurl.c_str(), 0, 0, &uc)) return false;

    out.host.assign(uc.lpszHostName, uc.dwHostNameLength);
    out.path.assign(uc.lpszUrlPath, uc.dwUrlPathLength);
    if (out.path.empty()) out.path = L"/";
    out.port = uc.nPort;
    out.secure = (uc.nScheme == INTERNET_SCHEME_HTTPS);
    return true;
}

static bool http_get_bytes(const std::string& url, std::vector<char>& outBytes, std::string& err) {
    ParsedUrl pu;
    if (!parse_url(url, pu)) {
        err = "invalid URL";
        return false;
    }

    HINTERNET session = WinHttpOpen(
        L"DotTalk++ DDL",
        WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
        WINHTTP_NO_PROXY_NAME,
        WINHTTP_NO_PROXY_BYPASS,
        0);

    if (!session) {
        err = "WinHttpOpen failed";
        return false;
    }

    HINTERNET connect = WinHttpConnect(session, pu.host.c_str(), pu.port, 0);
    if (!connect) {
        err = "WinHttpConnect failed";
        WinHttpCloseHandle(session);
        return false;
    }

    HINTERNET request = WinHttpOpenRequest(
        connect,
        L"GET",
        pu.path.c_str(),
        nullptr,
        WINHTTP_NO_REFERER,
        WINHTTP_DEFAULT_ACCEPT_TYPES,
        pu.secure ? WINHTTP_FLAG_SECURE : 0);

    if (!request) {
        err = "WinHttpOpenRequest failed";
        WinHttpCloseHandle(connect);
        WinHttpCloseHandle(session);
        return false;
    }

    BOOL ok = WinHttpSendRequest(
        request,
        WINHTTP_NO_ADDITIONAL_HEADERS,
        0,
        WINHTTP_NO_REQUEST_DATA,
        0,
        0,
        0);

    if (!ok) {
        err = "WinHttpSendRequest failed";
        WinHttpCloseHandle(request);
        WinHttpCloseHandle(connect);
        WinHttpCloseHandle(session);
        return false;
    }

    ok = WinHttpReceiveResponse(request, nullptr);
    if (!ok) {
        err = "WinHttpReceiveResponse failed";
        WinHttpCloseHandle(request);
        WinHttpCloseHandle(connect);
        WinHttpCloseHandle(session);
        return false;
    }

    DWORD statusCode = 0;
    DWORD statusSize = sizeof(statusCode);
    if (WinHttpQueryHeaders(
            request,
            WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
            WINHTTP_HEADER_NAME_BY_INDEX,
            &statusCode,
            &statusSize,
            WINHTTP_NO_HEADER_INDEX)) {
        if (statusCode >= 400) {
            err = "HTTP error " + std::to_string(statusCode);
            WinHttpCloseHandle(request);
            WinHttpCloseHandle(connect);
            WinHttpCloseHandle(session);
            return false;
        }
    }

    outBytes.clear();

    while (true) {
        DWORD avail = 0;
        if (!WinHttpQueryDataAvailable(request, &avail)) {
            err = "WinHttpQueryDataAvailable failed";
            WinHttpCloseHandle(request);
            WinHttpCloseHandle(connect);
            WinHttpCloseHandle(session);
            return false;
        }

        if (avail == 0) break;

        std::vector<char> buf(avail);
        DWORD read = 0;
        if (!WinHttpReadData(request, buf.data(), avail, &read)) {
            err = "WinHttpReadData failed";
            WinHttpCloseHandle(request);
            WinHttpCloseHandle(connect);
            WinHttpCloseHandle(session);
            return false;
        }

        outBytes.insert(outBytes.end(), buf.begin(), buf.begin() + read);
    }

    WinHttpCloseHandle(request);
    WinHttpCloseHandle(connect);
    WinHttpCloseHandle(session);
    return true;
}

static bool save_bytes_file(const fs::path& path, const std::vector<char>& bytes, std::string& err) {
    if (!ensure_parent_dir(path)) {
        err = "unable to create parent directory";
        return false;
    }

    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) {
        err = "unable to open output file";
        return false;
    }

    if (!bytes.empty()) out.write(bytes.data(), (std::streamsize)bytes.size());
    if (!out) {
        err = "write failed";
        return false;
    }
    return true;
}

static int ddl_fetch_url_to_file(const std::string& url,
                                 const fs::path& out_file,
                                 bool overwrite)
{
    if (url.empty()) {
        std::cout << "DDL FETCH: missing URL\n";
        return 1;
    }
    if (out_file.empty()) {
        std::cout << "DDL FETCH: missing output file\n";
        return 1;
    }
    if (!overwrite && file_exists(out_file)) {
        std::cout << "DDL FETCH: output exists (use OVERWRITE): " << s8(out_file) << "\n";
        return 1;
    }

    std::vector<char> bytes;
    std::string err;
    if (!http_get_bytes(url, bytes, err)) {
        std::cout << "DDL FETCH: " << err << "\n";
        return 1;
    }
    if (!save_bytes_file(out_file, bytes, err)) {
        std::cout << "DDL FETCH: " << err << "\n";
        return 1;
    }

    std::cout << "DDL FETCH: wrote " << bytes.size()
              << " byte(s) to " << s8(out_file) << "\n";
    return 0;
}

#else

static int ddl_fetch_url_to_file(const std::string&,
                                 const fs::path&,
                                 bool)
{
    std::cout << "DDL FETCH: URL fetch not implemented on this platform\n";
    return 1;
}

#endif

// ---------- DBF writer ------------------------------------------------------

struct FieldDef {
    std::string name;
    char        type;
    uint32_t    length;
    uint8_t     decimals;
    std::string descriptor_name;
    bool        nullable {false};   // AIF-169 P2: schema field "nullable": true
    bool        autoinc {false};    // AUTOINC plan: schema field "type": "AUTOINC", an I field
    std::string source_name;        // AIF-206: name the field had in the source file
};

static std::string ddl_flavor_name(DbfFlavor flavor) {
    return xbase::dbf_create::flavor_name(flavor);
}

static std::string default_index_engine_for_flavor(DbfFlavor flavor) {
    switch (flavor) {
        case DbfFlavor::X64: return "CDX";
        case DbfFlavor::VFP: return "CDX";
        case DbfFlavor::FOX26: return "CNX";
        case DbfFlavor::MSDOS:
        default: return "CNX";
    }
}

static std::optional<DbfFlavor> parse_dbf_flavor_token(const std::string& token) {
    const std::string u = up(token);
    if (u == "MSDOS" || u == "DBASE") return DbfFlavor::MSDOS;
    if (u == "FOX26" || u == "FOXPRO" || u == "FOXPRO26") return DbfFlavor::FOX26;
    if (u == "VFP") return DbfFlavor::VFP;
    if (u == "X64") return DbfFlavor::X64;
    return std::nullopt;
}

static uint32_t safe_len_for_type(char t, int declared_len, DbfFlavor flavor) {
    switch (t) {
        case 'C':
            if (flavor == DbfFlavor::X64) {
                return static_cast<uint32_t>(std::max(declared_len, 1));
            }
            return static_cast<uint32_t>(std::clamp(declared_len > 0 ? declared_len : 1, 1, 255));
        case 'N':
        case 'F':
            return static_cast<uint32_t>(std::clamp(declared_len > 0 ? declared_len : 1, 1, 255));
        case 'D': return 8;
        case 'L': return 1;
        case 'M': return (flavor == DbfFlavor::X64) ? 8u : 10u;
        case 'W': return 8u;   // DQ-0084 B0: x64 BLOB, the DTX object id
        case 'I': return 4;
        case 'B': return 8;
        case 'Y': return 8;
        case 'T': return 8;
        default:  return 1;
    }
}

static uint8_t safe_decimals_for_type(char t, int declared_dec) {
    if (t == 'N') return (uint8_t)std::clamp(declared_dec >= 0 ? declared_dec : 0, 0, 15);
    return 0;
}

static bool is_identifier_token(const std::string& s) {
    if (s.empty()) return false;
    for (unsigned char c : s) {
        if (std::isalnum(c) == 0 && c != '_') return false;
    }
    return true;
}

static std::string json_type_name(const json& value) {
    if (value.is_null()) return "null";
    if (value.is_boolean()) return "boolean";
    if (value.is_number_integer()) return "integer";
    if (value.is_number()) return "number";
    if (value.is_string()) return "string";
    if (value.is_array()) return "array";
    if (value.is_object()) return "object";
    return "unknown";
}

static void add_validation_error(std::vector<std::string>& errors,
                                 const std::string& path,
                                 const std::string& message) {
    errors.push_back(path + ": " + message);
}

static bool has_string_value(const json& obj,
                             const char* key,
                             const std::string& path,
                             std::vector<std::string>& errors) {
    if (!obj.contains(key)) {
        add_validation_error(errors, path + "." + key, "required property is missing");
        return false;
    }
    if (!obj[key].is_string()) {
        add_validation_error(errors, path + "." + key,
                             "expected string, got " + json_type_name(obj[key]));
        return false;
    }
    return true;
}

static bool string_in_set(const std::string& value,
                          std::initializer_list<const char*> allowed) {
    for (const char* item : allowed) {
        if (value == item) return true;
    }
    return false;
}

static void validate_enum_string(const json& obj,
                                 const char* key,
                                 const std::string& path,
                                 std::initializer_list<const char*> allowed,
                                 std::vector<std::string>& errors) {
    if (!has_string_value(obj, key, path, errors)) return;
    if (!string_in_set(obj[key].get<std::string>(), allowed)) {
        add_validation_error(errors, path + "." + key, "value is outside the allowed enum");
    }
}

static bool validate_optional_integer_range(const json& obj,
                                            const char* key,
                                            const std::string& path,
                                            int min_value,
                                            int max_value,
                                            std::vector<std::string>& errors) {
    if (!obj.contains(key)) return true;
    if (!obj[key].is_number_integer()) {
        add_validation_error(errors, path + "." + key,
                             "expected integer, got " + json_type_name(obj[key]));
        return false;
    }
    const int value = obj[key].get<int>();
    if (value < min_value || value > max_value) {
        add_validation_error(errors, path + "." + key,
                             "integer is outside the allowed range");
        return false;
    }
    return true;
}

static bool validate_schema_v1_contract(const json& schema,
                                        const json& validator,
                                        std::vector<std::string>& errors) {
    if (!validator.is_object()) {
        add_validation_error(errors, "validator", "expected JSON object");
        return false;
    }
    if (!validator.contains("$id") ||
        !validator["$id"].is_string() ||
        validator["$id"].get<std::string>().find("schema_json_v1.schema.json") == std::string::npos) {
        add_validation_error(errors, "validator.$id",
                             "expected DotTalk++ schema_json_v1 validator");
    }
    if (!validator.contains("properties") ||
        !validator["properties"].is_object() ||
        !validator["properties"].contains("fields")) {
        add_validation_error(errors, "validator.properties.fields",
                             "validator does not expose the fields contract");
    }

    if (!schema.is_object()) {
        add_validation_error(errors, "$", "expected JSON object");
        return errors.empty();
    }

    for (const char* key : {"version", "name", "encoding", "date_policy",
                            "null_policy", "logical_policy", "fields"}) {
        if (!schema.contains(key)) {
            add_validation_error(errors, std::string("$.") + key,
                                 "required property is missing");
        }
    }

    if (schema.contains("version")) {
        if (!schema["version"].is_string()) {
            add_validation_error(errors, "$.version",
                                 "expected string, got " + json_type_name(schema["version"]));
        } else if (schema["version"].get<std::string>() != "1.0") {
            add_validation_error(errors, "$.version", "expected const value 1.0");
        }
    }
    if (schema.contains("name") && has_string_value(schema, "name", "$", errors) &&
        !is_identifier_token(schema["name"].get<std::string>())) {
        add_validation_error(errors, "$.name", "expected identifier token [A-Za-z0-9_]+");
    }
    if (schema.contains("encoding")) {
        (void)has_string_value(schema, "encoding", "$", errors);
    }
    if (schema.contains("date_policy")) {
        validate_enum_string(schema, "date_policy", "$", {"ISO", "FOX"}, errors);
    }
    if (schema.contains("null_policy")) {
        validate_enum_string(schema, "null_policy", "$",
                             {"EMPTY_AS_EMPTY", "EMPTY_AS_NULL"}, errors);
    }
    if (schema.contains("logical_policy")) {
        validate_enum_string(schema, "logical_policy", "$", {"TF", "ZERO_ONE"}, errors);
    }

    std::set<std::string> field_names;
    if (schema.contains("fields")) {
        const json& fields = schema["fields"];
        int autoinc_fields = 0;
        if (!fields.is_array()) {
            add_validation_error(errors, "$.fields",
                                 "expected array, got " + json_type_name(fields));
        } else if (fields.empty()) {
            add_validation_error(errors, "$.fields", "must contain at least one field");
        } else {
            for (std::size_t i = 0; i < fields.size(); ++i) {
                const std::string path = "$.fields[" + std::to_string(i) + "]";
                const json& fld = fields[i];
                if (!fld.is_object()) {
                    add_validation_error(errors, path,
                                         "expected object, got " + json_type_name(fld));
                    continue;
                }
                const bool has_name = has_string_value(fld, "name", path, errors);
                const bool has_type = has_string_value(fld, "type", path, errors);
                std::string name;
                if (has_name) {
                    name = fld["name"].get<std::string>();
                    if (!is_identifier_token(name)) {
                        add_validation_error(errors, path + ".name",
                                             "expected identifier token [A-Za-z0-9_]+");
                    }
                    const std::string key = up(name);
                    if (!field_names.insert(key).second) {
                        add_validation_error(errors, path + ".name",
                                             "duplicate field name");
                    }
                }
                char type = '\0';
                if (has_type) {
                    const std::string ty = fld["type"].get<std::string>();
                    if (ty == "BLOB") {
                        type = 'W';   // DQ-0084 B3 (ruling B-m): "BLOB" is the alias of W
                    } else if (ty == "AUTOINC") {
                        type = 'I';   // AUTOINC plan, ruling A-a: an I field the table numbers
                        if (++autoinc_fields > 1)
                            add_validation_error(errors, path + ".type", "a table has one AUTOINC field");
                        if (fld.contains("nullable") && fld["nullable"].is_boolean() && fld["nullable"].get<bool>())
                            add_validation_error(errors, path + ".nullable", "an AUTOINC field may not be nullable");
                    } else if (ty.size() != 1 ||
                        !string_in_set(ty, {"C", "N", "F", "D", "L", "M", "I", "B", "Y", "T", "W"})) {
                        add_validation_error(errors, path + ".type",
                                             "value is outside the allowed field type enum");
                    } else {
                        type = ty[0];
                    }
                }
                validate_optional_integer_range(fld, "length", path, 1, 2147483647, errors);
                validate_optional_integer_range(fld, "decimals", path, 0, 15, errors);
                if (type == 'C' || type == 'N' || type == 'F') {
                    if (!fld.contains("length")) {
                        add_validation_error(errors, path + ".length",
                                             "required for C/N/F fields");
                    }
                }
                if (type == 'D' && fld.contains("length") &&
                    fld["length"].is_number_integer() && fld["length"].get<int>() != 8) {
                    add_validation_error(errors, path + ".length",
                                         "D fields must have length 8 when length is supplied");
                }
                if ((type == 'N' || type == 'F') &&
                    fld.contains("length") && fld.contains("decimals") &&
                    fld["length"].is_number_integer() && fld["decimals"].is_number_integer() &&
                    fld["decimals"].get<int>() > fld["length"].get<int>()) {
                    add_validation_error(errors, path + ".decimals",
                                         "decimal count exceeds field length");
                }
                if ((type == 'L' || type == 'M') && fld.contains("decimals")) {
                    add_validation_error(errors, path + ".decimals",
                                         "not valid for L/M fields");
                }
                if (fld.contains("nullable") && !fld["nullable"].is_boolean()) {
                    add_validation_error(errors, path + ".nullable",
                                         "expected boolean, got " +
                                             json_type_name(fld["nullable"]));
                }
                cli_ddl::check_field_rules(fld, type, [&](const std::string& key, const std::string& why) {
                    add_validation_error(errors, path + "." + key, why);
                });
                // AIF-206: optional original column name from the source file.
                if (fld.contains("source_name")) {
                    if (!fld["source_name"].is_string()) {
                        add_validation_error(errors, path + ".source_name",
                                             "expected string, got " +
                                                 json_type_name(fld["source_name"]));
                    } else if (fld["source_name"].get<std::string>().empty()) {
                        add_validation_error(errors, path + ".source_name",
                                             "must not be empty when supplied");
                    }
                }
            }
        }
    }

    if (schema.contains("indexes")) {
        const json& indexes = schema["indexes"];
        if (!indexes.is_array()) {
            add_validation_error(errors, "$.indexes",
                                 "expected array, got " + json_type_name(indexes));
        } else {
            for (std::size_t i = 0; i < indexes.size(); ++i) {
                const std::string path = "$.indexes[" + std::to_string(i) + "]";
                const json& idx = indexes[i];
                if (!idx.is_object()) {
                    add_validation_error(errors, path,
                                         "expected object, got " + json_type_name(idx));
                    continue;
                }
                if (has_string_value(idx, "name", path, errors) &&
                    !is_identifier_token(idx["name"].get<std::string>())) {
                    add_validation_error(errors, path + ".name",
                                         "expected identifier token [A-Za-z0-9_]+");
                }
                validate_enum_string(idx, "engine", path,
                                     {"DBF", "INX", "CNX", "CDX", "LMDB", "SQLite"}, errors);
                if (!idx.contains("order")) {
                    add_validation_error(errors, path + ".order",
                                         "required property is missing");
                } else if (!idx["order"].is_array()) {
                    add_validation_error(errors, path + ".order",
                                         "expected array, got " + json_type_name(idx["order"]));
                } else if (idx["order"].empty()) {
                    add_validation_error(errors, path + ".order",
                                         "must contain at least one field reference");
                } else {
                    for (std::size_t j = 0; j < idx["order"].size(); ++j) {
                        const std::string opath = path + ".order[" + std::to_string(j) + "]";
                        if (!idx["order"][j].is_string()) {
                            add_validation_error(errors, opath,
                                                 "expected string, got " + json_type_name(idx["order"][j]));
                            continue;
                        }
                        const std::string ref = up(idx["order"][j].get<std::string>());
                        if (!field_names.empty() && field_names.find(ref) == field_names.end()) {
                            add_validation_error(errors, opath,
                                                 "field reference is not declared in $.fields");
                        }
                    }
                }
            }
        }
    }

    // "primary_key" (2026-12-17, owner card "Primary keys, declared in DDL"):
    // the SQL shape, an array of field names. DQ-0149 K1 (2026-12-23 PT): 1 to
    // 15 fields, in key order. Each must be declared, appear once, not be
    // nullable and not be a memo/general/picture/blob; the parts' lengths plus
    // one byte each may total at most 511 (ruling K-i, the LMDB key limit).
    if (schema.contains("primary_key")) {
        const json& pk = schema["primary_key"];
        if (!pk.is_array()) {
            add_validation_error(errors, "$.primary_key",
                                 "expected array, got " + json_type_name(pk));
        } else if (pk.empty()) {
            add_validation_error(errors, "$.primary_key", "expected at least one field name");
        } else if (pk.size() > 15) {
            add_validation_error(errors, "$.primary_key",
                                 "a primary key may have at most 15 fields; this one has " +
                                     std::to_string(pk.size()));
        } else {
            std::set<std::string> seen;
            unsigned long long key_bytes = 0;
            for (std::size_t k = 0; k < pk.size(); ++k) {
                const std::string kpath = "$.primary_key[" + std::to_string(k) + "]";
                if (!pk[k].is_string() || pk[k].get<std::string>().empty()) {
                    add_validation_error(errors, kpath, "expected a field name");
                    continue;
                }
                const std::string ref = up(pk[k].get<std::string>());
                if (!seen.insert(ref).second) {
                    add_validation_error(errors, kpath, "field is named twice in the primary key");
                    continue;
                }
                if (!field_names.empty() && field_names.find(ref) == field_names.end()) {
                    add_validation_error(errors, kpath,
                                         "field reference is not declared in $.fields");
                }
                if (schema.contains("fields") && schema["fields"].is_array()) {
                    for (const auto& fld : schema["fields"]) {
                        if (!fld.is_object() || !fld.contains("name") || !fld["name"].is_string()) continue;
                        if (up(fld["name"].get<std::string>()) != ref) continue;
                        if (fld.contains("nullable") && fld["nullable"].is_boolean() &&
                            fld["nullable"].get<bool>()) {
                            add_validation_error(errors, kpath,
                                                 "a primary key field may not be nullable");
                        }
                        if (pk.size() >= 2) {
                            const std::string ft = (fld.contains("type") && fld["type"].is_string())
                                                       ? up(fld["type"].get<std::string>()) : std::string();
                            if (ft == "M" || ft == "G" || ft == "P" || ft == "W" || ft == "B" ||
                                ft == "MEMO" || ft == "BLOB" || ft == "GENERAL" || ft == "PICTURE") {
                                add_validation_error(errors, kpath,
                                                     "a memo, general, picture or blob field cannot be part of a key");
                            }
                            if (fld.contains("length") && fld["length"].is_number_unsigned())
                                key_bytes += fld["length"].get<unsigned long long>() + 1ull;
                        }
                    }
                }
            }
            if (pk.size() >= 2 && key_bytes > 511ull) {
                add_validation_error(errors, "$.primary_key",
                                     "the key's fields are too long together: " +
                                         std::to_string(key_bytes) +
                                         " bytes (each length plus one), at most 511");
            }
        }
    }

    // "keys" (DQ-0149 K1, second part, 2026-12-23 PT): UNIQUE keys over 1..15
    // fields, stored in the table's own database (SYSKEY + SYSKEYFLD) by
    // CREATE; declared, not enforced until K3. Each key: "name" (identifier,
    // at most 32, not PK_*, once per schema), "fields" (declared, once each,
    // no memo/general/picture/blob, lengths plus one each at most 511).
    // Indexes marked "unique": true stay metadata only (K5 turns those into keys).
    if (schema.contains("keys")) {
        const json& keys = schema["keys"];
        if (!keys.is_array()) {
            add_validation_error(errors, "$.keys", "expected array, got " + json_type_name(keys));
        } else {
            std::set<std::string> names;
            for (std::size_t i = 0; i < keys.size(); ++i) {
                const std::string path = "$.keys[" + std::to_string(i) + "]";
                const json& k = keys[i];
                if (!k.is_object()) {
                    add_validation_error(errors, path, "expected object, got " + json_type_name(k));
                    continue;
                }
                for (auto it = k.begin(); it != k.end(); ++it) {
                    if (it.key() != "name" && it.key() != "fields" && it.key() != "description") {
                        add_validation_error(errors, path + "." + it.key(), "unknown key property");
                    }
                }
                if (!k.contains("name") || !k["name"].is_string() || k["name"].get<std::string>().empty()) {
                    add_validation_error(errors, path + ".name", "required property is missing");
                } else {
                    const std::string nm = up(k["name"].get<std::string>());
                    if (!is_identifier_token(nm) || nm.size() > 32 ||
                        std::isdigit(static_cast<unsigned char>(nm[0]))) {
                        add_validation_error(errors, path + ".name",
                                             "expected 1..32 letters, digits or _, not starting with a digit");
                    } else if (nm.rfind("PK_", 0) == 0) {
                        add_validation_error(errors, path + ".name",
                                             "names starting PK_ are kept for the primary key");
                    } else if (!names.insert(nm).second) {
                        add_validation_error(errors, path + ".name", "key name is declared twice");
                    }
                }
                if (!k.contains("fields") || !k["fields"].is_array()) {
                    add_validation_error(errors, path + ".fields", "expected an array of field names");
                    continue;
                }
                const json& kf = k["fields"];
                if (kf.empty()) {
                    add_validation_error(errors, path + ".fields", "expected at least one field name");
                    continue;
                }
                if (kf.size() > 15) {
                    add_validation_error(errors, path + ".fields",
                                         "a key may have at most 15 fields; this one has " +
                                             std::to_string(kf.size()));
                    continue;
                }
                std::set<std::string> seen;
                unsigned long long key_bytes = 0;
                for (std::size_t j = 0; j < kf.size(); ++j) {
                    const std::string fpath = path + ".fields[" + std::to_string(j) + "]";
                    if (!kf[j].is_string() || kf[j].get<std::string>().empty()) {
                        add_validation_error(errors, fpath, "expected a field name");
                        continue;
                    }
                    const std::string ref = up(kf[j].get<std::string>());
                    if (!seen.insert(ref).second) {
                        add_validation_error(errors, fpath, "field is named twice in the key");
                        continue;
                    }
                    if (!field_names.empty() && field_names.find(ref) == field_names.end()) {
                        add_validation_error(errors, fpath, "field reference is not declared in $.fields");
                    }
                    if (schema.contains("fields") && schema["fields"].is_array()) {
                        for (const auto& fld : schema["fields"]) {
                            if (!fld.is_object() || !fld.contains("name") || !fld["name"].is_string()) continue;
                            if (up(fld["name"].get<std::string>()) != ref) continue;
                            const std::string ft = (fld.contains("type") && fld["type"].is_string())
                                                       ? up(fld["type"].get<std::string>()) : std::string();
                            if (ft == "M" || ft == "G" || ft == "P" || ft == "W" || ft == "B" ||
                                ft == "MEMO" || ft == "BLOB" || ft == "GENERAL" || ft == "PICTURE") {
                                add_validation_error(errors, fpath,
                                                     "a memo, general, picture or blob field cannot be part of a key");
                            }
                            if (fld.contains("length") && fld["length"].is_number_unsigned())
                                key_bytes += fld["length"].get<unsigned long long>() + 1ull;
                        }
                    }
                }
                if (key_bytes > 511ull) {
                    add_validation_error(errors, path + ".fields",
                                         "the key's fields are too long together: " +
                                             std::to_string(key_bytes) +
                                             " bytes (each length plus one), at most 511");
                }
            }
        }
    }

    if (schema.contains("relations")) {
        const json& relations = schema["relations"];
        if (!relations.is_array()) {
            add_validation_error(errors, "$.relations",
                                 "expected array, got " + json_type_name(relations));
        } else {
            for (std::size_t i = 0; i < relations.size(); ++i) {
                const std::string path = "$.relations[" + std::to_string(i) + "]";
                const json& rel = relations[i];
                if (!rel.is_object()) {
                    add_validation_error(errors, path,
                                         "expected object, got " + json_type_name(rel));
                    continue;
                }
                (void)has_string_value(rel, "name", path, errors);
                (void)has_string_value(rel, "parent_table", path, errors);
                (void)has_string_value(rel, "child_table", path, errors);
                validate_enum_string(rel, "cardinality", path,
                                     {"1:1", "1:N", "N:1", "N:N"}, errors);
                if (!rel.contains("on")) {
                    add_validation_error(errors, path + ".on",
                                         "required property is missing");
                } else if (!rel["on"].is_array() || rel["on"].empty()) {
                    add_validation_error(errors, path + ".on",
                                         "expected non-empty array");
                } else {
                    for (std::size_t j = 0; j < rel["on"].size(); ++j) {
                        const std::string on_path = path + ".on[" + std::to_string(j) + "]";
                        const json& pair = rel["on"][j];
                        if (!pair.is_object()) {
                            add_validation_error(errors, on_path,
                                                 "expected object, got " + json_type_name(pair));
                            continue;
                        }
                        (void)has_string_value(pair, "parent", on_path, errors);
                        (void)has_string_value(pair, "child", on_path, errors);
                    }
                }
            }
        }
    }

    return errors.empty();
}

static std::string descriptor_token_for(const std::string& name) {
    std::string out = name;
    if (out.size() > 10) out.resize(10);
    return up(out);
}

static void apply_descriptor_policy(std::vector<FieldDef>& fields, DbfFlavor flavor) {
    if (flavor == DbfFlavor::X64) {
        std::vector<std::string> names;
        names.reserve(fields.size());
        for (const auto& f : fields) names.push_back(f.name);
        const auto plans = xbase::field_name_policy::plan_x64_unique_fallback(names);
        for (std::size_t i = 0; i < fields.size(); ++i) {
            fields[i].descriptor_name = plans[i].descriptor_name;
        }
        return;
    }

    std::set<std::string> seen;
    for (auto& f : fields) {
        f.descriptor_name = f.name.substr(0, 10);
        const std::string token = descriptor_token_for(f.descriptor_name);
        if (!seen.insert(token).second) {
            throw std::runtime_error(
                "schema creates duplicate 10-byte DBF descriptor token: " + token);
        }
    }
}

static std::vector<FieldDef> parse_fields_from_schema(const fs::path& schema_path,
                                                      DbfFlavor flavor) {
    std::ifstream f(schema_path);
    if (!f) throw std::runtime_error("cannot open schema: " + s8(schema_path));

    json j = json::parse(f, nullptr, true, true);

    if (!j.contains("fields") || !j["fields"].is_array())
        throw std::runtime_error("schema missing 'fields' array");

    std::vector<FieldDef> out;
    out.reserve(j["fields"].size());

    for (const auto& fld : j["fields"]) {
        if (!fld.contains("name") || !fld.contains("type")) continue;

        const std::string name = fld["name"].get<std::string>();
        const std::string ty   = fld["type"].get<std::string>();
        // DQ-0084 B3: "BLOB" is the alias of W (its first letter is not its type).
        const char t = ty.empty() ? 'C'
                     : (ty == "BLOB" || ty == "blob") ? 'W'
                     : up(ty) == "AUTOINC" ? 'I'
                     : (char)std::toupper((unsigned char)ty[0]);

        const int len = fld.contains("length")   ? fld["length"].get<int>()   : 0;
        const int dec = fld.contains("decimals") ? fld["decimals"].get<int>() : 0;

        FieldDef d;
        d.name     = name;
        d.autoinc  = up(ty) == "AUTOINC";
        if (d.autoinc && flavor == DbfFlavor::X64) {
            throw std::runtime_error("field '" + name + "' is AUTOINC, and an X64 table numbers its primary key:"
                " use type I and \"primary_key\": [\"" + name + "\"]; nothing was written");
        }
        // Classic has no integer type, so its AUTOINC field is N(10,0).
        const bool classic_autoinc = d.autoinc && flavor != DbfFlavor::VFP;
        d.type     = classic_autoinc ? 'N' : xbase::dbf_create::supports_type_now(t, flavor) ? t : '\0';
        if (d.type == '\0') {
            throw std::runtime_error(
                "field '" + name + "' type '" + std::string(1, t) +
                "' is not supported by " + ddl_flavor_name(flavor));
        }
        d.length   = safe_len_for_type(d.type, classic_autoinc ? 10 : len, flavor);
        d.decimals = safe_decimals_for_type(d.type, classic_autoinc ? 0 : dec);

        if (d.type == 'D') { d.length = 8;  d.decimals = 0; }
        if (d.type == 'L') { d.length = 1;  d.decimals = 0; }
        if (d.type == 'M') { d.length = (flavor == DbfFlavor::X64) ? 8u : 10u; d.decimals = 0; }
        if (d.type == 'W') { d.length = 8;  d.decimals = 0; }   // DQ-0084 B0
        if (d.type == 'I') { d.length = 4;  d.decimals = 0; }
        if (d.type == 'B') { d.length = 8;  d.decimals = 0; }
        if (d.type == 'Y') { d.length = 8;  d.decimals = 4; }
        if (d.type == 'T') { d.length = 8;  d.decimals = 0; }
        if ((d.type == 'N' || d.type == 'F') && d.decimals > d.length) {
            throw std::runtime_error("field '" + name + "' decimal count exceeds length");
        }

        // AIF-169 P2: "nullable": true declares the field NULL, as CREATE's
        // `... NULL` does. Only VFP and X64 tables can store a NULL; the x32
        // flavors refuse rather than silently create a field that cannot hold
        // what the schema says it may.
        if (fld.contains("nullable") && fld["nullable"].is_boolean() &&
            fld["nullable"].get<bool>()) {
            if (flavor != DbfFlavor::VFP && flavor != DbfFlavor::X64) {
                throw std::runtime_error(
                    "field '" + name + "' is declared nullable, but a " +
                    ddl_flavor_name(flavor) + " table cannot store NULL");
            }
            d.nullable = true;
        }

        // AIF-206 (data formats): "source_name" is the column name the field
        // had in the file it was loaded from (a long or non-identifier header
        // such as "Customer Name"). The engine stores it in the sidecars so an
        // export can put the original header back; it does not change the
        // DBF field name.
        if (fld.contains("source_name") && fld["source_name"].is_string()) {
            d.source_name = fld["source_name"].get<std::string>();
        }

        out.push_back(d);
    }

    if (std::count_if(out.begin(), out.end(), [](const FieldDef& d) { return d.autoinc; }) > 1 ||
        std::any_of(out.begin(), out.end(), [](const FieldDef& d) { return d.autoinc && d.nullable; }))
        throw std::runtime_error("a table has one AUTOINC field, and it may not be nullable; nothing was written");
    if (out.empty()) out.push_back(FieldDef{"_STUB", 'C', 1, 0, {}, false});
    apply_descriptor_policy(out, flavor);
    return out;
}

static std::vector<xbase::dbf_create::FieldSpec> to_field_specs(const std::vector<FieldDef>& fields) {
    std::vector<xbase::dbf_create::FieldSpec> specs;
    specs.reserve(fields.size());
    for (const auto& f : fields) {
        xbase::dbf_create::FieldSpec spec;
        spec.name = f.name;
        spec.type = f.type;
        spec.len = f.length;
        spec.dec = f.decimals;
        spec.descriptor_name = f.descriptor_name;
        spec.nullable = f.nullable;
        specs.push_back(std::move(spec));
    }
    return specs;
}

// The schema's "relations" array exactly as written (VALIDATE checks its
// shape). Empty array when the schema declares none.
static json load_schema_relation_declarations(const fs::path& schema_path) {
    std::ifstream f(schema_path);
    if (!f) throw std::runtime_error("cannot open schema: " + s8(schema_path));
    json j = json::parse(f, nullptr, true, true);
    if (j.contains("relations") && j["relations"].is_array()) return j["relations"];
    return json::array();
}

// The schema's declared primary key field, or "" when it declares none.
// Throws on a shape VALIDATE would refuse, so CREATE never writes a table
// whose key it then cannot stamp.
static std::vector<std::string> load_schema_primary_key(const fs::path& schema_path) {
    std::ifstream f(schema_path);
    if (!f) throw std::runtime_error("cannot open schema: " + s8(schema_path));
    json j = json::parse(f, nullptr, true, true);
    if (!j.contains("primary_key")) return {};
    const json& pk = j["primary_key"];
    // DQ-0149 K1: 1 to 15 field names, in key order.
    if (!pk.is_array() || pk.empty() || pk.size() > 15)
        throw std::runtime_error("schema 'primary_key' must be an array of 1 to 15 field names; "
                                 "run DDL VALIDATE for detail");
    std::vector<std::string> out;
    for (const auto& e : pk) {
        if (!e.is_string() || e.get<std::string>().empty())
            throw std::runtime_error("schema 'primary_key' must hold field names; "
                                     "run DDL VALIDATE for detail");
        out.push_back(e.get<std::string>());
    }
    return out;
}

static json load_schema_index_declarations(const fs::path& schema_path,
                                           DbfFlavor flavor) {
    std::ifstream f(schema_path);
    if (!f) throw std::runtime_error("cannot open schema: " + s8(schema_path));

    json j = json::parse(f, nullptr, true, true);
    json out = json::array();
    if (!j.contains("indexes") || !j["indexes"].is_array()) return out;

    for (const auto& item : j["indexes"]) {
        if (!item.is_object()) continue;
        json idx = item;
        if (!idx.contains("engine")) {
            idx["engine"] = default_index_engine_for_flavor(flavor);
        }
        idx["status"] = "metadata_only";
        idx["physical_index_built"] = false;
        out.push_back(std::move(idx));
    }
    return out;
}

static void write_empty_dbf(const fs::path& out_dbf,
                            const std::vector<FieldDef>& fields,
                            DbfFlavor flavor)
{
    if (!ensure_parent_dir(out_dbf))
        throw std::runtime_error("cannot create parent directory for: " + s8(out_dbf));

    std::string err;
    if (!xbase::dbf_create::create_dbf(s8(out_dbf), to_field_specs(fields), flavor, err)) {
        throw std::runtime_error(err.empty() ? ("cannot write: " + s8(out_dbf)) : err);
    }
}

static void append_blank_records(const fs::path& out_dbf,
                                 uint32_t count)
{
    if (count == 0) return;

    xbase::DbArea area;
    area.open(s8(out_dbf));
    // AIF-184 RD3: a table whose schema declares REQUIRED or DEFAULT gets its
    // blank rows as APPEND n gives them (defaults filled, REQUIRED refused).
    if (dottalk::newrow::Rules::load(area).any()) {
        const bool ok = dottalk_append_many_raw(area, count);
        area.close();
        if (!ok) throw std::runtime_error("the blank rows were refused");
        return;
    }
    // Bulk-write lane PR 3 (2026-12-14 PT): blank rows through the one row
    // writer (cli/bulk_rows.hpp), the bytes appendBlank() writes, in chunks.
    {
        cli::bulk::RowSink sink(area, cli::bulk::Options{});
        if (!sink.ok()) throw std::runtime_error("failed to append blank record");
        for (uint32_t i = 0; i < count; ++i) {
            if (!sink.stage() || !sink.commit()) {
                (void)sink.finish();
                throw std::runtime_error("failed to append blank record");
            }
        }
        if (!sink.finish()) throw std::runtime_error("failed to append blank record");
    }
    area.close();
}

// ---------- command core ----------------------------------------------------

static int ddl_validate_schema_v1(const fs::path& schema, const fs::path& validator) {
    if (!file_exists(schema)) {
        std::cout << "DDL VALIDATE: schema file not found: " << s8(schema) << "\n";
        return 1;
    }
    if (!file_exists(validator)) {
        std::cout << "DDL VALIDATE: validator file not found: " << s8(validator) << "\n";
        return 1;
    }

    json schema_json;
    json validator_json;
    try {
        std::ifstream sf(schema);
        schema_json = json::parse(sf, nullptr, true, true);
    } catch (const std::exception& ex) {
        std::cout << "DDL VALIDATE: schema parse failed: " << ex.what() << "\n";
        return 1;
    }
    try {
        std::ifstream vf(validator);
        validator_json = json::parse(vf, nullptr, true, true);
    } catch (const std::exception& ex) {
        std::cout << "DDL VALIDATE: validator parse failed: " << ex.what() << "\n";
        return 1;
    }

    std::vector<std::string> errors;
    bool ok = validate_schema_v1_contract(schema_json, validator_json, errors);
    // Display hints (AIF-201 D2) are checked with the writer's own rules, so a
    // misspelled key fails here before DDL CREATE / DISPLAY would refuse it.
    if (!dottalk::display::check_schema_display(schema_json, errors)) ok = false;
    if (!ok) {
        std::cout << "DDL VALIDATE: FAILED\n";
        std::cout << "  schema    = " << s8(schema) << "\n";
        std::cout << "  validator = " << s8(validator) << "\n";
        std::cout << "  errors    = " << errors.size() << "\n";
        for (const auto& err : errors) {
            std::cout << "  - " << err << "\n";
        }
        return 1;
    }

    std::cout << "DDL VALIDATE: OK\n";
    std::cout << "  schema    = " << s8(schema) << "\n";
    std::cout << "  validator = " << s8(validator) << "\n";
    std::cout << "  contract  = schema_json_v1\n";
    return 0;
}

static int ddl_apply_display(const fs::path& dbf, const fs::path& schema, const char* who);
static int ddl_apply_keys(const fs::path& dbf, const fs::path& schema, const char* who);
static std::string ddl_seed_key_repeat(const fs::path& dbf, const fs::path& schema);
static std::string ddl_foreign_keys(const fs::path& dbf, const fs::path& schema, const json& relations,
                                    std::vector<dottalk::fkeys::FKeyDef>& out, std::vector<std::string>& notes);
static int ddl_store_foreign_keys(const fs::path& dbf, const std::vector<dottalk::fkeys::FKeyDef>& keys,
                                  const std::vector<std::string>& notes);

static int ddl_create_dbf_real(
    const fs::path&    out_dbf,
    const fs::path&    schema,
    DbfFlavor          flavor,
    bool               overwrite,
    const fs::path&    seed_csv,
    const std::string& seed_format,     // "CSV", "JSON", "NDJSON", "GEOJSON", "GEOJSONSEQ", "VCARD", "VCARDPROP", "GED*" or "SQLITE TABLE t"
    uint32_t           seed_blank,
    const fs::path&    rejects_csv,
    bool               emit_sidecars,
    bool               with_rules)
{
    if (!file_exists(schema)) {
        std::cout << "DDL CREATE DBF: schema file not found: " << s8(schema) << "\n";
        return 1;
    }
    if (!overwrite && file_exists(out_dbf)) {
        std::cout << "DDL CREATE DBF: output exists (use OVERWRITE): " << s8(out_dbf) << "\n";
        return 1;
    }

    std::vector<FieldDef> fields;
    json declared_indexes = json::array();
    json declared_relations = json::array();
    std::vector<std::string> declared_pk_parts;   // DQ-0149 K1: key order
    std::string declared_pk;                      // the parts joined, for messages
    try {
        fields = parse_fields_from_schema(schema, flavor);
        declared_indexes = load_schema_index_declarations(schema, flavor);
        declared_relations = load_schema_relation_declarations(schema);
        declared_pk_parts = load_schema_primary_key(schema);
        for (const auto& p : declared_pk_parts) declared_pk += (declared_pk.empty() ? "" : ", ") + p;
    } catch (const std::exception& ex) {
        std::cout << "DDL CREATE DBF: " << ex.what() << "\n";
        return 1;
    }

    // The declared key travels with the table (R142): it is stamped in the x64
    // header after the rows are in. A flavor with nowhere to put it would turn
    // a constraint into a convention in silence, so that is refused, as is a
    // key on a field that is not there or may be NULL. All before any write.
    std::vector<int> pk_fields1;   // DQ-0149 K1: 1-based, in key order
    if (!declared_pk_parts.empty()) {
        if (flavor != DbfFlavor::X64) {
            std::cout << "DDL CREATE DBF: REFUSED -- the schema declares primary_key "
                      << declared_pk << ", and only an X64 table can store a primary key; "
                      << ddl_flavor_name(flavor) << " has nowhere to record it. Nothing was written.\n";
            return 1;
        }
        for (const auto& part : declared_pk_parts) {
            int f1 = 0;
            for (std::size_t i = 0; i < fields.size(); ++i) {
                if (up(fields[i].name) == up(part)) { f1 = static_cast<int>(i) + 1; break; }
            }
            if (f1 == 0) {
                std::cout << "DDL CREATE DBF: REFUSED -- primary_key " << part
                          << " is not a field of this schema. Nothing was written.\n";
                return 1;
            }
            if (fields[f1 - 1].nullable) {
                std::cout << "DDL CREATE DBF: REFUSED -- primary_key " << part
                          << " is declared nullable; a primary key field may not be. Nothing was written.\n";
                return 1;
            }
            if (std::find(pk_fields1.begin(), pk_fields1.end(), f1) != pk_fields1.end()) {
                std::cout << "DDL CREATE DBF: REFUSED -- primary_key names " << part
                          << " twice. Nothing was written.\n";
                return 1;
            }
            pk_fields1.push_back(f1);
        }
    }

    // AIF-184 FK2: a table other rows still refer to is not replaced.
    if (overwrite) {
        dottalk::fkeys::HoldsPtr holds;
        std::string why;
        if (dottalk::fkeys::check_table_removed(out_dbf, holds, why) != dottalk::fkeys::Verdict::Ok) {
            std::cout << "DDL CREATE DBF: REFUSED -- " << why << ".\n";
            return 1;
        }
    }

    // AIF-184 RD3: decided here, before the old table is touched.
    cli_ddl::SchemaRules schema_rules;
    {
        std::string why;
        if (!schema_rules.plan(out_dbf, schema, declared_pk_parts.size() == 1 ? declared_pk : std::string(),
                               with_rules,
                               [&](const fs::path& p) { write_empty_dbf(p, fields, flavor); }, why)) {
            std::cout << "DDL CREATE DBF: REFUSED -- " << why << ". Nothing was written.\n";
            return 1;
        }
    }

    // OVERWRITE REPLACES THE TABLE, SO IT RETIRES WHAT WAS BUILT FROM THE OLD
    // ONE (2026-12-08, Chinook finding F5). Before this, the old CDX and its
    // LMDB env stayed in the INDEXES/LMDB roots; USE auto-attached them to the
    // new table, imports did not touch them, and a SQLSEL CDX-seek join read
    // 45 stale keys over 59 records and answered wrongly without a warning.
    // The same list ERASE uses (cli/table_companions.hpp), minus the DBF being
    // rewritten and a hand-written <stem>.schema.json. Done after the schema
    // parsed (a bad schema changes nothing) and before the DBF is written: a
    // companion that cannot be removed refuses the CREATE with nothing written.
    // Without OVERWRITE nothing is removed; leftovers beside a NEW table are
    // reported, because USE will attach them.
    if (std::string why; !xbase::protect::may_replace(out_dbf, why)) {
        std::cout << "DDL CREATE DBF: REFUSED -- " << why << ". Nothing was written.\n";
        return 1;
    }
    {
        std::vector<fs::path> leftovers;
        for (const auto& c : dottalk::tablefiles::same_stem_companions(out_dbf)) {
            std::error_code ec;
            if (!fs::exists(c, ec) || ec) continue;
            if (!dottalk::tablefiles::is_overwrite_retired(out_dbf, c)) continue;
            leftovers.push_back(c);
        }
        // DQ-0106 (owner ruling 2026-12-22 PT): a table saved outside the DBF
        // folder must not delete a same-named index in the shared roots, and
        // must not keep it either, because USE would attach it. So refuse.
        std::vector<fs::path> foreign;
        for (const auto& c : leftovers) {
            if (dottalk::tablefiles::may_belong_to_another_table(out_dbf, c)) foreign.push_back(c);
        }
        if (overwrite && !foreign.empty()) {
            std::cout << "DDL CREATE DBF: REFUSED -- " << s8(out_dbf)
                      << " is outside the DBF folder, and these files of the same name may belong"
                         " to another table:\n";
            for (const auto& c : foreign) std::cout << "  " << s8(c) << "\n";
            std::cout << "  Nothing was written or deleted. SET PATH DBF, INDEXES and LMDB to this"
                         " table's own folders first, then retry.\n";
            return 1;
        }
        if (overwrite) {
            for (const auto& c : leftovers) {
                std::error_code ec;
                fs::remove_all(c, ec);
                if (ec) {
                    std::cout << "DDL CREATE DBF: REFUSED -- cannot retire the old table's "
                              << s8(c) << " (" << ec.message()
                              << "). Nothing was written; close whatever holds it and retry.\n";
                    return 1;
                }
                std::cout << "DDL CREATE DBF: retired " << s8(c) << "\n";
            }
        } else if (!leftovers.empty()) {
            std::cout << "DDL CREATE DBF: WARNING -- files from an earlier table named "
                      << out_dbf.stem().string() << " exist and USE will attach them:\n";
            for (const auto& c : leftovers) std::cout << "  " << s8(c) << "\n";
            if (!foreign.empty()) {
                std::cout << "  The table is outside the DBF folder, so they may belong to another"
                             " table. SET PATH DBF, INDEXES and LMDB to this table's own folders.\n";
            } else {
                std::cout << "  Remove them first (ERASE " << out_dbf.stem().string()
                          << " CONFIRM), or CREATE ... OVERWRITE retires them.\n";
            }
        }
    }

    // Companions present before this CREATE writes anything; a failed SEED
    // removes only what it added (AIF-206).
    std::vector<fs::path> companions_before;
    for (const auto& c : dottalk::tablefiles::same_stem_companions(out_dbf)) {
        std::error_code ec;
        if (fs::exists(c, ec) && !ec) companions_before.push_back(c);
    }

    try {
        write_empty_dbf(out_dbf, fields, flavor);
    } catch (const std::exception& ex) {
        std::cout << "DDL CREATE DBF: " << ex.what() << "\n";
        return 1;
    }

    // Remove what this CREATE wrote: its rules, the DBF, and any companion (the
    // memo store) that was not there before it ran.
    auto remove_new_table = [&]() {
        schema_rules.undo();
        std::error_code ec;
        fs::remove(out_dbf, ec);
        for (const auto& c : dottalk::tablefiles::same_stem_companions(out_dbf)) {
            std::error_code ec2;
            if (!fs::exists(c, ec2) || ec2) continue;
            if (std::find(companions_before.begin(), companions_before.end(), c) !=
                companions_before.end()) continue;
            fs::remove_all(c, ec2);
            if (ec2 && !ec) ec = ec2;
        }
        return ec;
    };

    {
        std::string why;
        if (!schema_rules.store(why)) {
            (void)remove_new_table();
            std::cout << "DDL CREATE DBF: the schema's rules could not be stored (" << why
                      << "); the new table was removed.\n";
            return 1;
        }
    }

    uint32_t rows_written = 0;
    uint32_t rows_rejected = 0;

    try {
        if (seed_blank > 0) {
            append_blank_records(out_dbf, seed_blank);
            rows_written += seed_blank;
        } else if (!seed_csv.empty()) {
            const bool seed_odbc = seed_format.rfind("ODBC ", 0) == 0;   // alias, not a file (AIF-205 C1)
            if (!seed_odbc && !file_exists(seed_csv)) {
                // AIF-206 M3 (found by SQLITE_IMPORT, 2026-12-16): the empty
                // table was already written above; a missing source left it
                // behind. Remove it, as every other refused SEED does.
                (void)remove_new_table();
                std::cout << "DDL CREATE DBF: SEED " << seed_format << " source not found: "
                          << s8(seed_csv) << "; the new table was removed.\n";
                return 1;
            }
            // OI-087 (2026-12-15, dogfood): SEED CSV is IMPORTSQL FILE ... DELIM
            // COMMA over the table just written, with the same header, typing
            // and primary-key rules. A refused import removes the new table,
            // so a refused CREATE leaves nothing behind.
            if (!seed_odbc && s8(seed_csv).find(' ') != std::string::npos) {
                (void)remove_new_table();
                std::cout << "DDL CREATE DBF: SEED " << seed_format << " path holds a space, which IMPORTSQL FILE "
                             "cannot read; the new table was removed.\n";
                return 1;
            }
            // AIF-206 (2026-12-16): the seed area gets the memo attach USE
            // gives a table (cli_memo::memo_auto_on_use, as CREATE does), so a
            // memo column is written to the memo store; and the CREATE fails
            // unless IMPORTSQL FILE itself ended in IMPORT: OK. Before this a
            // memo table failed on its first memo cell, kept one blank row,
            // and DDL CREATE DBF still said OK with seeded_rows = 1.
            const bool seed_has_memo = std::any_of(
                fields.begin(), fields.end(),
                [](const FieldDef& f) { return xbase::type_uses_object_store(f.type, true); });
            bool import_ok = false;
            {
                xbase::DbArea seed_area;
                seed_area.open(s8(out_dbf));
                std::string memo_err;
                if (seed_has_memo &&
                    !cli_memo::memo_auto_on_use(seed_area, s8(out_dbf), true, memo_err)) {
                    std::cout << "DDL CREATE DBF: SEED " << seed_format << " cannot attach the memo store ("
                              << memo_err << ")\n";
                } else {
                    std::istringstream import_args("FILE " + s8(seed_csv) + " TO " +
                                                   out_dbf.stem().string() +
                                                   (seed_format == "CSV" ? std::string(" DELIM COMMA")
                                                                         : " FORMAT " + seed_format));
                    cmd_IMPORTSQL(seed_area, import_args);
                    import_ok = importsql_last_file_ok();
                }
                if (seed_has_memo) cli_memo::memo_auto_on_close(seed_area);
                seed_area.close();
            }
            if (import_ok) {
                xbase::DbArea check;
                check.open(s8(out_dbf));
                rows_written = static_cast<uint32_t>(check.recCount64());
                check.close();
            }
            // A GEDCOM shape may hold no rows (a file with no FAM records
            // gives an empty FAM and FAMCHILD; AIF-206 M6, ruling D-a), and
            // xfmt publishes all four tables or none, so zero rows there is
            // a load, not a mistake. Every other SEED still needs a row.
            // An ODBC source table with no rows is an empty table, not a
            // mistake (AIF-205 C1).
            const bool zero_rows_ok = seed_format.rfind("GED", 0) == 0 || seed_odbc;
            if (!import_ok || (rows_written == 0 && !zero_rows_ok)) {
                const std::error_code ec = remove_new_table();
                std::cout << "DDL CREATE DBF: SEED " << seed_format << " "
                          << (import_ok ? "loaded no rows" : "import did not finish (IMPORT: OK not reached)")
                          << "; the new table was removed"
                          << (ec ? " (remove failed: " + ec.message() + ")" : std::string()) << ".\n";
                return 1;
            }
        }
    } catch (const std::exception& ex) {
        const bool blank = seed_blank > 0;   // its rows can be refused by a REQUIRED rule
        if (blank) (void)remove_new_table();
        else schema_rules.undo();
        std::cout << "DDL CREATE DBF: seeding failed: " << ex.what()
                  << (blank ? "; the new table was removed" : "") << "\n";
        return 1;
    }

    // Stamp the declared key AFTER the load: IMPORTSQL refuses to feed a
    // PRIMARY field (keys are minted at append, AIF-156), and a schema that
    // declares one is describing keys the source already holds (PRESERVE,
    // R142). The next APPEND mints above the loaded maximum. A stamp that
    // fails removes what this CREATE wrote, like a refused seed.
    if (!pk_fields1.empty()) {
        std::string stamp_err;
        bool stamped = false;
        try {
            xbase::DbArea key_area;
            key_area.open(s8(out_dbf));
            stamped = key_area.setPrimaryKeyDurable(pk_fields1, &stamp_err);
            key_area.close();
        } catch (const std::exception& ex) {
            stamp_err = ex.what();
        }
        if (!stamped) {
            (void)remove_new_table();
            std::cout << "DDL CREATE DBF: primary_key " << declared_pk << " could not be stamped ("
                      << stamp_err << "); the new table was removed.\n";
            return 1;
        }
    }

    // AUTOINC plan, VFP step: marked after the load too, so the seed keeps its
    // own numbers and the next row gets one more than the highest of them.
    std::string autoinc_name;
    for (std::size_t i = 0; i < fields.size(); ++i) {
        if (!fields[i].autoinc) continue;
        std::string mark_err;
        bool marked = false;
        try {
            xbase::DbArea area;
            area.open(s8(out_dbf));
            const int f1 = static_cast<int>(i) + 1;
            marked = area.setAutoIncDurable(f1, dottalk::rowkeys::identity_first_free(area, f1), 1, &mark_err);
            area.close();
        } catch (const std::exception& ex) {
            mark_err = ex.what();
        }
        if (!marked) {
            (void)remove_new_table();
            std::cout << "DDL CREATE DBF: AUTOINC field " << fields[i].name << " could not be marked ("
                      << mark_err << "); the new table was removed.\n";
            return 1;
        }
        autoinc_name = fields[i].name;
    }

    // DQ-0149 K3 second part: a seed that repeats a declared key is refused,
    // and the new table goes with it, like a refused seed.
    if (const std::string repeat = ddl_seed_key_repeat(out_dbf, schema); !repeat.empty()) {
        const std::error_code ec = remove_new_table();
        std::cout << "DDL CREATE DBF: REFUSED -- " << repeat << "; the new table was removed"
                  << (ec ? " (remove failed: " + ec.message() + ")" : std::string()) << ".\n";
        return 1;
    }

    // AIF-184 FK2: and so is a seed whose rows name no parent row.
    std::vector<dottalk::fkeys::FKeyDef> foreign_keys;
    std::vector<std::string> foreign_key_notes;
    if (const std::string why = ddl_foreign_keys(out_dbf, schema, declared_relations, foreign_keys, foreign_key_notes);
        !why.empty()) {
        const std::error_code ec = remove_new_table();
        std::cout << "DDL CREATE DBF: REFUSED -- " << why << "; the new table was removed"
                  << (ec ? " (remove failed: " + ec.message() + ")" : std::string()) << ".\n";
        return 1;
    }

    // AIF-206: the seed source's identity (SHA-256 and byte count), hashed in
    // 1 MiB blocks after the load. Reported on the OK lines and, with EMIT
    // SIDECARS, in <T>.load.json source{}. A hash failure does not undo a load
    // that worked; it is recorded as sha256_error instead.
    std::string source_sha256;
    std::string source_hash_error;
    unsigned long long source_bytes = 0;
    const bool seed_is_odbc = seed_format.rfind("ODBC ", 0) == 0;   // no file to hash (AIF-205 C1)
    if (!seed_csv.empty() && !seed_is_odbc) {
        try {
            source_sha256 = dottalk::security::sha256_hex_file(s8(seed_csv), &source_bytes);
        } catch (const std::exception& ex) {
            source_hash_error = ex.what();
        }
    }

    const std::string table = out_dbf.stem().string();
    const fs::path sidecar_dir = out_dbf.parent_path().empty() ? fs::path(".") : out_dbf.parent_path();

    if (emit_sidecars) {
        json ddl = json::object();
        ddl["table"] = table;
        ddl["engine"] = "DBF";
        ddl["dbf_flavor"] = ddl_flavor_name(flavor);
        ddl["schema_version"] = "1.0";
        ddl["fields"] = json::array();
        ddl["indexes"] = declared_indexes;
        // The schema's declared relations, as VALIDATE accepted them. This was
        // json::array() unconditionally, so every emitted .ddl.json said a
        // table had no relations even when its schema declared them (found
        // 2026-12-16 by the Cascade sample app: 30 Cascade schemas declare
        // relations, all 43 .ddl.json sidecars said []).
        ddl["relations"] = declared_relations;
        if (!declared_pk_parts.empty()) {
            json pkj = json::array();
            for (const auto& p : declared_pk_parts) pkj.push_back(p);
            ddl["primary_key"] = std::move(pkj);
            // DQ-0149 K1: a composite key is declared, not enforced, until K3.
            if (declared_pk_parts.size() >= 2) ddl["primary_key_enforced"] = false;
        }
        // DQ-0149 K1, second part: UNIQUE keys as declared, only when the
        // schema has them, so every existing sidecar stays byte-identical.
        try {
            std::ifstream ksf(schema);
            const json kj = json::parse(ksf, nullptr, true, true);
            if (kj.contains("keys") && kj["keys"].is_array() && !kj["keys"].empty()) {
                json ka = json::array();
                for (const auto& o : kj["keys"]) {
                    json e = json::object();
                    if (o.is_object() && o.contains("name")) e["name"] = up(o["name"].get<std::string>());
                    e["kind"] = "UNIQUE";
                    json ff = json::array();
                    if (o.is_object() && o.contains("fields") && o["fields"].is_array())
                        for (const auto& f : o["fields"]) if (f.is_string()) ff.push_back(up(f.get<std::string>()));
                    e["fields"] = std::move(ff);
                    e["enforced"] = false;
                    ka.push_back(std::move(e));
                }
                ddl["keys"] = std::move(ka);
            }
        } catch (...) {}

        json notes = json::array();
        notes.push_back("DBF header written");
        ddl["engine_notes"] = notes;

        for (const auto& f : fields) {
            json jf = json::object();
            jf["name"] = f.name;
            jf["type"] = std::string(1, f.type);
            jf["length"] = f.length;
            jf["decimals"] = f.decimals;
            if (!f.descriptor_name.empty()) jf["descriptor_name"] = f.descriptor_name;
            if (!f.source_name.empty()) jf["source_name"] = f.source_name;
            if (f.autoinc) jf["autoinc"] = true;
            ddl["fields"].push_back(jf);
        }

        write_text_file(sidecar_dir / (table + ".ddl.json"), ddl.dump(2));

        std::string operation = "CREATE";
        if (!seed_csv.empty()) operation = "SEED";
        else if (seed_blank > 0) operation = "SEED_BLANK";

        json source = json::object();
        if (!seed_csv.empty()) {
            if (seed_is_odbc) {
                // AIF-205 C1: a connection, not a file. The describer the ODBC
                // command registered gives driver, DBMS and the masked
                // connection string; nothing here can carry a password.
                source["type"] = "ODBC";
                source["alias"] = s8(seed_csv);
                std::string rest = seed_format.substr(5);
                if (rest.rfind("LIMIT ", 0) == 0) {
                    const auto sp = rest.find(' ', 6);
                    source["limit"] = rest.substr(6, sp == std::string::npos ? std::string::npos : sp - 6);
                    rest = sp == std::string::npos ? std::string() : rest.substr(sp + 1);
                }
                if (rest.rfind("TABLE ", 0) == 0) source["table"] = rest.substr(6);
                else if (rest.rfind("QUERY ", 0) == 0) source["query"] = rest.substr(6);
                for (const auto& kv : importsql_ext::describe_source("ODBC", s8(seed_csv)))
                    source[kv.first] = kv.second;
            } else if (seed_format.rfind("SQLITE TABLE ", 0) == 0) {
                source["type"] = "SQLITE";
                source["table"] = seed_format.substr(13);
            } else {
                source["type"] = seed_format;
            }
            if (!seed_is_odbc) source["path"] = s8(seed_csv);
            // AIF-206: the source's identity, so a later reader can tell
            // whether the file it has is the one that was loaded. Hashed in
            // 1 MiB blocks. A hash failure does not undo a load that worked;
            // it is recorded as an error string instead.
            if (seed_is_odbc) {
                // no file: nothing to hash
            } else if (!source_sha256.empty()) {
                source["sha256"] = source_sha256;
                source["bytes"]  = source_bytes;
            } else {
                source["sha256_error"] = source_hash_error;
            }
        } else if (seed_blank > 0) {
            source["type"]  = "BLANK";
            source["count"] = seed_blank;
        } else {
            source["type"] = "NONE";
        }

        json result = json::object();
        result["rows_written"]  = rows_written;
        result["rows_rejected"] = rows_rejected;
        if (!rejects_csv.empty()) result["rejects_path"] = s8(rejects_csv);

        json schema_obj = json::object();
        schema_obj["name"] = table;
        schema_obj["version"] = "1.0";
        schema_obj["path"] = s8(schema);

        json engine_obj = json::object();
        engine_obj["name"] = "dottalkpp";
        engine_obj["version"] = "alpha";
        engine_obj["platform"] = "dbf-create-backend";
        engine_obj["dbf_flavor"] = ddl_flavor_name(flavor);

        json timestamps = json::object();
        timestamps["finished"] = now_utc_iso();

        json load = json::object();
        load["table"] = table;
        load["schema"] = schema_obj;
        load["operation"] = operation;
        load["source"] = source;
        load["result"] = result;
        load["engine"] = engine_obj;
        load["timestamps"] = timestamps;

        write_text_file(sidecar_dir / (table + ".load.json"), load.dump(2));

        json idx = json::object();
        idx["table"] = table;
        idx["engine"] = default_index_engine_for_flavor(flavor);
        idx["dbf_flavor"] = ddl_flavor_name(flavor);
        idx["indexes"] = declared_indexes;
        idx["warnings"] = json::array();
        idx["warnings"].push_back("Index declarations are metadata-only in this DDL milestone; no physical index was built.");

        write_text_file(sidecar_dir / (table + ".indexes.json"), idx.dump(2));

        copy_file_safe(schema, sidecar_dir / (table + ".schema.copy.json"));
    }

    if (!rejects_csv.empty() && rows_rejected > 0) {
        write_text_file(rejects_csv, "ERROR_CODE,MESSAGE,FIELD,VALUE,ROWNUM\n");
    }

    std::ostringstream ok;
    ok << "DDL CREATE DBF: OK";
    ok << "\n  schema = " << s8(schema);
    ok << "\n  output = " << s8(out_dbf);
    ok << "\n  flavor = " << ddl_flavor_name(flavor);
    if (rows_written > 0 || !seed_csv.empty()) ok << "\n  " << (seed_csv.empty() ? "blank_rows" : "seeded_rows") << " = " << rows_written;
    if (!seed_csv.empty() && !source_sha256.empty()) {
        // AIF-206: the source identity load.json records, shown too, so a
        // script can check it without reading JSON.
        ok << "\n  source_bytes = " << source_bytes;
        ok << "\n  source_sha256 = " << source_sha256;
    }
    if (emit_sidecars) ok << "\n  sidecars = " << s8(sidecar_dir);
    // Shown only when the schema declares relations, so every existing
    // CREATE line stays as it was (2026-12-16 PT, Cascade sample app).
    // Shown only when the schema declares a key (2026-12-17), same reason.
    if (!declared_pk.empty()) {
        ok << "\n  primary_key = " << declared_pk;
        if (declared_pk_parts.size() >= 2) ok << " (repeats refused on write)";
    }
    if (!autoinc_name.empty()) ok << "\n  autoinc = " << autoinc_name;
    if (emit_sidecars && !declared_relations.empty())
        ok << "\n  relations = " << declared_relations.size() << " (copied into " << table << ".ddl.json)";
    if (const std::string line = schema_rules.report(); !line.empty()) ok << "\n  " << line;
    ok << "\n";
    std::cout << ok.str();
    const int drc = ddl_apply_display(out_dbf, schema, "DDL CREATE DBF");
    if (drc != 0) return drc;
    const int krc = ddl_apply_keys(out_dbf, schema, "DDL CREATE DBF");
    if (krc != 0) {   // a foreign key may refer to a key that was not stored
        if (!foreign_keys.empty()) std::cout << "  foreign keys NOT stored, so not enforced: " << foreign_keys.size() << "\n";
        return krc;
    }
    return ddl_store_foreign_keys(out_dbf, foreign_keys, foreign_key_notes);
}


// Display properties (AIF-201 D2, describe contract). The schema file may carry
// a top-level "domains" list and a "display" object per field; they are stored
// in the table's own database (schemas/SYSDISPFLD + SYSDISPDOM) and DESCRIBE
// reads them. Everything is validated before anything is written.
// Returns 0 when stored or nothing to store, 1 on refusal.
static int ddl_apply_display(const fs::path& dbf, const fs::path& schema, const char* who)
{
    // A schema with no display blocks and no domains leaves CREATE exactly as
    // it was: the table is not reopened.
    {
        bool any = false;
        try {
            std::ifstream sf(schema);
            const json j = json::parse(sf, nullptr, true, true);
            any = j.contains("domains");
            if (!any && j.contains("fields") && j["fields"].is_array()) {
                for (const auto& f : j["fields"]) {
                    if (f.is_object() && f.contains("display")) { any = true; break; }
                }
            }
        } catch (...) {
            any = true;   // let the writer report the parse failure
        }
        if (!any) {
            if (std::string(who) == "DDL DISPLAY") {
                std::cout << "  display: the schema has no \"domains\" and no field \"display\" blocks; nothing stored\n";
            }
            return 0;
        }
    }
    xbase::DbArea a;
    try { a.open(s8(dbf)); }
    catch (const std::exception& ex) {
        std::cout << who << ": display: cannot open " << s8(dbf) << ": " << ex.what() << "\n";
        return 1;
    }
    catch (...) {
        std::cout << who << ": display: cannot open " << s8(dbf) << "\n";
        return 1;
    }
    if (!a.isOpen()) {
        std::cout << who << ": display: cannot open " << s8(dbf) << "\n";
        return 1;
    }
    dottalk::display::Report rep;
    std::string err;
    const bool ok = dottalk::display::apply_schema_json(s8(schema), a, rep, err);
    a.close();
    if (!ok) {
        std::cout << who << ": display properties NOT stored: " << err << "\n";
        return 1;
    }
    if (rep.domains_written + rep.domains_unchanged + rep.fields_written + rep.fields_unchanged == 0) {
        return 0;   // the schema declares no display properties
    }
    std::cout << "  display = " << rep.fields_written << " field(s) written, "
              << rep.fields_unchanged << " unchanged; "
              << rep.domains_written << " domain(s) written, "
              << rep.domains_unchanged << " unchanged\n";
    for (const auto& n : rep.notes) std::cout << "  display: " << n << "\n";
    return 0;
}

// UNIQUE keys (DQ-0149 K1, second part): the schema's "keys" list is stored
// in the table's own database (SYSKEY + SYSKEYFLD; cli/key_catalog.hpp).
// VALIDATE has already checked the shape; this checks the keys against the
// table as written and stores them. Declared, not enforced (K3).
// Returns 0 when stored or nothing to store, 1 on refusal.
// The schema's "keys" list as KeyDefs (empty when it has none). False with err
// when the schema cannot be parsed.
static bool ddl_schema_keys(const fs::path& schema, std::vector<dottalk::keys::KeyDef>& keys,
                            std::string& err)
{
    keys.clear();
    try {
        std::ifstream sf(schema);
        const json j = json::parse(sf, nullptr, true, true);
        if (!j.contains("keys") || !j["keys"].is_array()) return true;
        for (const auto& o : j["keys"]) {
            dottalk::keys::KeyDef k;
            if (o.is_object() && o.contains("name") && o["name"].is_string()) k.name = up(o["name"].get<std::string>());
            if (o.is_object() && o.contains("fields") && o["fields"].is_array()) {
                for (const auto& f : o["fields"]) if (f.is_string()) k.fields.push_back(up(f.get<std::string>()));
            }
            k.origin = "DDL " + s8(schema.filename());
            keys.push_back(std::move(k));
        }
    } catch (const std::exception& ex) {
        err = std::string("schema parse failed: ") + ex.what();
        return false;
    }
    return true;
}

// DQ-0149 K3 second part: the seeded rows may not repeat a declared key (the
// multi-field primary key stamped above, or a "keys" entry). Empty when they
// do not; otherwise the refusal text. A key part that is NULL leaves the row
// out; a blank part is a value.
static std::string ddl_seed_key_repeat(const fs::path& dbf, const fs::path& schema)
{
    if (!dottalk::keys::key_check_enabled()) return {};
    xbase::DbArea a;
    try { a.open(s8(dbf)); } catch (...) {}
    if (!a.isOpen()) return {};
    std::vector<dottalk::keys::KeyDef> keys = dottalk::keys::table_keys(a);
    std::vector<dottalk::keys::KeyDef> declared;
    std::string err;
    if (ddl_schema_keys(schema, declared, err)) {
        for (auto& k : declared) { k.table = up(dbf.stem().string()); keys.push_back(std::move(k)); }
    }
    // The check builds each key's index; a CREATE leaves none behind (the LMDB
    // root here need not be the table's, and the first real check rebuilds it).
    std::error_code kec;
    const fs::path kix = dottalk::keys::index_root_for_dbf(dbf);
    const bool kix_before = fs::exists(kix, kec);
    std::string why;
    for (const auto& k : keys) {
        dottalk::keys::KeyReport rep;
        std::string kerr;
        if (!dottalk::keys::check_key(a, k, rep, kerr)) continue;   // the stored key reports it later
        if (rep.duplicates.empty()) continue;
        const auto& g = rep.duplicates.front();
        why = std::string("23000: the seed repeats ") + (k.kind == "PRIMARY" ? "primary key " : "unique key ") +
              k.name + " (" + dottalk::keys::join_fields(k) + ") = " +
              (g.value.empty() ? std::string("(blank)") : g.value) + " at records ";
        for (std::size_t i = 0; i < g.recnos.size(); ++i) why += (i ? ", " : "") + std::to_string(g.recnos[i]);
        break;
    }
    a.close();
    if (!kix_before) fs::remove_all(kix, kec);
    return why;
}

// The schema file's "keys" block. Throws when the file cannot be parsed.
static std::vector<dottalk::keys::KeyDef> schema_unique_keys(const fs::path& schema)
{
    std::vector<dottalk::keys::KeyDef> keys;
    std::ifstream sf(schema);
    const json j = json::parse(sf, nullptr, true, true);
    if (!j.contains("keys") || !j["keys"].is_array()) return keys;
    for (const auto& o : j["keys"]) {
        dottalk::keys::KeyDef k;
        if (o.is_object() && o.contains("name") && o["name"].is_string()) k.name = up(o["name"].get<std::string>());
        if (o.is_object() && o.contains("fields") && o["fields"].is_array()) {
            for (const auto& f : o["fields"]) if (f.is_string()) k.fields.push_back(up(f.get<std::string>()));
        }
        k.origin = "DDL " + s8(schema.filename());
        keys.push_back(std::move(k));
    }
    return keys;
}

static int ddl_apply_keys(const fs::path& dbf, const fs::path& schema, const char* who)
{
    std::vector<dottalk::keys::KeyDef> keys;
    try {
        keys = schema_unique_keys(schema);
        if (keys.empty()) return 0;
    } catch (const std::exception& ex) {
        std::cout << who << ": keys NOT stored: schema parse failed: " << ex.what() << "\n";
        return 1;
    }
    xbase::DbArea a;
    try { a.open(s8(dbf)); } catch (...) {}
    if (!a.isOpen()) {
        std::cout << who << ": keys NOT stored: cannot open " << s8(dbf) << "\n";
        return 1;
    }
    int written = 0, unchanged = 0;
    std::string err;
    const bool ok = dottalk::keys::put_keys(a, keys, written, unchanged, err);
    a.close();
    if (!ok) {
        std::cout << who << ": keys NOT stored: " << err << "\n";
        return 1;
    }
    for (const auto& k : keys) {
        std::cout << "  unique key " << k.name << " = " << dottalk::keys::join_fields(k)
                  << " (repeats refused on write)\n";
    }
    std::cout << "  keys = " << written << " written, " << unchanged << " unchanged\n";
    return 0;
}

// Foreign keys (AIF-184 FK2): each relation declared HARD with this table as
// the child. `out` gets what is to be stored. The seeded rows are checked here,
// before anything is recorded: rows that name no parent row refuse the CREATE,
// and the text returned says which. A relation that cannot be checked yet (its
// parent does not exist, or the parent fields are not a key) is not stored, and
// `notes` says so and what turns it on; the CREATE goes on, so tables may be
// made in any order.
static std::string ddl_foreign_keys(const fs::path& dbf, const fs::path& schema, const json& relations,
                                    std::vector<dottalk::fkeys::FKeyDef>& out, std::vector<std::string>& notes)
{
    const auto text = [](const json& o, const char* k) {
        return o.is_object() && o.contains(k) && o[k].is_string() ? up(o[k].get<std::string>()) : std::string();
    };
    std::vector<json> hard;
    for (const auto& r : relations) if (text(r, "enforce") == "HARD") hard.push_back(r);
    if (hard.empty()) return {};
    std::string schema_name;
    std::vector<dottalk::keys::KeyDef> own_keys;   // not stored yet; a self reference may name one
    try {
        std::ifstream sf(schema);
        schema_name = text(json::parse(sf, nullptr, true, true), "name");
        own_keys = schema_unique_keys(schema);
    } catch (...) {}

    xbase::DbArea a;
    try { a.open(s8(dbf)); } catch (...) {}
    if (!a.isOpen()) return "the new table could not be opened to check its foreign keys";
    const std::string table = up(dbf.stem().string());
    const std::string dir = dottalk::display::own_schemas_dir(a);
    for (const auto& r : hard) {
        const std::string child = text(r, "child_table");
        if (child != table && child != schema_name) continue;   // another table's, told from this side
        dottalk::fkeys::FKeyDef k;
        k.table = table;
        k.name = text(r, "name");
        k.parent = text(r, "parent_table");
        if (k.parent == schema_name) k.parent = table;          // a self reference
        k.origin = "DDL " + s8(schema.filename());
        if (r.contains("cascade")) {
            if (const auto v = text(r["cascade"], "delete"); !v.empty()) k.on_delete = v;
            if (const auto v = text(r["cascade"], "update"); !v.empty()) k.on_update = v;
        }
        std::vector<std::string> parent_fields;
        for (const auto& p : r["on"]) { k.fields.push_back(text(p, "child")); parent_fields.push_back(text(p, "parent")); }
        std::string why;
        if (dir.empty()) {
            notes.push_back("foreign key " + k.name + " is NOT enforced: this table has no database "
                            "(no schemas folder) to keep it in");
            continue;
        }
        k.dir = dottalk::fkeys::relative_dir(dir, dbf.parent_path().string());
        if (!dottalk::fkeys::bind_parent(a, k, parent_fields, why, own_keys)) {
            notes.push_back("foreign key " + k.name + " is NOT enforced: " + why +
                            ". Once that is put right: FKEY ADD " + k.name + " ON " + k.table + " (" +
                            dottalk::fkeys::join_fields(k.fields) + ") REFERENCES " + k.parent + " (" +
                            dottalk::fkeys::join_fields(parent_fields) + "), then FKEY ENFORCE " + k.name);
            continue;
        }
        k.hard = true;
        dottalk::fkeys::Orphans o;
        if (!dottalk::fkeys::find_orphans(a, k, o, why))
            return "foreign key " + k.name + " could not be checked: " + why;
        if (o.count) {
            std::string m = "23000: " + std::to_string(o.count) + " seeded row(s) name no " + k.parent +
                            " record (foreign key " + k.name + ", " + dottalk::fkeys::join_fields(k.fields) + "): ";
            for (std::size_t i = 0; i < o.first.size(); ++i)
                m += (i ? ", " : "") + std::string("record ") + std::to_string(o.first[i].first) + " = " + o.first[i].second;
            return m;
        }
        out.push_back(std::move(k));
    }
    return {};
}

// Record what ddl_foreign_keys accepted. Foreign keys an earlier table of this
// name declared go first, so the new table has its own and no others.
static int ddl_store_foreign_keys(const fs::path& dbf, const std::vector<dottalk::fkeys::FKeyDef>& keys,
                                  const std::vector<std::string>& notes)
{
    const auto chain = dottalk::constraints::rules::schemas_chain_for_dir(dbf.parent_path().string());
    std::string err;
    if (!chain.empty()) {
        std::vector<dottalk::fkeys::FKeyDef> now;
        bool ok = dottalk::fkeys::load_database(chain.front(), now, err);
        const std::string table = up(dbf.stem().string());
        const std::string dir = dottalk::fkeys::relative_dir(chain.front(), dbf.parent_path().string());
        for (const auto& k : now) {
            if (!ok || k.table != table || k.dir != dir) continue;
            if (std::any_of(keys.begin(), keys.end(), [&](const auto& n) { return n.name == k.name; })) continue;
            ok = dottalk::fkeys::drop_fkey(chain.front(), k, err);
        }
        for (const auto& k : keys) {
            bool changed = false;
            ok = ok && dottalk::fkeys::put_fkey(chain.front(), k, changed, err);
        }
        if (!ok) {
            std::cout << "DDL CREATE DBF: foreign keys NOT stored: " << err << "\n";
            return 1;
        }
    }
    for (const auto& k : keys)
        std::cout << "  foreign key " << k.name << ": " << dottalk::fkeys::join_fields(k.fields) << " -> " << k.parent
                  << " (checked on every write)\n";
    for (const auto& n : notes) std::cout << "  " << n << "\n";
    return 0;
}

static void print_ddl_usage()
{
    std::cout
        << "Usage:\n"
        << "  DDL USAGE\n"
        << "  DDL FETCH <url> TO <file> [OVERWRITE]\n"
        << "  DDL VALIDATE <schema.json> USING <validator.json>\n"
        << "  DDL CREATE DBF <out.dbf> FROM <schema.json> [OVERWRITE]\n"
        << "  DDL CREATE DBF <MSDOS|DBASE|FOX26|FOXPRO|VFP|X64> <out.dbf> FROM <schema.json> [OVERWRITE]\n"
        << "      [SEED CSV <path.csv>] [SEED JSON|NDJSON|GEOJSON|GEOJSONSEQ <path>]\n"
        << "      [SEED VCARD|VCARDPROP <path.vcf>]\n"
        << "      [SEED GEDLINE|GEDINDI|GEDFAM|GEDCHILD <path.ged>]\n"
        << "      [SEED SQLITE <db> TABLE <t>]\n"
        << "      [SEED ODBC <alias> [LIMIT <n>] TABLE <t> | QUERY <select ...>]  (last)\n"
        << "      [SEED BLANK <n>]\n"
        << "      [EMIT SIDECARS] [WITH RULES]\n"
        << "  DDL DISPLAY FROM <schema.json> TO <table.dbf>\n"
        << "  DDL SCHEMA FROM SQLITE <db> TABLE <table> TO <schema.json> [OVERWRITE]\n"
        << "Path rules:\n"
        << "  - Relative schema inputs resolve under SCHEMAS.\n"
        << "  - Relative FETCH outputs resolve under SCHEMAS.\n"
        << "  - Relative CREATE DBF outputs resolve under TMP.\n"
        << "Notes:\n"
        << "  - CREATE DBF defaults to MSDOS/DBASE unless a flavor token is supplied.\n"
        << "  - CREATE DBF refuses existing output unless OVERWRITE is supplied.\n"
        << "  - CREATE DBF ... OVERWRITE retires the old table's indexes, LMDB envs, memo store and journal.\n"
        << "  - OVERWRITE refuses for a table outside the DBF folder while a same-named index lies in the shared INDEXES or LMDB folders.\n"
        << "  - A field's \"required\" and \"default\" become rules when the table's database\n"
        << "    keeps a rule catalog; WITH RULES makes one.\n"
        << "  - EMIT SIDECARS writes companion schema/load/index metadata.\n"
        << "  - SEED JSON|NDJSON loads flat objects by key (IMPORTSQL FILE ... FORMAT).\n"
        << "  - SEED GEOJSON|GEOJSONSEQ loads features: properties by key, id, and the\n"
        << "    geometry as GeoJSON text into memo GEOMETRY (WGS84 only).\n"
        << "  - SEED VCARD|VCARDPROP loads a .vcf: one row per card, or one row per\n"
        << "    property (schemas/vcard_card.schema.json, vcard_prop.schema.json).\n"
        << "  - SEED GEDLINE|GEDINDI|GEDFAM|GEDCHILD loads a GEDCOM file: every line, or\n"
        << "    people, families or family children (schemas/gedcom_line, gedcom_indi,\n"
        << "    gedcom_fam, gedcom_child .schema.json).\n"
        << "  - SEED SQLITE <db> TABLE <t> loads one SQLite table, columns by name\n"
        << "    (IMPORTSQL FILE ... FORMAT SQLITE TABLE <t>); load.json records the table.\n"
        << "  - SEED ODBC <alias> TABLE <t> | QUERY <select> loads from an open ODBC\n"
        << "    connection (IMPORTSQL FILE ... FORMAT ODBC); QUERY is the rest of the line,\n"
        << "    so it comes last. load.json records ODBC, alias, table/query, masked conn.\n"
        << "  - SCHEMA FROM SQLITE writes schema_json_v1 for one SQLite table or view from its\n"
        << "    DECLARED types (no guessing from values; BLOB maps to W); an unmapped type is\n"
        << "    refused by name. Fields keep the column name as source_name. The database is\n"
        << "    opened read-only; a relative <db> resolves like SEED (TMP, SCHEMAS, then the\n"
        << "    current folder) and a relative output under SCHEMAS.\n"
        << "  - SEED CSV reports source_bytes and source_sha256 of the CSV; a schema\n"
        << "    field may carry \"source_name\" (its column name in the source file).\n"
        << "  - A schema's \"domains\" list and per-field \"display\" objects are stored in the\n"
        << "    table's database (schemas/SYSDISPFLD, SYSDISPDOM); DESCRIBE reports them.\n"
        << "    CREATE DBF stores them after the table is written; DISPLAY stores them for an\n"
        << "    existing table (relative <table.dbf> resolves under TMP, like CREATE).\n";
}

// ---------- command entry ---------------------------------------------------

void cmd_DDL(xbase::DbArea& /*area*/, std::istringstream& iss) {
    const std::string subcmd = up(read_word(iss));

    if (subcmd.empty() || subcmd == "USAGE" || subcmd == "HELP" ||
        subcmd == "?" || subcmd == "/?" || subcmd == "-H" || subcmd == "--HELP") {
        print_ddl_usage();
        return;
    }

    if (subcmd == "FETCH") {
        const std::string url = read_pathish(iss);
        const std::string to_kw = up(read_word(iss));
        if (to_kw != "TO") {
            std::cout << "DDL FETCH: expected TO <file>\n";
            return;
        }
        const std::string out_raw = read_pathish(iss);

        bool overwrite = false;
        while (iss && !iss.eof()) {
            const std::string tok = up(read_word(iss));
            if (tok.empty()) break;
            if (tok == "OVERWRITE") {
                overwrite = true;
                continue;
            }
            break;
        }

        const fs::path out_file = resolve_ddl_fetch_output(out_raw);
        (void)ddl_fetch_url_to_file(url, out_file, overwrite);
        return;
    }

    if (subcmd == "VALIDATE") {
        const std::string schema_raw = read_pathish(iss);
        const std::string using_kw = up(read_word(iss));
        if (using_kw != "USING") {
            std::cout << "DDL VALIDATE: expected USING <validator.json>\n";
            return;
        }
        const std::string validator_raw = read_pathish(iss);

        const fs::path schema = resolve_ddl_input(schema_raw);
        const fs::path validator = resolve_ddl_input(validator_raw);
        (void)ddl_validate_schema_v1(schema, validator);
        return;
    }

    if (subcmd == "SCHEMA") {
        const std::string usage =
            "DDL SCHEMA: expected FROM SQLITE <db> TABLE <table> TO <schema.json> [OVERWRITE]\n";
        if (up(read_word(iss)) != "FROM" || up(read_word(iss)) != "SQLITE") { std::cout << usage; return; }
        const std::string db_raw = read_pathish(iss);
        if (db_raw.empty() || up(read_word(iss)) != "TABLE") { std::cout << usage; return; }
        const std::string table = read_pathish(iss);   // quotes allowed: "Order Details"
        if (table.empty() || up(read_word(iss)) != "TO") { std::cout << usage; return; }
        const std::string out_raw = read_pathish(iss);
        if (out_raw.empty()) { std::cout << usage; return; }
        bool overwrite = false;
        for (std::string tok = up(read_word(iss)); !tok.empty(); tok = up(read_word(iss))) {
            if (tok == "OVERWRITE") { overwrite = true; continue; }
            std::cout << "DDL SCHEMA: unexpected '" << tok << "'\n" << usage;
            return;
        }
        (void)cli_ddl::ddl_schema_from_sqlite(resolve_seed_csv_input(db_raw), table,
                                              resolve_ddl_fetch_output(out_raw), overwrite);
        return;
    }

    if (subcmd == "DISPLAY") {
        if (up(read_word(iss)) != "FROM") {
            std::cout << "DDL DISPLAY: expected FROM <schema.json> TO <table.dbf>\n";
            return;
        }
        const std::string schema_raw = read_pathish(iss);
        if (up(read_word(iss)) != "TO") {
            std::cout << "DDL DISPLAY: expected TO <table.dbf>\n";
            return;
        }
        const std::string dbf_raw = read_pathish(iss);
        if (schema_raw.empty() || dbf_raw.empty()) {
            std::cout << "DDL DISPLAY: expected FROM <schema.json> TO <table.dbf>\n";
            return;
        }
        const fs::path schema = resolve_ddl_input(schema_raw);
        fs::path dbf = resolve_ddl_dbf_output(dbf_raw);
        if (dbf.extension().empty()) dbf += ".dbf";
        if (!file_exists(schema)) {
            std::cout << "DDL DISPLAY: schema file not found: " << s8(schema) << "\n";
            return;
        }
        if (!file_exists(dbf)) {
            std::cout << "DDL DISPLAY: table not found: " << s8(dbf) << "\n";
            return;
        }
        std::cout << "DDL DISPLAY: " << dbf.filename().string() << " FROM " << schema.filename().string() << "\n";
        if (ddl_apply_display(dbf, schema, "DDL DISPLAY") == 0) std::cout << "DDL DISPLAY: OK\n";
        return;
    }

    if (subcmd == "CREATE") {
        const std::string kind = up(read_word(iss));
        if (kind != "DBF") {
            std::cout << "DDL CREATE: only DBF supported\n";
            return;
        }

        DbfFlavor flavor = DbfFlavor::MSDOS;
        std::string out_dbf_raw = read_pathish(iss);
        if (auto parsed_flavor = parse_dbf_flavor_token(out_dbf_raw)) {
            flavor = *parsed_flavor;
            out_dbf_raw = read_pathish(iss);
        } else if (up(out_dbf_raw) == "AS") {
            const std::string flavor_raw = read_word(iss);
            auto parsed = parse_dbf_flavor_token(flavor_raw);
            if (!parsed) {
                std::cout << "DDL CREATE DBF: expected DBF flavor after AS\n";
                return;
            }
            flavor = *parsed;
            out_dbf_raw = read_pathish(iss);
        }

        const std::string from_kw = up(read_word(iss));
        if (from_kw == "AS") {
            const std::string flavor_raw = read_word(iss);
            auto parsed = parse_dbf_flavor_token(flavor_raw);
            if (!parsed) {
                std::cout << "DDL CREATE DBF: expected DBF flavor after AS\n";
                return;
            }
            flavor = *parsed;
        } else if (from_kw != "FROM") {
            std::cout << "DDL CREATE DBF: expected FROM <schema.json>\n";
            return;
        }
        const std::string actual_from_kw = (from_kw == "AS") ? up(read_word(iss)) : from_kw;
        if (actual_from_kw != "FROM") {
            std::cout << "DDL CREATE DBF: expected FROM <schema.json>\n";
            return;
        }
        const std::string schema_raw = read_pathish(iss);

        bool overwrite = false;
        std::string seed_csv_raw;
        std::string seed_format = "CSV";
        uint32_t    seed_blank = 0;
        std::string rejects_raw;
        bool emit_sidecars = false;
        bool with_rules = false;

        while (iss && !iss.eof()) {
            std::streampos p = iss.tellg();
            const std::string tok = up(read_word(iss));
            if (tok.empty()) break;

            if (tok == "OVERWRITE") {
                overwrite = true;
                continue;
            }

            if (tok == "SEED") {
                const std::string mode_kw = up(read_word(iss));
                if (mode_kw == "CSV" || mode_kw == "JSON" || mode_kw == "NDJSON"
                    || mode_kw == "GEOJSON" || mode_kw == "GEOJSONSEQ"
                    || mode_kw == "VCARD" || mode_kw == "VCARDPROP"
                    || mode_kw == "GEDLINE" || mode_kw == "GEDINDI"
                    || mode_kw == "GEDFAM" || mode_kw == "GEDCHILD") {
                    // AIF-206 M2: SEED JSON / NDJSON load through IMPORTSQL FILE
                    // ... FORMAT JSON|NDJSON, with the same checks, removal on
                    // failure and source identity as SEED CSV. M4 G1 adds
                    // GEOJSON / GEOJSONSEQ the same way (rulings G-a..G-g),
                    // and M5 V1 VCARD / VCARDPROP (rulings V-a..V-h), and
                    // M6 D1 GEDLINE / GEDINDI / GEDFAM / GEDCHILD (D-a..D-i).
                    seed_format = mode_kw;
                    seed_csv_raw = read_pathish(iss);
                    continue;
                } else if (mode_kw == "SQLITE") {
                    // AIF-206 M3 S3: SEED SQLITE <db> TABLE <t> loads through
                    // IMPORTSQL FILE ... FORMAT SQLITE TABLE <t>. The format
                    // string carries the table so every SEED message and the
                    // IMPORTSQL arguments name it.
                    seed_csv_raw = read_pathish(iss);
                    const std::string table_kw = up(read_word(iss));
                    const std::string sqlite_table = read_pathish(iss);
                    if (seed_csv_raw.empty() || table_kw != "TABLE" || sqlite_table.empty()) {
                        std::cout << "DDL CREATE DBF: expected SEED SQLITE <db> TABLE <table>\n";
                        return;
                    }
                    if (sqlite_table.find(' ') != std::string::npos) {
                        std::cout << "DDL CREATE DBF: SEED SQLITE table name holds a space, which "
                                     "IMPORTSQL FILE cannot read; nothing was written.\n";
                        return;
                    }
                    seed_format = "SQLITE TABLE " + sqlite_table;
                    continue;
                } else if (mode_kw == "ODBC") {
                    // AIF-205 C1: SEED ODBC <alias> TABLE <t> | QUERY <select>.
                    // QUERY is the rest of the line, so it must come last.
                    seed_csv_raw = read_word(iss);
                    std::string what = up(read_word(iss));
                    std::string limit;
                    if (what == "LIMIT") {
                        limit = read_word(iss);
                        if (!is_digits(limit)) {
                            std::cout << "DDL CREATE DBF: SEED ODBC LIMIT needs a number\n";
                            return;
                        }
                        what = up(read_word(iss));
                    }
                    std::string spec;
                    if (what == "TABLE") {
                        spec = read_pathish(iss);
                    } else if (what == "QUERY") {
                        std::getline(iss, spec);
                        const auto a = spec.find_first_not_of(" \t");
                        spec = a == std::string::npos ? std::string() : spec.substr(a);
                        while (!spec.empty() && (spec.back() == ' ' || spec.back() == '\r' || spec.back() == '\t'))
                            spec.pop_back();
                    }
                    if (seed_csv_raw.empty() || spec.empty() || (what != "TABLE" && what != "QUERY")) {
                        std::cout << "DDL CREATE DBF: expected SEED ODBC <alias> TABLE <table> | QUERY <select ...>\n";
                        return;
                    }
                    seed_format = "ODBC " + (limit.empty() ? std::string() : "LIMIT " + limit + " ") + what + " " + spec;
                    continue;
                } else if (mode_kw == "BLANK") {
                    const std::string n = read_word(iss);
                    if (!is_digits(n)) {
                        std::cout << "DDL CREATE DBF: expected SEED BLANK <N>\n";
                        return;
                    }
                    seed_blank = (uint32_t)std::stoul(n);
                    continue;
                } else {
                    std::cout << "DDL CREATE DBF: expected CSV, JSON, NDJSON, GEOJSON, GEOJSONSEQ, VCARD, VCARDPROP, GEDLINE, GEDINDI, GEDFAM, GEDCHILD, SQLITE, ODBC or BLANK after SEED\n";
                    return;
                }
            }

            if (tok == "REJECTS") {
                rejects_raw = read_pathish(iss);
                continue;
            }

            if (tok == "WITH") {
                if (up(read_word(iss)) != "RULES") {
                    std::cout << "DDL CREATE DBF: expected RULES after WITH\n";
                    return;
                }
                with_rules = true;
                continue;
            }

            if (tok == "EMIT") {
                const std::string sc_kw = up(read_word(iss));
                if (sc_kw != "SIDECARS") {
                    std::cout << "DDL CREATE DBF: expected SIDECARS after EMIT\n";
                    return;
                }
                emit_sidecars = true;
                continue;
            }

            iss.clear();
            iss.seekg(p);
            break;
        }

        if (!seed_csv_raw.empty() && seed_blank > 0) {
            std::cout << "DDL CREATE DBF: both SEED CSV and SEED BLANK provided; CSV takes precedence.\n";
        }
        // OI-087 (2026-12-15): refuse before anything is written. SEED CSV
        // loads through IMPORTSQL FILE, which is all-or-nothing (every row is
        // checked before the first append), so there is never a partial set
        // of rejected rows to write.
        if (!rejects_raw.empty()) {
            std::cout << "DDL CREATE DBF: REFUSED -- REJECTS is not supported: SEED CSV loads through "
                         "IMPORTSQL FILE, which refuses the whole file on a bad row and names it. "
                         "Nothing was written.\n";
            return;
        }

        const fs::path out_dbf = resolve_ddl_dbf_output(out_dbf_raw);
        const fs::path schema = resolve_ddl_input(schema_raw);
        // SEED ODBC names a connection alias, not a file (AIF-205 C1).
        const bool seed_odbc = seed_format.rfind("ODBC ", 0) == 0;
        const fs::path seed_csv = seed_csv_raw.empty() ? fs::path{}
                                : seed_odbc ? fs::path(seed_csv_raw)
                                            : resolve_seed_csv_input(seed_csv_raw);
        const fs::path rejects_csv = rejects_raw.empty() ? fs::path{} : resolve_rejects_output(rejects_raw);

        (void)ddl_create_dbf_real(out_dbf, schema, flavor, overwrite, seed_csv, seed_format, seed_blank, rejects_csv, emit_sidecars, with_rules);
        return;
    }

    print_ddl_usage();
}
