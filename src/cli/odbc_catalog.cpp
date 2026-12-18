// @dottalk.file v1
// subsystem: cli
// layer: helper
// owns: SYSODBCSRC SYSODBCIMP
// project: project.x64base.odbc
// lane: AIF-205
// owner: member.derald
// status: supported

// odbc_catalog.cpp
// The ODBC client's catalog tables. Contract: odbc_catalog.hpp.
// Pattern borrowed from rule_catalog_write.cpp (AIF-184): supersede chain,
// minted id column, ACTIVE "T"/"F", VER_AT UTC, BY_MEMBER, one FLOCK per write.

#include "cli/odbc_catalog.hpp"

#include "cli/append_fence.hpp"
#include "cli/memo_field_store.hpp"
#include "cmd_ddl.hpp"
#include "identity/identity_admin.hpp"
#include "memo/memo_auto.hpp"
#include "xbase.hpp"

#include <algorithm>
#include <cctype>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace fs = std::filesystem;

namespace dottalk::odbc_catalog {
namespace {

std::string up(std::string s)
{
    for (char& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return s;
}

std::string trim(const std::string& s)
{
    const auto b = s.find_first_not_of(" \t\r\n");
    if (b == std::string::npos) return {};
    const auto e = s.find_last_not_of(" \t\r\n");
    return s.substr(b, e - b + 1);
}

std::string utc_now()
{
    std::time_t t = std::time(nullptr);
    std::tm tmv{};
#if defined(_WIN32)
    gmtime_s(&tmv, &t);
#else
    gmtime_r(&t, &tmv);
#endif
    char buf[24] = {0};
    std::strftime(buf, sizeof(buf), "%Y-%m-%dT%H:%M:%SZ", &tmv);
    return buf;
}

std::string member_stamp()
{
    std::uint64_t id = 0;
    int kind = 0;
    try { dottalk::identity::current_member(id, kind); } catch (...) {}
    return "member#" + std::to_string(id) + "/kind" + std::to_string(kind);
}

int idx1(const xbase::DbArea& a, const char* name)
{
    const auto& f = a.fields();
    for (std::size_t i = 0; i < f.size(); ++i)
        if (up(f[i].name) == name) return static_cast<int>(i) + 1;
    return 0;
}

std::string get(const xbase::DbArea& a, const char* name)
{
    const int i = idx1(a, name);
    return i ? trim(a.get(i)) : std::string();
}

bool put(xbase::DbArea& a, const char* name, const std::string& v, std::string& err)
{
    const int i = idx1(a, name);
    if (!i) { err = std::string("ODBC catalog: column missing: ") + name; return false; }
    std::string stored = v;
    if (dottalk::cli::memo_field_store::is_x64_memo_field(a, i)) {
        if (!dottalk::cli::memo_field_store::build_x64_memo_stored_value(a, i, v, stored, err)) {
            err = std::string("ODBC catalog: memo ") + name + ": " + err;
            return false;
        }
    }
    if (!a.set(i, stored)) { err = std::string("ODBC catalog: cannot set ") + name; return false; }
    return true;
}

// Opens the table with its memo store attached (SYSODBCIMP.QUERY is a memo).
struct OpenTable {
    xbase::DbArea a;
    bool memo = false;
    ~OpenTable()
    {
        if (memo) cli_memo::memo_auto_on_close(a);
        if (a.isOpen()) a.close();
    }
};

bool open_rw(OpenTable& t, const fs::path& p, std::string& err)
{
    try { t.a.open(p.string()); }
    catch (const std::exception& e) { err = "ODBC catalog: cannot open " + p.string() + ": " + e.what(); return false; }
    catch (...) { err = "ODBC catalog: cannot open " + p.string(); return false; }
    if (!t.a.isOpen()) { err = "ODBC catalog: cannot open " + p.string(); return false; }
    bool has_memo = false;
    for (const auto& f : t.a.fields())
        if (xbase::type_uses_object_store(f.type, t.a.versionByte() == xbase::DBF_VERSION_64)) has_memo = true;   // DQ-0084: BLOB (W) too
    if (has_memo) {
        if (!cli_memo::memo_auto_on_use(t.a, p.string(), true, err)) {
            err = "ODBC catalog: memo store for " + p.filename().string() + ": " + err;
            return false;
        }
        t.memo = true;
    }
    return true;
}

std::string join_keywords(const std::vector<std::pair<std::string, std::string>>& kv)
{
    // One KEY=value per line: a value may hold ';' or spaces, never a newline.
    std::string out;
    for (const auto& [k, v] : kv) {
        if (!out.empty()) out += "\n";
        out += k + "=" + v;
    }
    return out;
}

std::vector<std::pair<std::string, std::string>> split_keywords(const std::string& s)
{
    std::vector<std::pair<std::string, std::string>> out;
    std::istringstream in(s);
    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        const auto eq = line.find('=');
        if (eq == std::string::npos || eq == 0) continue;
        out.emplace_back(line.substr(0, eq), line.substr(eq + 1));
    }
    return out;
}

} // namespace

// KEYWORDS is a memo: a connection's non-secret keywords have no useful cap.
const char* sysodbcsrc_schema_json()
{
    return R"({
  "version": "1.0",
  "name": "SYSODBCSRC",
  "table": "SYSODBCSRC",
  "encoding": "UTF-8",
  "date_policy": "ISO",
  "null_policy": "EMPTY_AS_EMPTY",
  "logical_policy": "TF",
  "description": "ODBC client saved connections (AIF-205). Supersede chain: ACTIVE T is the live row. No secrets: CRED_TGT names the OS credential-store entry.",
  "fields": [
    {"name": "SRC_ID", "type": "N", "length": 10, "decimals": 0},
    {"name": "ALIAS", "type": "C", "length": 30},
    {"name": "FORM", "type": "C", "length": 6},
    {"name": "SRC_NAME", "type": "C", "length": 128},
    {"name": "KEYWORDS", "type": "M"},
    {"name": "CRED_TGT", "type": "C", "length": 64},
    {"name": "AUTH", "type": "C", "length": 10},
    {"name": "READ_ONLY", "type": "C", "length": 1},
    {"name": "ACTIVE", "type": "C", "length": 1},
    {"name": "VER_AT", "type": "C", "length": 20},
    {"name": "BY_MEMBER", "type": "C", "length": 48}
  ]
}
)";
}

