// @dottalk.file v1
// subsystem: cli
// layer: helper
// owns:
// project: project.x64base.runtime
// lane: AIF-184
// owner: member.derald
// status: supported

// rule_catalog_write.cpp
// Writers for the per-database RULE catalog. Contract: rule_catalog_write.hpp.

#include "cli/rule_catalog_write.hpp"

#include "cli/append_fence.hpp"
#include "identity/identity_admin.hpp"
#include "xbase/dbf_create.hpp"
#include "xbase/field_name_policy.hpp"

#include <algorithm>
#include <cctype>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <set>
#include <sstream>

namespace fs = std::filesystem;

namespace dottalk::constraints::rules::write {
namespace {

std::string up_copy(std::string s)
{
    std::transform(s.begin(), s.end(), s.begin(),
        [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    return s;
}

std::string trim_copy(std::string s)
{
    std::size_t a = 0;
    while (a < s.size() && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
    std::size_t b = s.size();
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
    return s.substr(a, b - a);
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

std::string join_csv(const std::vector<std::string>& v)
{
    std::string out;
    for (std::size_t i = 0; i < v.size(); ++i) {
        if (i) out += ",";
        out += v[i];
    }
    return out;
}

using xbase::dbf_create::FieldSpec;

void add_c(std::vector<FieldSpec>& f, const char* n, std::uint32_t len)
{
    FieldSpec s; s.name = n; s.type = 'C'; s.len = len; s.dec = 0; f.push_back(s);
}

void add_n(std::vector<FieldSpec>& f, const char* n, std::uint32_t len)
{
    FieldSpec s; s.name = n; s.type = 'N'; s.len = len; s.dec = 0; f.push_back(s);
}

bool create_x64(const fs::path& path, const char* table, std::vector<FieldSpec> f, std::string& err)
{
    std::vector<std::string> names;
    for (const auto& s : f) names.push_back(s.name);
    const auto plans = xbase::field_name_policy::plan_x64_unique_fallback(names);
    for (std::size_t k = 0; k < f.size() && k < plans.size(); ++k) f[k].descriptor_name = plans[k].descriptor_name;
    return xbase::dbf_create::create_dbf(path.string(), table, f, xbase::dbf_create::Flavor::X64, err);
}

// SYSRULE: one row per named rule version.
std::vector<FieldSpec> sysrule_fields()
{
    std::vector<FieldSpec> f;
    add_n(f, "RULE_ID", 10);
    add_c(f, "RULE_NAME", 32);
    add_c(f, "REQUIRED", 1);
    add_c(f, "MIN_VAL", 40);
    add_c(f, "MAX_VAL", 40);
    add_c(f, "ENUM_VALS", 254);
    add_c(f, "PATTERN", 254);
    add_c(f, "DEF_VAL", 40);
    add_c(f, "MESSAGE", 120);
    add_c(f, "ACTIVE", 1);
    add_c(f, "VER_AT", 20);      // UTC, ISO-8601 with Z
    add_c(f, "BY_MEMBER", 48);
    add_c(f, "DESCR", 120);
    add_c(f, "ORIGIN", 254);     // provenance only (R-n flattening, R-o copies)
    return f;
}

// SYSRULEBIND: one row per bound field version. UNIQUE_FLG is AIF-184 P4.
std::vector<FieldSpec> sysrulebind_fields()
{
    std::vector<FieldSpec> f;
    add_n(f, "BIND_ID", 10);
    add_c(f, "TABLE_NAME", 64);
    add_c(f, "FIELD_NAME", 32);
    add_c(f, "RULE_NAME", 32);
    add_c(f, "MIN_VAL", 40);
    add_c(f, "MAX_VAL", 40);
    add_c(f, "ENUM_VALS", 254);
    add_c(f, "PATTERN", 254);
    add_c(f, "MESSAGE", 120);
    add_c(f, "REQ_OVR", 1);
    add_c(f, "UNIQUE_FLG", 1);
    add_c(f, "ACTIVE", 1);
    add_c(f, "VER_AT", 20);
    add_c(f, "BY_MEMBER", 48);
    add_c(f, "DEF_VAL", kMaxDefaultLen);   // AIF-184 RD3, last so older readers see the columns they know
    return f;
}

int idx1(const xbase::DbArea& a, const char* name)
{
    const auto& f = a.fields();
    for (std::size_t i = 0; i < f.size(); ++i) {
        if (up_copy(f[i].name) == name) return static_cast<int>(i) + 1;
    }
    return 0;
}

std::string get(const xbase::DbArea& a, const char* name)
{
    const int i = idx1(a, name);
    return i ? trim_copy(a.get(i)) : std::string();
}

bool put(xbase::DbArea& a, const char* name, const std::string& v, std::string& err)
{
    const int i = idx1(a, name);
    if (!i && v.empty()) return true;   // an older catalog without the column holds the same nothing
    if (!i) { err = std::string("RULE: catalog column missing: ") + name; return false; }
    if (!a.set(i, v)) { err = std::string("RULE: cannot set ") + name; return false; }
    return true;
}

bool open_rw(xbase::DbArea& a, const fs::path& p, std::string& err)
{
    try { a.open(p.string()); }
    catch (const std::exception& e) { err = "RULE: cannot open " + p.string() + ": " + e.what(); return false; }
    catch (...) { err = "RULE: cannot open " + p.string(); return false; }
    if (!a.isOpen()) { err = "RULE: cannot open " + p.string(); return false; }
    return true;
}

std::string opt_or_empty(const std::optional<std::string>& v) { return v ? *v : std::string(); }

// The column image of a rule / binding, in a fixed order, for change detection.
std::vector<std::pair<const char*, std::string>> rule_image(const RuleDef& r)
{
    return {
        {"REQUIRED", r.c.required ? "T" : ""},
        {"MIN_VAL", opt_or_empty(r.c.min_value)},
        {"MAX_VAL", opt_or_empty(r.c.max_value)},
        {"ENUM_VALS", join_csv(r.c.enum_values)},
        {"PATTERN", opt_or_empty(r.c.pattern)},
        {"DEF_VAL", opt_or_empty(r.c.default_value)},
        {"MESSAGE", r.c.message},
        {"DESCR", r.descr},
        {"ORIGIN", r.origin},
    };
}

std::vector<std::pair<const char*, std::string>> binding_image(const Binding& b)
{
    return {
        {"RULE_NAME", b.rule},
        {"MIN_VAL", opt_or_empty(b.ov.min_value)},
        {"MAX_VAL", opt_or_empty(b.ov.max_value)},
        {"ENUM_VALS", opt_or_empty(b.ov.enum_csv)},
        {"PATTERN", opt_or_empty(b.ov.pattern)},
        {"MESSAGE", opt_or_empty(b.ov.message)},
        {"REQ_OVR", opt_or_empty(b.ov.required)},
        {"UNIQUE_FLG", b.unique ? "T" : ""},
        {"DEF_VAL", opt_or_empty(b.ov.default_value)},
    };
}

// Supersede-or-append under one FLOCK. `match` picks the live row; `image` is
// the new content; `id_col` is the minted id column.
template <typename Match>
bool supersede(const fs::path& path, const char* id_col, Match&& match,
               const std::vector<std::pair<const char*, std::string>>& keys,
               const std::vector<std::pair<const char*, std::string>>& image,
               bool retire_only, bool& changed, bool& found, std::string& err)
{
    changed = false;
    found = false;
    xbase::DbArea a;
    if (!open_rw(a, path, err)) return false;
    bool ok = true;
    {
        cli::fence::TableFence fence(a);
        if (!fence.ready) {
            err = "RULE: " + path.filename().string() + " is busy" +
                  (fence.error.empty() ? std::string() : ": " + fence.error);
            a.close();
            return false;
        }
        std::uint64_t live = 0;
        long long max_id = 0;
        const std::uint64_t n = a.recCount64();
        for (std::uint64_t r = 1; r <= n; ++r) {
            if (!a.gotoRec64(r) || !a.readCurrent() || a.isDeleted()) continue;
            try { max_id = std::max(max_id, std::stoll("0" + get(a, id_col))); } catch (...) {}
            if (up_copy(get(a, "ACTIVE")) == "T" && match(a)) live = r;
        }
        found = live != 0;

        if (live && !retire_only) {
            a.gotoRec64(live);
            a.readCurrent();
            bool same = true;
            for (const auto& [col, v] : image) if (get(a, col) != trim_copy(v)) { same = false; break; }
            if (same) { a.close(); return true; }
        }
        if (retire_only && !live) { a.close(); return true; }

        if (live) {
            a.gotoRec64(live);
            a.readCurrent();
            ok = put(a, "ACTIVE", "F", err) && a.writeCurrent();
        }
        if (ok && !retire_only) {
            if (!cli::fence::append_fenced(a, &err)) ok = false;
            ok = ok && put(a, id_col, std::to_string(max_id + 1), err);
            for (const auto& [col, v] : keys) ok = ok && put(a, col, v, err);
            for (const auto& [col, v] : image) ok = ok && put(a, col, v, err);
            ok = ok && put(a, "ACTIVE", "T", err)
                    && put(a, "VER_AT", utc_now(), err)
                    && put(a, "BY_MEMBER", member_stamp(), err)
                    && a.writeCurrent();
        }
        changed = ok;
    }
    a.close();
    invalidate_cache();
    return ok;
}

bool default_fits(const std::optional<std::string>& v, std::string& err)
{
    if (!v || v->size() <= kMaxDefaultLen) return true;
    err = "RULE: a DEFAULT holds at most " + std::to_string(kMaxDefaultLen) + " characters; this one has " +
          std::to_string(v->size());
    return false;
}

// RD3: a SYSRULEBIND made before it has no DEF_VAL column. The first binding
// that needs one rebuilds the table with it: every row, history included, is
// copied into a new file that then takes the old one's place. A row another
// process adds between the copy and the swap shows as a longer old file, and
// then the old file goes back.
bool ensure_default_column(const fs::path& bind, std::string& err)
{
    const std::string busy = "RULE: SYSRULEBIND is in use, so the DEFAULT column could not be added; try again";
    fs::path fresh = bind, aside = bind;
    fresh.replace_filename("SYSRULEBIND_RD3NEW.dbf");
    aside.replace_filename("SYSRULEBIND_RD3OLD.dbf");
    std::error_code ec;
    std::uint64_t copied = 0;
    {
        xbase::DbArea from;
        if (!open_rw(from, bind, err)) return false;
        if (idx1(from, "DEF_VAL")) { from.close(); return true; }
        if (path_is_virtual(bind.string())) {
            from.close();
            err = "RULE: this database lives in memory and its rule table has no DEFAULT column; "
                  "set the default in the database on disk";
            return false;
        }
        if (fs::exists(aside, ec)) {
            from.close();
            err = "RULE: " + aside.string() + " is left from an interrupted upgrade; check it, then remove it";
            return false;
        }
        cli::fence::TableFence fence(from);
        if (!fence.ready) { from.close(); err = busy; return false; }
        fs::remove(fresh, ec);
        bool ok = create_x64(fresh, "SYSRULEBIND", sysrulebind_fields(), err);
        xbase::DbArea to;
        ok = ok && open_rw(to, fresh, err);
        copied = from.recCount64();
        for (std::uint64_t r = 1; ok && r <= copied; ++r) {
            ok = from.gotoRec64(r) && from.readCurrent() && cli::fence::append_fenced(to, &err);
            for (const auto& f : from.fields()) ok = ok && put(to, f.name.c_str(), get(from, f.name.c_str()), err);
            ok = ok && to.writeCurrent();
            if (ok && from.isDeleted()) ok = to.deleteCurrent();
        }
        if (to.isOpen()) to.close();
        from.close();
        if (!ok) {
            if (err.empty()) err = "RULE: SYSRULEBIND could not be copied to add the DEFAULT column";
            fs::remove(fresh, ec);
            return false;
        }
    }
    fs::rename(bind, aside, ec);
    if (ec) { fs::remove(fresh, ec); err = busy; return false; }
    bool same = false;
    try {
        xbase::DbArea old;
        old.open(aside.string(), xbase::DbArea::OpenMode::ReadOnly);
        same = old.recCount64() == copied;
        old.close();
    } catch (...) {}
    if (same) fs::rename(fresh, bind, ec);
    if (!same || ec) {
        std::error_code back;
        fs::rename(aside, bind, back);
        fs::remove(fresh, back);
        err = busy;
        return false;
    }
    fs::remove(aside, ec);
    invalidate_cache();
    return true;
}

std::string meta_line(const char* key, const std::string& v, std::vector<std::string>& notes,
                      const std::string& where)
{
    if (v.find('#') != std::string::npos || v.find(';') != std::string::npos) {
        notes.push_back("EXPORT: " + where + " " + key + " contains # or ;, which the text "
                        "format reads as a comment; check the exported line");
    }
    return std::string(key) + "=" + v + "\n";
}

} // namespace

bool ensure_catalog(const std::string& schemas_dir, std::string& err)
{
    const fs::path dir(schemas_dir);
    std::error_code ec;
    // A RAM schemas folder (P3) is not a real directory: the VFS holds files.
    if (!path_is_virtual((dir / "x").string()) && !fs::is_directory(dir, ec)) {
        err = "RULE: no schemas folder at " + dir.string();
        return false;
    }
    const fs::path rule = dir / "SYSRULE.dbf";
    const fs::path bind = dir / "SYSRULEBIND.dbf";
    if (!rule_file_exists(rule.string()) && !create_x64(rule, "SYSRULE", sysrule_fields(), err)) return false;
    if (!rule_file_exists(bind.string()) && !create_x64(bind, "SYSRULEBIND", sysrulebind_fields(), err)) return false;
    invalidate_cache();
    return true;
}

bool put_rule(const std::string& schemas_dir, const RuleDef& r, bool& changed, std::string& err)
{
    if (!default_fits(r.c.default_value, err)) return false;
    if (!ensure_catalog(schemas_dir, err)) return false;
    const std::string name = up_copy(r.name);
    bool found = false;
    return supersede(fs::path(schemas_dir) / "SYSRULE.dbf", "RULE_ID",
                     [&](const xbase::DbArea& a) { return up_copy(get(a, "RULE_NAME")) == name; },
                     {{"RULE_NAME", name}}, rule_image(r), false, changed, found, err);
}

bool drop_rule(const std::string& schemas_dir, const std::string& name_raw, std::string& err)
{
    const std::string name = up_copy(name_raw);
    const auto db = load_database(schemas_dir);
    for (const auto& [table, fields] : db->bindings) {
        for (const auto& [field, b] : fields) {
            if (b.rule == name) {
                err = "RULE DROP: " + name + " is bound to " + table + "." + field +
                      "; UNBIND it first";
                return false;
            }
        }
    }
    if (db->rules.find(name) == db->rules.end()) {
        err = "RULE DROP: no rule " + name + " in " + schemas_dir;
        return false;
    }
    bool changed = false, found = false;
    return supersede(fs::path(schemas_dir) / "SYSRULE.dbf", "RULE_ID",
                     [&](const xbase::DbArea& a) { return up_copy(get(a, "RULE_NAME")) == name; },
                     {}, {}, true, changed, found, err);
}

bool put_binding(const std::string& schemas_dir, const Binding& b, bool& changed, std::string& err)
{
    if (!default_fits(b.ov.default_value, err)) return false;
    if (!ensure_catalog(schemas_dir, err)) return false;
    if (b.ov.default_value && !ensure_default_column(fs::path(schemas_dir) / "SYSRULEBIND.dbf", err)) return false;
    const std::string table = up_copy(b.table), field = up_copy(b.field);
    bool found = false;
    return supersede(fs::path(schemas_dir) / "SYSRULEBIND.dbf", "BIND_ID",
                     [&](const xbase::DbArea& a) {
                         return up_copy(get(a, "TABLE_NAME")) == table && up_copy(get(a, "FIELD_NAME")) == field;
                     },
                     {{"TABLE_NAME", table}, {"FIELD_NAME", field}}, binding_image(b),
                     false, changed, found, err);
}

bool drop_binding(const std::string& schemas_dir, const std::string& table_raw,
                  const std::string& field_raw, bool& found, std::string& err)
{
    const std::string table = up_copy(table_raw), field = up_copy(field_raw);
    found = false;
    const fs::path p = fs::path(schemas_dir) / "SYSRULEBIND.dbf";
    if (!rule_file_exists(p.string())) return true;
    bool changed = false;
    return supersede(p, "BIND_ID",
                     [&](const xbase::DbArea& a) {
                         return up_copy(get(a, "TABLE_NAME")) == table && up_copy(get(a, "FIELD_NAME")) == field;
                     },
                     {}, {}, true, changed, found, err);
}

bool import_text(const std::string& schemas_dir, Report& rep, std::string& err)
{
    const fs::path dir(schemas_dir);
    std::vector<std::string> warnings;
    const auto rules = parse_rules_meta((dir / "rules.meta").string(), &warnings);
    std::map<std::string, std::map<std::string, Binding>> bindings;
    std::error_code ec;
    if (fs::is_directory(dir / "tables", ec)) bindings = parse_table_rules_dir((dir / "tables").string(), &warnings);
    for (const auto& w : warnings) rep.notes.push_back("IMPORT: " + w);

    if (rules.empty() && bindings.empty()) {
        err = "RULE IMPORT: nothing to import in " + dir.string() + " (no rules.meta, no tables/*.rules)";
        return false;
    }
    if (!ensure_catalog(schemas_dir, err)) return false;

    for (const auto& [name, r] : rules) {
        for (const auto& s : r.skipped) {
            rep.notes.push_back("IMPORT: rule " + name + " sets " + s + "; not imported (PRIMARY lives in "
                                "the x64 header, UNIQUE on a binding)");
        }
        bool changed = false;
        if (!put_rule(schemas_dir, r, changed, err)) return false;
        changed ? ++rep.rules_written : ++rep.rules_unchanged;
    }
    for (const auto& [table, fields] : bindings) {
        for (const auto& [field, b] : fields) {
            bool changed = false;
            if (!put_binding(schemas_dir, b, changed, err)) return false;
            changed ? ++rep.bindings_written : ++rep.bindings_unchanged;
        }
    }
    return true;
}

bool export_text(const std::string& schemas_dir, const std::string& out_schemas_dir,
                 bool confirm, Report& rep, std::string& err)
{
    const auto db = load_database(schemas_dir);
    if (db->kind != SourceKind::Catalog) {
        err = "RULE EXPORT: " + schemas_dir + " has no rule catalog (SYSRULEBIND.dbf); nothing to export";
        return false;
    }
    const fs::path out(out_schemas_dir);
    std::error_code ec;
    fs::create_directories(out / "tables", ec);

    std::vector<fs::path> targets{out / "rules.meta"};
    for (const auto& [table, fields] : db->bindings) targets.push_back(out / "tables" / (table + ".rules"));
    if (!confirm) {
        std::vector<std::string> existing;
        for (const auto& t : targets) if (fs::exists(t, ec)) existing.push_back(t.string());
        if (!existing.empty()) {
            err = "RULE EXPORT: would replace " + std::to_string(existing.size()) +
                  " file(s), first " + existing.front() + "; add CONFIRM";
            return false;
        }
    }

    std::ostringstream meta;
    meta << "# Exported by RULE EXPORT from " << schemas_dir << " at " << utc_now() << "\n";
    for (const auto& [name, r] : db->rules) {
        const std::string where = "rule " + name;
        meta << "\n[RULE " << name << "]\n";
        if (r.c.required) meta << "REQUIRED=1\n";
        if (r.c.min_value) meta << meta_line("MIN", *r.c.min_value, rep.notes, where);
        if (r.c.max_value) meta << meta_line("MAX", *r.c.max_value, rep.notes, where);
        if (!r.c.enum_values.empty()) meta << meta_line("ENUM", join_csv(r.c.enum_values), rep.notes, where);
        if (r.c.pattern) meta << meta_line("PATTERN", *r.c.pattern, rep.notes, where);
        if (r.c.default_value) meta << meta_line("DEFAULT", *r.c.default_value, rep.notes, where);
        if (!r.descr.empty()) meta << meta_line("DESCR", r.descr, rep.notes, where);
        if (!r.origin.empty()) meta << meta_line("ORIGIN", r.origin, rep.notes, where);
        if (!r.c.message.empty()) meta << meta_line("MESSAGE", r.c.message, rep.notes, where);
        ++rep.rules_written;
    }
    {
        std::ofstream f(out / "rules.meta", std::ios::binary | std::ios::trunc);
        if (!f) { err = "RULE EXPORT: cannot write " + (out / "rules.meta").string(); return false; }
        f << meta.str();
    }

    for (const auto& [table, fields] : db->bindings) {
        std::ostringstream t;
        t << "[TABLE " << table << "]\n";
        for (const auto& [field, b] : fields) {
            t << field << "=" << b.rule;
            auto kv = [&](const char* k, const std::optional<std::string>& v) {
                if (v) t << " " << k << "=" << *v;
            };
            kv("MIN", b.ov.min_value);
            kv("MAX", b.ov.max_value);
            kv("ENUM", b.ov.enum_csv);
            kv("PATTERN", b.ov.pattern);
            kv("REQUIRED", b.ov.required);
            if (b.ov.default_value) {
                const std::string& d = *b.ov.default_value;
                const bool quote = d.find_first_of(" \t#;") != std::string::npos;
                t << " DEFAULT=" << (quote ? "\"" + d + "\"" : d);
                if (d.find('"') != std::string::npos)
                    rep.notes.push_back("EXPORT: " + table + "." + field + " DEFAULT contains a quote; "
                                        "check the exported line");
            }
            if (b.unique) t << " UNIQUE";   // before MESSAGE, which runs to end of line
            if (b.ov.message) t << " MESSAGE=" << *b.ov.message;
            t << "\n";
            ++rep.bindings_written;
        }
        const fs::path p = out / "tables" / (table + ".rules");
        std::ofstream f(p, std::ios::binary | std::ios::trunc);
        if (!f) { err = "RULE EXPORT: cannot write " + p.string(); return false; }
        f << t.str();
    }
    return true;
}

// ---- P4: the UNIQUE flag on a binding (R-f) ----------------------------------
bool set_unique(const std::string& schemas_dir, const std::string& table_raw, const std::string& field_raw,
                bool on, bool& changed, std::string& err)
{
    changed = false;
    const std::string table = up_copy(table_raw), field = up_copy(field_raw);
    Binding b;
    b.table = table; b.field = field;
    const auto db = load_database(schemas_dir);
    if (auto t = db->bindings.find(table); t != db->bindings.end()) {
        if (auto f = t->second.find(field); f != t->second.end()) b = f->second;
    }
    if (b.unique == on) return true;
    b.unique = on;
    if (!on && b.rule.empty() && !b.ov.any()) {
        bool found = false;
        if (!drop_binding(schemas_dir, table, field, found, err)) return false;
        changed = found;
        return true;
    }
    return put_binding(schemas_dir, b, changed, err);
}

// ---- P4: copies carry their rules (R-o) -------------------------------------
bool carry_rules(const std::string& src_table_raw, const std::string& src_dir,
                 const std::string& dst_table_raw, const std::string& dst_dir,
                 CarryResult& out, std::string& err)
{
    out = CarryResult{};
    const std::string src_table = up_copy(src_table_raw), dst_table = up_copy(dst_table_raw);
    const auto src_chain = schemas_chain_for_dir(src_dir);
    if (src_chain.empty()) return true;
    const auto src_own = load_database(src_chain.front());
    out.source_is_catalog = src_own->kind == SourceKind::Catalog;
    const auto t = src_own->bindings.find(src_table);
    if (t == src_own->bindings.end() || t->second.empty()) return true;
    out.source_has_rules = true;

    const auto dst_chain = schemas_chain_for_dir(dst_dir);
    if (dst_chain.empty()) {
        out.skipped = true;
        out.why = "the destination sits in no database (no schemas folder above it)";
        return true;
    }
    out.dest_dir = dst_chain.front();
    const auto dst_own = load_database(dst_chain.front());
    if (dst_own->kind != SourceKind::Catalog) {
        out.skipped = true;
        out.why = "the destination database keeps its rules as text (" + dst_chain.front() +
                  "); RULE IMPORT there makes it a catalog";
        return true;
    }

    auto visible = [&](const std::string& rule) {
        for (const auto& d : dst_chain) if (load_database(d)->rules.count(rule)) return true;
        return false;
    };
    std::set<std::string> copied;
    for (const auto& [field, b] : t->second) {
        if (!b.rule.empty() && !visible(b.rule) && !copied.count(b.rule)) {
            for (const auto& d : src_chain) {
                const auto db = load_database(d);
                const auto r = db->rules.find(b.rule);
                if (r == db->rules.end()) continue;
                RuleDef def = r->second;
                if (def.origin.empty()) def.origin = d;
                bool changed = false;
                if (!put_rule(dst_chain.front(), def, changed, err)) return false;
                if (changed) ++out.rules;
                copied.insert(b.rule);
                break;
            }
        }
        Binding nb = b;
        nb.table = dst_table;
        bool changed = false;
        if (!put_binding(dst_chain.front(), nb, changed, err)) return false;
        if (changed) ++out.bindings;
    }
    return true;
}

bool copy_would_drop_rules(const std::string& src_table, const std::string& src_dir,
                           const std::string& dst_dir)
{
    const auto src_chain = schemas_chain_for_dir(src_dir);
    if (src_chain.empty()) return false;
    const auto own = load_database(src_chain.front());
    if (own->kind != SourceKind::Catalog) return false;
    const auto t = own->bindings.find(up_copy(src_table));
    if (t == own->bindings.end() || t->second.empty()) return false;
    return schemas_chain_for_dir(dst_dir).empty();
}

std::string carry_destination(const std::string& src_table, const std::string& src_dir,
                              const std::string& dst_dir)
{
    const auto src_chain = schemas_chain_for_dir(src_dir);
    const auto dst_chain = schemas_chain_for_dir(dst_dir);
    if (src_chain.empty() || dst_chain.empty()) return {};
    const auto own = load_database(src_chain.front());
    const auto t = own->bindings.find(up_copy(src_table));
    if (t == own->bindings.end() || t->second.empty()) return {};
    return load_database(dst_chain.front())->kind == SourceKind::Catalog ? dst_chain.front() : std::string();
}

void carry_rules_and_report(const char* verb, const std::string& src_table, const std::string& src_dir,
                            const std::string& dst_table, const std::string& dst_dir,
                            bool without_rules)
{
    if (without_rules) {
        std::cout << verb << ": rules not carried (WITHOUT RULES)" << "\n";
        return;
    }
    CarryResult r;
    std::string err;
    if (!carry_rules(src_table, src_dir, dst_table, dst_dir, r, err)) {
        std::cout << verb << ": the table was written but its rules were not carried: " << err << "\n";
        return;
    }
    if (!r.source_has_rules) return;
    if (r.skipped) {
        if (r.source_is_catalog)
            std::cout << verb << ": rules not carried -- " << r.why << "\n";
        return;
    }
    std::cout << verb << ": rules carried to " << r.dest_dir << ": " << r.bindings << " binding(s)"
              << (r.rules ? (", " + std::to_string(r.rules) + " rule(s) copied in") : std::string()) << "\n";
}

// ---- P3: the flat catalog a MINIDB or a RAM hydration carries (R-n) ---------
bool derive_flat_catalog(const std::vector<FlatSource>& tables, const std::string& out_schemas_dir,
                         Report& rep, std::string& err)
{
    std::set<std::string> seen_tables;
    std::map<std::string, RuleDef> rules_out;          // name -> definition
    std::map<std::string, std::string> rule_from;      // name -> the schemas folder it came from
    std::vector<Binding> binds_out;

    for (const auto& src : tables) {
        const std::string table = up_copy(src.table);
        if (table.empty()) continue;
        if (!seen_tables.insert(table).second) {
            rep.notes.push_back("table name " + table + " appears twice in the scope; "
                                "the first one's bindings are carried");
            continue;
        }
        const auto chain = schemas_chain_for_dir(src.table_dir);
        if (chain.empty()) continue;
        const auto own = load_database(chain.front());
        const auto t = own->bindings.find(table);
        if (t == own->bindings.end()) continue;
        for (const auto& [field, b] : t->second) {
            binds_out.push_back(b);
            if (b.rule.empty()) continue;
            bool found = false;
            for (const auto& dir : chain) {
                const auto db = load_database(dir);
                const auto r = db->rules.find(b.rule);
                if (r == db->rules.end()) continue;
                found = true;
                const auto prior = rule_from.find(b.rule);
                if (prior == rule_from.end()) {
                    RuleDef d = r->second;
                    if (d.origin.empty()) d.origin = dir;   // an earlier flattening keeps its own
                    rules_out[b.rule] = d;
                    rule_from[b.rule] = dir;
                } else if (prior->second != dir) {
                    rep.notes.push_back("rule " + b.rule + " is defined in both " + prior->second +
                                        " and " + dir + "; the container keeps the first");
                }
                break;
            }
            if (!found) {
                rep.notes.push_back("rule " + b.rule + " bound to " + table + "." + field +
                                    " is defined nowhere; the binding is carried as is");
            }
        }
    }
    if (binds_out.empty()) return true;

    for (const auto& [name, d] : rules_out) {
        bool changed = false;
        if (!put_rule(out_schemas_dir, d, changed, err)) return false;
        ++(changed ? rep.rules_written : rep.rules_unchanged);
    }
    for (const auto& b : binds_out) {
        bool changed = false;
        if (!put_binding(out_schemas_dir, b, changed, err)) return false;
        ++(changed ? rep.bindings_written : rep.bindings_unchanged);
    }
    return true;
}

} // namespace dottalk::constraints::rules::write
