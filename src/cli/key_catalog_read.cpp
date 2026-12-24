// @dottalk.file v1
// subsystem: cli
// layer: implementation
// owns: reading the per-database key catalog (SYSKEY, SYSKEYFLD)
// project: project.x64base.runtime
// lane: composite-keys
// owner: member.derald
// status: experimental

// key_catalog_read.cpp -- the read side of include/cli/key_catalog.hpp.
// Split from key_catalog.cpp (DQ-0149 K4, 2026-12-23 PT) so the SQL core
// (the ODBC driver and x64base_sqld) can find a table's keys without the
// catalog writer, which needs the identity layer and the DBF creator.

#include "cli/key_catalog.hpp"
#include "cli/display_catalog_read.hpp"
#include "cli/rule_catalog.hpp"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <map>
#include <set>

namespace fs = std::filesystem;
namespace rules = dottalk::constraints::rules;
using namespace dottalk::display::detail;

namespace dottalk::keys {

namespace {

fs::path key_path(const std::string& dir) { return fs::path(dir) / (std::string(kKeyTable) + ".dbf"); }
fs::path fld_path(const std::string& dir) { return fs::path(dir) / (std::string(kKeyFldTable) + ".dbf"); }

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

} // namespace dottalk::keys