const char* sysodbcimp_schema_json()
{
    return R"({
  "version": "1.0",
  "name": "SYSODBCIMP",
  "table": "SYSODBCIMP",
  "encoding": "UTF-8",
  "date_policy": "ISO",
  "null_policy": "EMPTY_AS_EMPTY",
  "logical_policy": "TF",
  "description": "ODBC client import history (AIF-205): one row per ODBC IMPORT that reached a live connection, OK or REFUSED. Append-only.",
  "fields": [
    {"name": "IMP_ID", "type": "N", "length": 10, "decimals": 0},
    {"name": "AT", "type": "C", "length": 20},
    {"name": "BY_MEMBER", "type": "C", "length": 48},
    {"name": "ALIAS", "type": "C", "length": 30},
    {"name": "SRC_TABLE", "type": "C", "length": 128},
    {"name": "QUERY", "type": "M"},
    {"name": "TARGET", "type": "C", "length": 254},
    {"name": "MODE", "type": "C", "length": 6},
    {"name": "ROWS", "type": "N", "length": 12, "decimals": 0},
    {"name": "COLS", "type": "N", "length": 5, "decimals": 0},
    {"name": "RESULT", "type": "C", "length": 8},
    {"name": "MESSAGE", "type": "C", "length": 254},
    {"name": "LOAD_JSON", "type": "C", "length": 254}
  ]
}
)";
}

bool ensure_table(xbase::DbArea& /*area*/, const std::string& schemas_dir, const char* table, std::string& err)
{
    const fs::path dir(schemas_dir);
    std::error_code ec;
    const fs::path dbf = dir / (std::string(table) + ".dbf");
    if (fs::exists(dbf, ec)) return true;
    if (!fs::is_directory(dir, ec) && !fs::create_directories(dir, ec)) {
        err = "ODBC catalog: no schemas folder at " + dir.string();
        return false;
    }
    const std::string t = up(table);
    const char* text = t == "SYSODBCSRC" ? sysodbcsrc_schema_json()
                     : t == "SYSODBCIMP" ? sysodbcimp_schema_json() : nullptr;
    if (!text) { err = std::string("ODBC catalog: unknown table ") + table; return false; }
    const fs::path schema = dir / (std::string(table) + ".schema.json");
    {
        std::ofstream o(schema, std::ios::binary | std::ios::trunc);
        if (!o) { err = "ODBC catalog: cannot write " + schema.string(); return false; }
        o << text;
    }
    // The engine's own DDL builds the table (one definition, same path as every DDL table).
    // A scratch area keeps the caller's current area untouched.
    xbase::DbArea scratch;
    std::istringstream args("CREATE DBF X64 \"" + dbf.string() + "\" FROM \"" + schema.string() + "\"");
    cmd_DDL(scratch, args);
    if (!fs::exists(dbf, ec)) {
        err = "ODBC catalog: DDL CREATE did not make " + dbf.string() + " (see the DDL lines above)";
        return false;
    }
    return true;
}

