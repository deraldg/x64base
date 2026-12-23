// @dottalk.file v1
// subsystem: cli
// layer: implementation
// owns: the per-database key catalog (SYSKEY, SYSKEYFLD)
// project: project.x64base.runtime
// lane: composite-keys
// owner: member.derald
// status: experimental

// key_catalog.cpp -- see include/cli/key_catalog.hpp for the contract.
// Built on the display catalog's row helpers (display_catalog_read.hpp,
// `detail`) and the AIF-184 database discovery (rule_catalog.hpp), so a key
// row is found, read and superseded the way a display or rule row is.

#include "cli/key_catalog.hpp"
#include "cli/append_fence.hpp"
#include "cli/display_catalog_read.hpp"
#include "cli/rule_catalog.hpp"
#include "identity/identity_admin.hpp"
#include "xbase/dbf_create.hpp"
#include "xbase/field_name_policy.hpp"

#include <algorithm>
#include <cctype>
#include <ctime>
#include <filesystem>
#include <map>
#include <set>

namespace fs = std::filesystem;
namespace rules = dottalk::constraints::rules;
using namespace dottalk::display::detail;

namespace dottalk::keys {

namespace {

using xbase::dbf_create::FieldSpec;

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

void add_c(std::vector<FieldSpec>& f, const char* n, std::uint32_t len)
{
    FieldSpec s; s.name = n; s.type = 'C'; s.len = len; s.dec = 0; f.push_back(s);
}

void add_n(std::vector<FieldSpec>& f, const char* n, std::uint32_t len)
{
    FieldSpec s; s.name = n; s.type = 'N'; s.len = len; s.dec = 0; f.push_back(s);
}

void add_history(std::vector<FieldSpec>& f)
{
    add_c(f, "ACTIVE", 1);
    add_c(f, "VER_AT", 20);
    add_c(f, "BY_MEMBER", 48);
}

std::vector<FieldSpec> key_fields()
{
    std::vector<FieldSpec> f;
    add_n(f, "KEY_ID", 10);
    add_c(f, "TABLE_NAME", 64);
    add_c(f, "KEY_NAME", 32);
    add_c(f, "KEY_KIND", 8);
    add_c(f, "NULLS", 1);
    add_c(f, "ORIGIN", 254);
    add_history(f);
    return f;
}

std::vector<FieldSpec> keyfld_fields()
{
    std::vector<FieldSpec> f;
    add_n(f, "KFLD_ID", 10);
    add_c(f, "TABLE_NAME", 64);
    add_c(f, "KEY_NAME", 32);
    add_n(f, "KEY_SEQ", 2);
    add_c(f, "FIELD_NAME", 32);
    add_history(f);
    return f;
}

bool create_x64(const fs::path& path, const char* table, std::vector<FieldSpec> f, std::string& err)
{
    std::vector<std::string> names;
    for (const auto& s : f) names.push_back(s.name);
    const auto plans = xbase::field_name_policy::plan_x64_unique_fallback(names);
    for (std::size_t k = 0; k < f.size() && k < plans.size(); ++k) f[k].descriptor_name = plans[k].descriptor_name;
    return xbase::dbf_create::create_dbf(path.string(), table, f, xbase::dbf_create::Flavor::X64, err);
}

fs::path key_path(const std::string& dir) { return fs::path(dir) / (std::string(kKeyTable) + ".dbf"); }
fs::path fld_path(const std::string& dir) { return fs::path(dir) / (std::string(kKeyFldTable) + ".dbf"); }

bool ensure_catalog(const std::string& schemas_dir, std::string& err)
{
    const fs::path dir(schemas_dir);
    std::error_code ec;
    if (!rules::path_is_virtual((dir / "x").string()) && !fs::is_directory(dir, ec)) {
        err = "KEYS: no schemas folder at " + dir.string();
        return false;
    }
    if (!file_exists(key_path(schemas_dir).string()) &&
        !create_x64(key_path(schemas_dir), kKeyTable, key_fields(), err)) return false;
    if (!file_exists(fld_path(schemas_dir).string()) &&
        !create_x64(fld_path(schemas_dir), kKeyFldTable, keyfld_fields(), err)) return false;
    return true;
}

bool put(xbase::DbArea& a, const char* name, const std::string& v, std::string& err)
{
    const int i = idx1(a, name);
    if (!i) { err = std::string("KEYS: catalog column missing: ") + name; return false; }
    if (!a.set(i, v)) { err = std::string("KEYS: cannot set ") + name; return false; }
    return true;
}

bool open_rw(xbase::DbArea& a, const fs::path& p, std::string& err)
{
    try { a.open(p.string()); }
    catch (const std::exception& e) { err = "KEYS: cannot open " + p.string() + ": " + e.what(); return false; }
    catch (...) { err = "KEYS: cannot open " + p.string(); return false; }
    if (!a.isOpen()) { err = "KEYS: cannot open " + p.string(); return false; }
    return true;
}

bool stamp_new_row(xbase::DbArea& a, const char* id_col, long long id, std::string& err)
{
    if (!cli::fence::append_fenced(a, &err)) return false;
    return put(a, id_col, std::to_string(id), err) && put(a, "ACTIVE", "T", err) &&
           put(a, "VER_AT", utc_now(), err) && put(a, "BY_MEMBER", member_stamp(), err);
}

// One key: its SYSKEY row and its SYSKEYFLD rows are superseded together when
// anything about it changed. `changed` false = the stored key already matched.
bool write_key(const std::string& dir, const KeyDef& k, bool& changed, std::string& err)
{
    changed = false;
    const std::string nulls = k.nulls_distinct ? "D" : "N";

    // Read what is stored now.
    std::vector<std::string> warnings;
    const auto now = load_table_keys(dir, k.table, &warnings);
    for (const auto& s : now) {
        if (s.name != k.name) continue;
        if (s.kind == k.kind && s.nulls_distinct == k.nulls_distinct && s.fields == k.fields) return true;
    }

    // SYSKEY: retire the live row for this key, append the new version.
    {
        xbase::DbArea a;
        if (!open_rw(a, key_path(dir), err)) return false;
        bool ok = true;
        {
            cli::fence::TableFence fence(a);
            if (!fence.ready) { err = "KEYS: SYSKEY is busy: " + fence.error; a.close(); return false; }
            long long max_id = 0;
            const std::uint64_t n = a.recCount64();
            for (std::uint64_t r = 1; ok && r <= n; ++r) {
                if (!a.gotoRec64(r) || !a.readCurrent() || a.isDeleted()) continue;
                try { max_id = std::max(max_id, std::stoll("0" + get(a, "KEY_ID"))); } catch (...) {}
                if (up_copy(get(a, "ACTIVE")) == "T" && up_copy(get(a, "TABLE_NAME")) == k.table &&
                    up_copy(get(a, "KEY_NAME")) == k.name) {
                    ok = put(a, "ACTIVE", "F", err) && a.writeCurrent();
                }
            }
            ok = ok && stamp_new_row(a, "KEY_ID", max_id + 1, err) &&
                 put(a, "TABLE_NAME", k.table, err) && put(a, "KEY_NAME", k.name, err) &&
                 put(a, "KEY_KIND", k.kind, err) && put(a, "NULLS", nulls, err) &&
                 put(a, "ORIGIN", k.origin, err) && a.writeCurrent();
        }
        a.close();
        if (!ok) return false;
    }

    // SYSKEYFLD: retire every live part of this key, append the new parts.
    {
        xbase::DbArea a;
        if (!open_rw(a, fld_path(dir), err)) return false;
        bool ok = true;
        {
            cli::fence::TableFence fence(a);
            if (!fence.ready) { err = "KEYS: SYSKEYFLD is busy: " + fence.error; a.close(); return false; }
            long long max_id = 0;
            const std::uint64_t n = a.recCount64();
            for (std::uint64_t r = 1; ok && r <= n; ++r) {
                if (!a.gotoRec64(r) || !a.readCurrent() || a.isDeleted()) continue;
                try { max_id = std::max(max_id, std::stoll("0" + get(a, "KFLD_ID"))); } catch (...) {}
                if (up_copy(get(a, "ACTIVE")) == "T" && up_copy(get(a, "TABLE_NAME")) == k.table &&
                    up_copy(get(a, "KEY_NAME")) == k.name) {
                    ok = put(a, "ACTIVE", "F", err) && a.writeCurrent();
                }
            }
            for (std::size_t i = 0; ok && i < k.fields.size(); ++i) {
                ok = stamp_new_row(a, "KFLD_ID", max_id + 1 + static_cast<long long>(i), err) &&
                     put(a, "TABLE_NAME", k.table, err) && put(a, "KEY_NAME", k.name, err) &&
                     put(a, "KEY_SEQ", std::to_string(i + 1), err) &&
                     put(a, "FIELD_NAME", k.fields[i], err) && a.writeCurrent();
            }
        }
        a.close();
        if (!ok) return false;
    }
    changed = true;
    return true;
}

bool is_ident(const std::string& s)
{
    if (s.empty()) return false;
    for (unsigned char c : s) if (!(std::isalnum(c) || c == '_')) return false;
    return !std::isdigit(static_cast<unsigned char>(s[0]));
}

} // namespace

std::string join_fields(const KeyDef& k)
{
    std::string out;
    for (const auto& f : k.fields) out += (out.empty() ? "" : ", ") + f;
    return out;
}

std::vector<KeyDef> load_table_keys(const std::string& schemas_dir, const std::string& table_raw,
                                    std::vector<std::string>* warnings)
{
    std::vector<KeyDef> out;
    if (schemas_dir.empty()) return out;
    const std::string table = up_copy(table_raw);
    const std::string kp = key_path(schemas_dir).string();
    const std::string fp = fld_path(schemas_dir).string();
    if (!file_exists(kp)) return out;

    std::vector<std::string> w;
    std::map<std::string, KeyDef> by_name;
    std::vector<std::string> order;   // catalog row order = order of declaration
    scan_active(kp, w, [&](const xbase::DbArea& a) {
        if (up_copy(get(a, "TABLE_NAME")) != table) return;
        KeyDef k;
        k.table = table;
        k.name = up_copy(get(a, "KEY_NAME"));
        k.kind = up_copy(get(a, "KEY_KIND"));
        if (k.kind.empty()) k.kind = "UNIQUE";
        k.nulls_distinct = up_copy(get(a, "NULLS")) != "N";
        k.origin = get(a, "ORIGIN");
        if (k.name.empty()) return;
        if (!by_name.count(k.name)) order.push_back(k.name);
        by_name[k.name] = std::move(k);
    });

    std::map<std::string, std::map<int, std::string>> parts;
    if (file_exists(fp)) {
        scan_active(fp, w, [&](const xbase::DbArea& a) {
            if (up_copy(get(a, "TABLE_NAME")) != table) return;
            int seq = 0;
            try { seq = std::stoi("0" + get(a, "KEY_SEQ")); } catch (...) {}
            parts[up_copy(get(a, "KEY_NAME"))][seq] = up_copy(get(a, "FIELD_NAME"));
        });
    }

    for (const auto& name : order) {
        KeyDef& k = by_name[name];
        const auto& p = parts[name];
        bool ok = !p.empty() && p.size() <= kMaxParts;
        int expect = 1;
        for (const auto& [seq, field] : p) {
            if (seq != expect++ || field.empty()) { ok = false; break; }
            k.fields.push_back(field);
        }
        if (!ok) {
            w.push_back("key " + table + "." + name + " has no parts or a gap in KEY_SEQ; skipped");
            continue;
        }
        out.push_back(std::move(k));
    }
    if (warnings) warnings->insert(warnings->end(), w.begin(), w.end());
    return out;
}

std::vector<KeyDef> keys_for_area(const xbase::DbArea& A, std::vector<std::string>* warnings)
{
    if (!A.isOpen()) return {};
    const std::string dir = dottalk::display::own_schemas_dir(A);
    if (dir.empty()) return {};
    return load_table_keys(dir, rules::table_name_for_area(A), warnings);
}

bool validate_key(const xbase::DbArea& A, const KeyDef& k, std::string& err)
{
    const std::string where = "key " + (k.name.empty() ? std::string("(unnamed)") : k.name);
    if (!is_ident(k.name) || k.name.size() > kMaxNameLen) {
        err = where + ": the name must be 1..32 letters, digits or _ and not start with a digit";
        return false;
    }
    if (k.name.rfind("PK_", 0) == 0) {
        err = where + ": names starting PK_ are kept for the primary key";
        return false;
    }
    if (k.fields.empty()) { err = where + ": names no fields"; return false; }
    if (k.fields.size() > kMaxParts) { err = where + ": has more than 15 fields"; return false; }
    const auto& fs_ = A.fields();
    std::set<std::string> seen;
    std::uint64_t bytes = 0;
    for (const auto& f : k.fields) {
        if (!seen.insert(f).second) { err = where + ": names " + f + " twice"; return false; }
        auto it = std::find_if(fs_.begin(), fs_.end(), [&](const auto& d) { return up_copy(d.name) == f; });
        if (it == fs_.end()) { err = where + ": " + f + " is not a field of the table"; return false; }
        const char t = static_cast<char>(std::toupper(static_cast<unsigned char>(it->type)));
        if (t == 'M' || t == 'G' || t == 'P' || t == 'W' || t == 'B') {
            err = where + ": " + f + " is a memo, general, picture or blob field and cannot be part of a key";
            return false;
        }
        bytes += static_cast<std::uint64_t>(it->length) + 1u;
    }
    if (bytes > 511u) {
        err = where + ": the key's fields are too long together (at most 511 bytes, each field's length plus one)";
        return false;
    }
    return true;
}

bool put_keys(const xbase::DbArea& A, const std::vector<KeyDef>& keys_in,
              int& written, int& unchanged, std::string& err)
{
    written = unchanged = 0;
    if (keys_in.empty()) return true;
    const std::string table = rules::table_name_for_area(A);
    std::vector<KeyDef> keys = keys_in;
    std::set<std::string> names;
    for (auto& k : keys) {
        k.table = table;
        k.name = up_copy(k.name);
        for (auto& f : k.fields) f = up_copy(f);
        if (!validate_key(A, k, err)) return false;
        if (!names.insert(k.name).second) { err = "key " + k.name + " is declared twice"; return false; }
    }
    const std::string dir = dottalk::display::own_schemas_dir(A);
    if (dir.empty()) {
        err = table + " has no database (no schemas folder above " + rules::table_dir_for_area(A) +
              ")";
        return false;
    }
    if (!ensure_catalog(dir, err)) return false;
    for (const auto& k : keys) {
        bool changed = false;
        if (!write_key(dir, k, changed, err)) return false;
        (changed ? written : unchanged)++;
    }
    return true;
}

} // namespace dottalk::keys
