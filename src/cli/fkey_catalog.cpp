// @dottalk.file v1
// subsystem: cli
// layer: implementation
// owns: writing the foreign key catalog (SYSFKEY, SYSFKEYFLD)
// project: project.x64base.runtime
// lane: AIF-184
// owner: member.derald
// status: experimental

// fkey_catalog.cpp -- the write side of include/cli/foreign_keys.hpp. Written
// as key_catalog.cpp is: one row per version, supersede-or-append under one
// table lock, no row edited in place but for ACTIVE. Every change adds a row,
// a drop included (ACTIVE = F, ORIGIN says so), so the file's size always
// changes and a reader's cached copy is never taken for current.

#include "cli/foreign_keys.hpp"
#include "cli/append_fence.hpp"
#include "cli/display_catalog_read.hpp"
#include "cli/rule_catalog.hpp"
#include "identity/identity_admin.hpp"
#include "xbase/dbf_create.hpp"
#include "xbase/field_name_policy.hpp"

#include <algorithm>
#include <ctime>
#include <functional>

namespace fs = std::filesystem;
namespace rules = dottalk::constraints::rules;
using namespace dottalk::display::detail;

namespace dottalk::fkeys {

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

std::vector<FieldSpec> fkey_fields()
{
    std::vector<FieldSpec> f;
    add_n(f, "FKEY_ID", 10);
    add_c(f, "TABLE_NAME", 64);
    add_c(f, "TABLE_DIR", 128);
    add_c(f, "FKEY_NAME", 64);
    add_c(f, "PARENT_NAME", 64);
    add_c(f, "PARENT_KEY", 32);
    add_c(f, "ON_DELETE", 8);
    add_c(f, "ON_UPDATE", 8);
    add_c(f, "ENFORCE", 4);
    add_c(f, "ORIGIN", 254);
    add_history(f);
    return f;
}

std::vector<FieldSpec> fkeyfld_fields()
{
    std::vector<FieldSpec> f;
    add_n(f, "FKFLD_ID", 10);
    add_c(f, "TABLE_NAME", 64);
    add_c(f, "TABLE_DIR", 128);
    add_c(f, "FKEY_NAME", 64);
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

fs::path cat_path(const std::string& dir, const char* t) { return fs::path(dir) / (std::string(t) + ".dbf"); }

bool ensure_catalog(const std::string& schemas_dir, std::string& err)
{
    const fs::path dir(schemas_dir);
    std::error_code ec;
    if (!rules::path_is_virtual((dir / "x").string()) && !fs::is_directory(dir, ec)) {
        err = "FKEY: no schemas folder at " + dir.string();
        return false;
    }
    // The field table first: a reader that sees SYSFKEY expects both.
    const fs::path fld = cat_path(schemas_dir, kFkeyFldTable), key = cat_path(schemas_dir, kFkeyTable);
    if (!file_exists(fld.string()) && !create_x64(fld, kFkeyFldTable, fkeyfld_fields(), err)) return false;
    if (!file_exists(key.string()) && !create_x64(key, kFkeyTable, fkey_fields(), err)) return false;
    return true;
}

bool put(xbase::DbArea& a, const char* name, const std::string& v, std::string& err)
{
    const int i = idx1(a, name);
    if (!i) { err = std::string("FKEY: catalog column missing: ") + name; return false; }
    if (!a.set(i, v)) { err = std::string("FKEY: cannot set ") + name; return false; }
    return true;
}

bool open_rw(xbase::DbArea& a, const fs::path& p, std::string& err)
{
    try { a.open(p.string()); }
    catch (const std::exception& e) { err = "FKEY: cannot open " + p.string() + ": " + e.what(); return false; }
    catch (...) { err = "FKEY: cannot open " + p.string(); return false; }
    if (!a.isOpen()) { err = "FKEY: cannot open " + p.string(); return false; }
    return true;
}

bool stamp_new_row(xbase::DbArea& a, const char* id_col, long long id, std::string& err)
{
    if (!cli::fence::append_fenced(a, &err)) return false;
    return put(a, id_col, std::to_string(id), err) && put(a, "ACTIVE", "T", err) &&
           put(a, "VER_AT", utc_now(), err) && put(a, "BY_MEMBER", member_stamp(), err);
}

// Retire the live rows of `k` in one catalog table, then let `append` add the
// new ones, all under one table lock.
bool supersede(const fs::path& path, const char* id_col, const FKeyDef& k,
               const std::function<bool(xbase::DbArea&, long long, std::string&)>& append, std::string& err)
{
    xbase::DbArea a;
    if (!open_rw(a, path, err)) return false;
    bool ok = true;
    {
        cli::fence::TableFence fence(a);
        if (!fence.ready) { err = "FKEY: " + path.stem().string() + " is busy: " + fence.error; a.close(); return false; }
        long long max_id = 0;
        const std::uint64_t n = a.recCount64();
        for (std::uint64_t r = 1; ok && r <= n; ++r) {
            if (!a.gotoRec64(r) || !a.readCurrent() || a.isDeleted()) continue;
            try { max_id = std::max(max_id, std::stoll("0" + get(a, id_col))); } catch (...) {}
            if (up_copy(get(a, "ACTIVE")) == "T" && up_copy(get(a, "TABLE_NAME")) == k.table &&
                get(a, "TABLE_DIR") == k.dir && up_copy(get(a, "FKEY_NAME")) == k.name)
                ok = put(a, "ACTIVE", "F", err) && a.writeCurrent();
        }
        ok = ok && append(a, max_id + 1, err);
    }
    a.close();
    if (!ok && err.empty()) err = "FKEY: could not write " + path.string();
    return ok;
}

bool put_names(xbase::DbArea& a, const FKeyDef& k, std::string& err)
{
    return put(a, "TABLE_NAME", k.table, err) && put(a, "TABLE_DIR", k.dir, err) && put(a, "FKEY_NAME", k.name, err);
}

bool put_key_row(xbase::DbArea& a, long long id, const FKeyDef& k, bool active, std::string& err)
{
    return stamp_new_row(a, "FKEY_ID", id, err) && put_names(a, k, err) &&
           put(a, "PARENT_NAME", k.parent, err) && put(a, "PARENT_KEY", k.parent_key, err) &&
           put(a, "ON_DELETE", k.on_delete, err) && put(a, "ON_UPDATE", k.on_update, err) &&
           put(a, "ENFORCE", k.hard ? "HARD" : "SOFT", err) && put(a, "ORIGIN", k.origin, err) &&
           (active || put(a, "ACTIVE", "F", err)) && a.writeCurrent();
}

} // namespace

std::string relative_dir(const std::string& schemas_dir, const std::string& table_dir)
{
    if (rules::path_is_virtual((fs::path(table_dir) / "x").string())) return ".";
    std::error_code ec;
    const fs::path base = fs::weakly_canonical(schemas_dir, ec);
    const fs::path to = fs::weakly_canonical(table_dir, ec);
    const fs::path rel = to.lexically_relative(base);
    return rel.empty() ? to.generic_string() : rel.generic_string();
}

bool bind_parent(const xbase::DbArea& child, FKeyDef& k, const std::vector<std::string>& parent_fields,
                 std::string& err, const std::vector<dottalk::keys::KeyDef>& declared)
{
    if (k.fields.empty() || k.fields.size() != parent_fields.size()) {
        err = "it names " + std::to_string(k.fields.size()) + " child field(s) and " +
              std::to_string(parent_fields.size()) + " parent field(s)";
        return false;
    }
    for (const auto& f : k.fields) {
        const auto& d = child.fields();
        const auto at = std::find_if(d.begin(), d.end(), [&](const auto& x) { return up_copy(x.name) == f; });
        if (at == d.end()) { err = k.table + " has no field " + f; return false; }
        const std::string t = up_copy(std::string(1, at->type));
        if (t == "M" || t == "G" || t == "P" || t == "W") {
            err = k.table + "." + f + " is a memo field and cannot refer to a key";
            return false;
        }
    }
    const fs::path file = table_file(rules::table_dir_for_area(child), k.parent);
    if (file.empty()) { err = "table " + k.parent + " does not exist yet"; return false; }
    xbase::DbArea p;
    if (!open_rw(p, file, err)) return false;
    // The candidate keys, each as its field names in key order.
    std::vector<std::pair<std::string, std::vector<std::string>>> keys;
    {
        std::vector<std::string> pk;
        for (int f1 : p.primaryKeyFields()) pk.push_back(up_copy(p.fields()[static_cast<std::size_t>(f1 - 1)].name));
        if (!pk.empty()) keys.emplace_back(kPrimaryWord, pk);
        for (const auto& u : dottalk::keys::keys_for_area(p)) keys.emplace_back(u.name, u.fields);
        if (k.parent == k.table) for (const auto& u : declared) keys.emplace_back(u.name, u.fields);
    }
    p.close();
    for (const auto& [name, key] : keys) {
        if (key.size() != parent_fields.size()) continue;
        std::vector<std::string> ordered;
        for (const auto& f : key) {
            const auto at = std::find(parent_fields.begin(), parent_fields.end(), f);
            if (at == parent_fields.end()) break;
            ordered.push_back(k.fields[static_cast<std::size_t>(at - parent_fields.begin())]);
        }
        if (ordered.size() != key.size()) continue;
        k.parent_key = name;
        k.fields = ordered;
        k.parent_fields = key;
        return true;
    }
    err = k.parent + " (" + join_fields(parent_fields) + ") is not a primary or unique key";
    return false;
}

bool put_fkey(const std::string& schemas_dir, const FKeyDef& k, bool& changed, std::string& err)
{
    changed = false;
    if (k.table.size() > 64 || k.name.size() > 64 || k.parent.size() > 64 || k.dir.size() > 128) {
        err = "foreign key " + k.name + ": a name is longer than 64 characters, or the tables' folder than 128";
        return false;
    }
    if (!ensure_catalog(schemas_dir, err)) return false;
    std::vector<FKeyDef> now;
    if (!load_database(schemas_dir, now, err)) return false;
    bool same_fields = false;
    for (const auto& s : now) {
        if (s.table != k.table || s.dir != k.dir || s.name != k.name) continue;
        same_fields = s.fields == k.fields;
        if (same_fields && s.parent == k.parent && s.parent_key == k.parent_key && s.on_delete == k.on_delete &&
            s.on_update == k.on_update && s.hard == k.hard) return true;
    }
    if (!same_fields &&
        !supersede(cat_path(schemas_dir, kFkeyFldTable), "FKFLD_ID", k,
                   [&](xbase::DbArea& a, long long id, std::string& e) {
                       for (std::size_t i = 0; i < k.fields.size(); ++i)
                           if (!stamp_new_row(a, "FKFLD_ID", id + static_cast<long long>(i), e) || !put_names(a, k, e) ||
                               !put(a, "KEY_SEQ", std::to_string(i + 1), e) ||
                               !put(a, "FIELD_NAME", k.fields[i], e) || !a.writeCurrent()) return false;
                       return true;
                   }, err)) return false;
    changed = supersede(cat_path(schemas_dir, kFkeyTable), "FKEY_ID", k,
                        [&](xbase::DbArea& a, long long id, std::string& e) { return put_key_row(a, id, k, true, e); }, err);
    return changed;
}

bool drop_fkey(const std::string& schemas_dir, const FKeyDef& k, std::string& err)
{
    FKeyDef gone = k;
    gone.origin = "DROPPED";
    // The key row first: a field row without its key is ignored, a key without
    // its fields is an unreadable catalog.
    return supersede(cat_path(schemas_dir, kFkeyTable), "FKEY_ID", k,
                     [&](xbase::DbArea& a, long long id, std::string& e) { return put_key_row(a, id, gone, false, e); }, err) &&
           supersede(cat_path(schemas_dir, kFkeyFldTable), "FKFLD_ID", k,
                     [](xbase::DbArea&, long long, std::string&) { return true; }, err);
}

bool drop_table_fkeys(const std::string& schemas_dir, const std::string& table_dir,
                      const std::string& table, int& dropped, std::string& err)
{
    dropped = 0;
    std::vector<FKeyDef> now;
    if (!load_database(schemas_dir, now, err)) return false;
    const std::string dir = relative_dir(schemas_dir, table_dir);
    for (const auto& k : now) {
        if (k.table != up_copy(table) || k.dir != dir) continue;
        if (!drop_fkey(schemas_dir, k, err)) return false;
        ++dropped;
    }
    return true;
}

} // namespace dottalk::fkeys