bool save_source(xbase::DbArea& area, const std::string& schemas_dir, const SavedSource& s,
                 bool& changed, std::string& err)
{
    changed = false;
    if (!ensure_table(area, schemas_dir, "SYSODBCSRC", err)) return false;
    const fs::path p = fs::path(schemas_dir) / "SYSODBCSRC.dbf";
    OpenTable t;
    if (!open_rw(t, p, err)) return false;
    xbase::DbArea& a = t.a;

    const std::string alias = up(s.alias);
    const std::vector<std::pair<const char*, std::string>> image = {
        {"FORM", up(s.form)},
        {"SRC_NAME", s.name},
        {"KEYWORDS", join_keywords(s.keywords)},
        {"CRED_TGT", s.cred_target},
        {"AUTH", s.entra ? "ENTRA" : ""},
        {"READ_ONLY", "T"},
    };

    ::cli::fence::TableFence fence(a);
    if (!fence.ready) {
        err = "ODBC catalog: SYSODBCSRC is busy" + (fence.error.empty() ? std::string() : ": " + fence.error);
        return false;
    }
    std::uint64_t live = 0;
    long long max_id = 0;
    const std::uint64_t n = a.recCount64();
    for (std::uint64_t r = 1; r <= n; ++r) {
        if (!a.gotoRec64(r) || !a.readCurrent() || a.isDeleted()) continue;
        try { max_id = std::max(max_id, std::stoll("0" + get(a, "SRC_ID"))); } catch (...) {}
        if (get(a, "ACTIVE") == "T" && up(get(a, "ALIAS")) == alias) live = r;
    }
    if (live) {
        a.gotoRec64(live);
        a.readCurrent();
        bool same = true;
        for (const auto& [col, v] : image) {
            std::string have;
            if (std::string(col) == "KEYWORDS") {
                const int i = idx1(a, col);
                auto* store = dottalk::cli::memo_field_store::memo_store_for_area(a);
                const std::uint64_t oid = dottalk::cli::memo_field_store::parse_u64_or_zero(trim(a.get(i)));
                if (store && oid) {
                    std::string txt;
                    if (store->get_text_id(oid, txt, nullptr)) have = txt;
                }
            } else {
                have = get(a, col);
            }
            if (trim(have) != trim(v)) { same = false; break; }
        }
        if (same) return true;
        if (!put(a, "ACTIVE", "F", err) || !a.writeCurrent()) {
            if (err.empty()) err = "ODBC catalog: cannot retire the old SYSODBCSRC row";
            return false;
        }
    }
    if (!::cli::fence::append_fenced(a, &err)) return false;
    bool ok = put(a, "SRC_ID", std::to_string(max_id + 1), err) && put(a, "ALIAS", alias, err);
    for (const auto& [col, v] : image) ok = ok && put(a, col, v, err);
    ok = ok && put(a, "ACTIVE", "T", err) && put(a, "VER_AT", utc_now(), err) &&
         put(a, "BY_MEMBER", member_stamp(), err) && a.writeCurrent();
    if (!ok && err.empty()) err = "ODBC catalog: cannot write the SYSODBCSRC row";
    changed = ok;
    return ok;
}

bool load_source(const std::string& schemas_dir, const std::string& alias_raw, SavedSource& out,
                 bool& found, std::string& err)
{
    found = false;
    const fs::path p = fs::path(schemas_dir) / "SYSODBCSRC.dbf";
    std::error_code ec;
    if (!fs::exists(p, ec)) return true;
    OpenTable t;
    if (!open_rw(t, p, err)) return false;
    xbase::DbArea& a = t.a;
    const std::string alias = up(alias_raw);
    const std::uint64_t n = a.recCount64();
    for (std::uint64_t r = 1; r <= n; ++r) {
        if (!a.gotoRec64(r) || !a.readCurrent() || a.isDeleted()) continue;
        if (get(a, "ACTIVE") != "T" || up(get(a, "ALIAS")) != alias) continue;
        out = SavedSource{};
        out.alias = get(a, "ALIAS");
        out.form = up(get(a, "FORM"));
        out.name = get(a, "SRC_NAME");
        out.cred_target = get(a, "CRED_TGT");
        out.entra = up(get(a, "AUTH")) == "ENTRA";
        const int i = idx1(a, "KEYWORDS");
        auto* store = dottalk::cli::memo_field_store::memo_store_for_area(a);
        const std::uint64_t oid = i ? dottalk::cli::memo_field_store::parse_u64_or_zero(trim(a.get(i))) : 0;
        if (oid) {
            if (!store) { err = "ODBC catalog: SYSODBCSRC memo store is not attached"; return false; }
            std::string txt, why;
            if (!store->get_text_id(oid, txt, &why)) { err = "ODBC catalog: KEYWORDS memo unreadable: " + why; return false; }
            out.keywords = split_keywords(txt);
        }
        found = true;
    }
    return true;
}

bool forget_source(const std::string& schemas_dir, const std::string& alias_raw, bool& found, std::string& err)
{
    found = false;
    const fs::path p = fs::path(schemas_dir) / "SYSODBCSRC.dbf";
    std::error_code ec;
    if (!fs::exists(p, ec)) return true;
    OpenTable t;
    if (!open_rw(t, p, err)) return false;
    xbase::DbArea& a = t.a;
    ::cli::fence::TableFence fence(a);
    if (!fence.ready) {
        err = "ODBC catalog: SYSODBCSRC is busy" + (fence.error.empty() ? std::string() : ": " + fence.error);
        return false;
    }
    const std::string alias = up(alias_raw);
    const std::uint64_t n = a.recCount64();
    for (std::uint64_t r = 1; r <= n; ++r) {
        if (!a.gotoRec64(r) || !a.readCurrent() || a.isDeleted()) continue;
        if (get(a, "ACTIVE") != "T" || up(get(a, "ALIAS")) != alias) continue;
        if (!put(a, "ACTIVE", "F", err) || !a.writeCurrent()) {
            if (err.empty()) err = "ODBC catalog: cannot retire the SYSODBCSRC row";
            return false;
        }
        found = true;
    }
    return true;
}

bool record_import(xbase::DbArea& area, const std::string& schemas_dir, const ImportRecord& r, std::string& err)
{
    if (!ensure_table(area, schemas_dir, "SYSODBCIMP", err)) return false;
    const fs::path p = fs::path(schemas_dir) / "SYSODBCIMP.dbf";
    OpenTable t;
    if (!open_rw(t, p, err)) return false;
    xbase::DbArea& a = t.a;
    ::cli::fence::TableFence fence(a);
    if (!fence.ready) {
        err = "ODBC catalog: SYSODBCIMP is busy" + (fence.error.empty() ? std::string() : ": " + fence.error);
        return false;
    }
    long long max_id = 0;
    const std::uint64_t n = a.recCount64();
    for (std::uint64_t k = 1; k <= n; ++k) {
        if (!a.gotoRec64(k) || !a.readCurrent() || a.isDeleted()) continue;
        try { max_id = std::max(max_id, std::stoll("0" + get(a, "IMP_ID"))); } catch (...) {}
    }
    auto clip = [](const std::string& s, std::size_t w) {
        std::string one = s;
        std::replace(one.begin(), one.end(), '\n', ' ');
        std::replace(one.begin(), one.end(), '\r', ' ');
        return one.size() > w ? one.substr(0, w) : one;
    };
    if (!::cli::fence::append_fenced(a, &err)) return false;
    const bool ok = put(a, "IMP_ID", std::to_string(max_id + 1), err) &&
                    put(a, "AT", utc_now(), err) &&
                    put(a, "BY_MEMBER", member_stamp(), err) &&
                    put(a, "ALIAS", up(r.alias), err) &&
                    put(a, "SRC_TABLE", clip(r.source_table, 128), err) &&
                    put(a, "QUERY", r.query, err) &&
                    put(a, "TARGET", clip(r.target, 254), err) &&
                    put(a, "MODE", up(r.mode), err) &&
                    put(a, "ROWS", std::to_string(r.rows), err) &&
                    put(a, "COLS", std::to_string(r.columns), err) &&
                    put(a, "RESULT", r.ok ? "OK" : "REFUSED", err) &&
                    put(a, "MESSAGE", clip(r.message, 254), err) &&
                    put(a, "LOAD_JSON", clip(r.load_json, 254), err) &&
                    a.writeCurrent();
    if (!ok && err.empty()) err = "ODBC catalog: cannot write the SYSODBCIMP row";
    return ok;
}

} // namespace dottalk::odbc_catalog
