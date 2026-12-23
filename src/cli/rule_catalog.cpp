// @dottalk.file v1
// subsystem: cli
// layer: helper
// owns:
// project: project.x64base.runtime
// lane: AIF-184
// owner: member.derald
// status: supported

// rule_catalog.cpp
// DotTalk++ RULE catalog resolver. Contract: rule_catalog.hpp.

#include "cli/rule_catalog.hpp"
#include "common/path_state.hpp"
#include "xbase/ramfs.hpp"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <map>
#include <mutex>
#include <optional>
#include <sstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;

namespace dottalk::constraints::rules {
namespace {

std::string trim_copy(std::string s)
{
    std::size_t a = 0;
    while (a < s.size() && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
    std::size_t b = s.size();
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
    return s.substr(a, b - a);
}

std::string up_copy(std::string s)
{
    std::transform(s.begin(), s.end(), s.begin(),
        [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    return s;
}

// RAM residence (AIF-184 P3). A table hydrated into the RAM VFS lives at a
// path under the mounted RAM root; its catalog, carried in the container,
// lives in the VFS too. xbase::ramfs holds files, not folders, so a RAM
// schemas folder EXISTS exactly when it holds a catalog table.
std::string abs_norm(const fs::path& p)
{
    std::error_code ec;
    fs::path a = p.is_absolute() ? p : fs::absolute(p, ec);
    if (ec) a = p;
    return a.lexically_normal().string();
}

bool virtual_path(const fs::path& p)
{
    return xbase::ramfs::is_virtual(abs_norm(p));
}

bool file_exists(const fs::path& p)
{
    if (virtual_path(p)) return xbase::ramfs::exists(abs_norm(p));
    std::error_code ec;
    return fs::exists(p, ec) && fs::is_regular_file(p, ec);
}

bool dir_exists(const fs::path& p)
{
    if (virtual_path(p / "x")) {
        return file_exists(p / "SYSRULEBIND.dbf") || file_exists(p / "SYSRULE.dbf");
    }
    std::error_code ec;
    return fs::exists(p, ec) && fs::is_directory(p, ec);
}

std::vector<std::string> split_csv(const std::string& raw)
{
    std::vector<std::string> out;
    std::string cur;
    std::istringstream in(raw);
    while (std::getline(in, cur, ',')) {
        cur = trim_copy(cur);
        if (!cur.empty()) out.push_back(cur);
    }
    return out;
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

// Simple INI comments. # or ; outside double quotes ends the line, so a
// PATTERN with either character must avoid them (first-pass limit, unchanged).
std::string strip_inline_comment(std::string s)
{
    bool in_quote = false;
    for (std::size_t i = 0; i < s.size(); ++i) {
        const char ch = s[i];
        if (ch == '"') in_quote = !in_quote;
        if (!in_quote && (ch == '#' || ch == ';')) return trim_copy(s.substr(0, i));
    }
    return trim_copy(s);
}

std::string normalize_pattern_token(const std::string& raw)
{
    const std::string s = trim_copy(raw);
    if (up_copy(s) == "BASIC-EMAIL" || up_copy(s) == "EMAIL") {
        return R"(^[^@\s]+@[^@\s]+\.[^@\s]+$)";
    }
    return s;
}

bool truthy(const std::string& v)
{
    const std::string u = up_copy(trim_copy(v));
    return u == "1" || u == "T" || u == "TRUE" || u == "Y" || u == "YES" || u == "ON";
}

void apply_rule_property(RuleDef& r, const std::string& key_raw, const std::string& value_raw)
{
    FieldConstraint& c = r.c;
    const std::string key = up_copy(trim_copy(key_raw));
    const std::string value = trim_copy(value_raw);

    if (key == "REQUIRED" || key == "NOTNULL" || key == "NOT_NULL") {
        c.required = truthy(value);
    } else if (key == "MIN") {
        c.min_value = value;
    } else if (key == "MAX") {
        c.max_value = value;
    } else if (key == "ENUM" || key == "IN") {
        c.enum_values = split_csv(value);
    } else if (key == "PATTERN") {
        c.pattern = normalize_pattern_token(value);
    } else if (key == "MESSAGE") {
        c.message = value;
    } else if (key == "DEFAULT") {
        c.default_value = value;
    } else if (key == "DESCR" || key == "DESCRIPTION") {
        r.descr = value;
    } else if (key == "ORIGIN") {
        r.origin = value;
    } else if (key == "UNIQUE" || key == "PRIMARY") {
        // A key is not a value rule. PRIMARY lives in the x64 header
        // (AIF-156) and UNIQUE in SYSRULEBIND (AIF-184 R-f); a rule that
        // names either is reported by RULE IMPORT, never applied from here.
        if (truthy(value)) r.skipped.push_back(key);
    }
    // TYPE is accepted for documentation; storage type comes from the table.
}

// "AGE_ADULT MIN=21 MAX=- MESSAGE=free text to end of line"
// The first token without '=' is the rule; MESSAGE takes the rest of the line.
void parse_binding_value(const std::string& raw, Binding& b, std::vector<std::string>* warnings)
{
    std::string rest = trim_copy(raw);
    while (!rest.empty()) {
        std::size_t sp = 0;
        while (sp < rest.size() && !std::isspace(static_cast<unsigned char>(rest[sp]))) ++sp;
        const std::string tok = rest.substr(0, sp);
        const std::size_t eq = tok.find('=');
        if (eq == std::string::npos) {
            if (up_copy(tok) == "UNIQUE") b.unique = true;     // P4: a flag, never a rule name
            else if (b.rule.empty()) b.rule = up_copy(tok);
            else if (warnings) warnings->push_back("extra token '" + tok + "' in binding " + b.field);
            rest = trim_copy(rest.substr(sp));
            continue;
        }
        const std::string key = up_copy(tok.substr(0, eq));
        if (key == "MESSAGE") {
            b.ov.message = trim_copy(rest.substr(eq + 1));
            break;
        }
        if (key == "DEFAULT" && eq + 1 < rest.size() && rest[eq + 1] == '"') {
            // A default may hold spaces: DEFAULT="Net 30".
            const std::size_t end = rest.find('"', eq + 2);
            b.ov.default_value = rest.substr(eq + 2, end == std::string::npos ? end : end - eq - 2);
            rest = end == std::string::npos ? std::string() : trim_copy(rest.substr(end + 1));
            continue;
        }
        const std::string val = tok.substr(eq + 1);
        if (key == "DEFAULT") b.ov.default_value = val;
        else if (key == "MIN") b.ov.min_value = val;
        else if (key == "MAX") b.ov.max_value = val;
        else if (key == "ENUM" || key == "IN") b.ov.enum_csv = val;
        else if (key == "PATTERN") b.ov.pattern = val;
        else if (key == "REQUIRED") b.ov.required = val == "-" ? "-" : (truthy(val) ? "T" : "F");
        else if (warnings) warnings->push_back("unknown override '" + key + "' in binding " + b.field);
        rest = trim_copy(rest.substr(sp));
    }
}

// ---- catalog (x64 table) readers ------------------------------------------

int field_index0(const xbase::DbArea& a, const char* name)
{
    const auto& f = a.fields();
    for (std::size_t i = 0; i < f.size(); ++i) {
        if (up_copy(f[i].name) == name) return static_cast<int>(i);
    }
    return -1;
}

std::string col(const xbase::DbArea& a, int idx0)
{
    return idx0 < 0 ? std::string() : trim_copy(a.get(idx0 + 1));
}

std::optional<std::string> opt_col(const xbase::DbArea& a, int idx0)
{
    std::string v = col(a, idx0);
    if (v.empty()) return std::nullopt;
    return v;
}

template <typename Fn>
bool scan_table(const fs::path& path, std::vector<std::string>& warnings, Fn&& on_row)
{
    xbase::DbArea a;
    try {
        // The VFS has no read-only open (dbf_file.cpp refuses one); a RAM
        // catalog is read through a read-write handle that writes nothing.
        a.open(path.string(), virtual_path(path) ? xbase::DbArea::OpenMode::ReadWrite
                                                 : xbase::DbArea::OpenMode::ReadOnly);
    } catch (const std::exception& e) {
        warnings.push_back("cannot open " + path.string() + ": " + e.what());
        return false;
    } catch (...) {
        warnings.push_back("cannot open " + path.string());
        return false;
    }
    if (!a.isOpen()) {
        warnings.push_back("cannot open " + path.string());
        return false;
    }
    const std::uint64_t n = a.recCount64();
    for (std::uint64_t r = 1; r <= n; ++r) {
        if (!a.gotoRec64(r) || !a.readCurrent()) continue;
        if (a.isDeleted()) continue;
        on_row(a);
    }
    a.close();
    return true;
}

void load_catalog(Database& db)
{
    const fs::path dir(db.schemas_dir);
    const fs::path rule_path = dir / "SYSRULE.dbf";
    const fs::path bind_path = dir / "SYSRULEBIND.dbf";

    if (file_exists(rule_path)) {
        scan_table(rule_path, db.warnings, [&](const xbase::DbArea& a) {
            static const char* kCols[] = {"RULE_NAME", "ACTIVE", "REQUIRED", "MIN_VAL", "MAX_VAL",
                                          "ENUM_VALS", "PATTERN", "DEF_VAL", "MESSAGE", "DESCR", "ORIGIN"};
            int i[11];
            for (int k = 0; k < 11; ++k) i[k] = field_index0(a, kCols[k]);
            const std::string name = up_copy(col(a, i[0]));
            if (name.empty() || up_copy(col(a, i[1])) != "T") return;
            RuleDef r;
            r.name = name;
            r.c.required = truthy(col(a, i[2]));
            r.c.min_value = opt_col(a, i[3]);
            r.c.max_value = opt_col(a, i[4]);
            r.c.enum_values = split_csv(col(a, i[5]));
            if (auto p = opt_col(a, i[6])) r.c.pattern = normalize_pattern_token(*p);
            r.c.default_value = opt_col(a, i[7]);
            r.c.message = col(a, i[8]);
            r.descr = col(a, i[9]);
            r.origin = col(a, i[10]);
            db.rules[name] = std::move(r);
        });
    }

    scan_table(bind_path, db.warnings, [&](const xbase::DbArea& a) {
        static const char* kCols[] = {"TABLE_NAME", "FIELD_NAME", "RULE_NAME", "ACTIVE", "MIN_VAL",
                                      "MAX_VAL", "ENUM_VALS", "PATTERN", "MESSAGE", "REQ_OVR", "UNIQUE_FLG",
                                      "DEF_VAL"};   // absent in a catalog made before RD3
        int i[12];
        for (int k = 0; k < 12; ++k) i[k] = field_index0(a, kCols[k]);
        if (up_copy(col(a, i[3])) != "T") return;
        Binding b;
        b.table = up_copy(col(a, i[0]));
        b.field = up_copy(col(a, i[1]));
        b.rule = up_copy(col(a, i[2]));
        if (b.table.empty() || b.field.empty()) return;
        b.ov.min_value = opt_col(a, i[4]);
        b.ov.max_value = opt_col(a, i[5]);
        b.ov.enum_csv = opt_col(a, i[6]);
        b.ov.pattern = opt_col(a, i[7]);
        b.ov.message = opt_col(a, i[8]);
        b.ov.required = opt_col(a, i[9]);
        b.unique = up_copy(col(a, i[10])) == "T";
        b.ov.default_value = opt_col(a, i[11]);
        db.bindings[b.table][b.field] = std::move(b);
    });
}

void load_text(Database& db)
{
    const fs::path dir(db.schemas_dir);
    const fs::path meta = dir / "rules.meta";
    if (file_exists(meta)) db.rules = parse_rules_meta(meta.string(), &db.warnings);
    const fs::path tables = dir / "tables";
    if (dir_exists(tables)) db.bindings = parse_table_rules_dir(tables.string(), &db.warnings);
}

// ---- cache ------------------------------------------------------------------

// Size and mtime of every file a source reads. Equal stamps mean nothing a
// loader would read has changed.
std::string stamp_of(const fs::path& schemas)
{
    std::ostringstream out;
    auto add = [&](const fs::path& p) {
        std::error_code ec;
        if (virtual_path(p)) {
            // No mtime in the VFS. Size is enough: every catalog change
            // appends a row (R-l), and the writers invalidate the cache too.
            if (!xbase::ramfs::exists(abs_norm(p))) { out << p.filename().string() << ":-|"; return; }
            out << p.filename().string() << ':' << xbase::ramfs::size(abs_norm(p)) << ":ram|";
            return;
        }
        if (!fs::is_regular_file(p, ec)) { out << p.filename().string() << ":-|"; return; }
        const auto sz = fs::file_size(p, ec);
        const auto t = static_cast<long long>(fs::last_write_time(p, ec).time_since_epoch().count());
        out << p.filename().string() << ':' << sz << ':' << t << '|';
    };
    add(schemas / "SYSRULE.dbf");
    add(schemas / "SYSRULEBIND.dbf");
    add(schemas / "rules.meta");
    const fs::path tables = schemas / "tables";
    std::error_code ec;
    if (fs::is_directory(tables, ec)) {
        std::vector<fs::path> files;
        for (const auto& e : fs::directory_iterator(tables, ec)) {
            if (e.is_regular_file(ec)) files.push_back(e.path());
        }
        std::sort(files.begin(), files.end());
        for (const auto& f : files) add(f);
    }
    return out.str();
}

struct CacheEntry {
    std::string stamp;
    std::shared_ptr<const Database> db;
};

std::mutex& cache_mutex()
{
    static std::mutex m;
    return m;
}

std::map<std::string, CacheEntry>& cache()
{
    static std::map<std::string, CacheEntry> c;
    return c;
}

// Per-thread snapshot owned by the outermost SnapshotScope (see the header).
struct Snapshot {
    std::map<std::string, std::vector<std::string>> chains;            // start dir -> chain
    std::map<std::string, std::shared_ptr<const Database>> databases;  // schemas dir as given -> db
};
thread_local Snapshot* t_snapshot = nullptr;

std::string canonical_key(const fs::path& p)
{
    std::error_code ec;
    fs::path c = virtual_path(p) ? fs::path(abs_norm(p)) : fs::weakly_canonical(p, ec);
    if (ec) c = p;
    std::string s = c.string();
#if defined(_WIN32)
    s = up_copy(s);
#endif
    return s;
}

fs::path start_dir_for_area(const xbase::DbArea& A)
{
    if (!A.dbfDir().empty()) return fs::path(A.dbfDir());
    if (!A.filename().empty()) return fs::path(A.filename()).parent_path();
    return fs::current_path();
}

std::string compose_message(const FieldConstraint& c, const std::string& field)
{
    if (!c.enum_values.empty()) return field + " must be one of " + [&] {
        std::string s;
        for (std::size_t i = 0; i < c.enum_values.size(); ++i) {
            if (i) s += ", ";
            s += c.enum_values[i];
        }
        return s;
    }();
    if (c.min_value && c.max_value) return field + " must be between " + *c.min_value + " and " + *c.max_value;
    if (c.min_value) return field + " must be " + *c.min_value + " or greater";
    if (c.max_value) return field + " must be " + *c.max_value + " or less";
    if (c.pattern) return field + " does not match the required pattern";
    if (c.required) return field + " is required";
    return std::string();
}

} // namespace

// ---- text parsers -----------------------------------------------------------

std::map<std::string, RuleDef> parse_rules_meta(const std::string& path, std::vector<std::string>* warnings)
{
    std::map<std::string, RuleDef> rules;
    std::ifstream in(path);
    if (!in) return rules;

    std::string active_rule;
    std::string line;
    while (std::getline(in, line)) {
        line = strip_inline_comment(line);
        if (line.empty()) continue;
        if (line.front() == '[' && line.back() == ']') {
            std::istringstream ss(trim_copy(line.substr(1, line.size() - 2)));
            std::string word, name;
            ss >> word >> name;
            active_rule.clear();
            if (up_copy(word) == "RULE" && !name.empty()) {
                active_rule = up_copy(trim_copy(name));
                if (rules.find(active_rule) == rules.end()) {
                    RuleDef r;
                    r.name = active_rule;
                    rules[active_rule] = std::move(r);
                }
            }
            continue;
        }
        if (active_rule.empty()) continue;
        const std::size_t eq = line.find('=');
        if (eq == std::string::npos) {
            if (warnings) warnings->push_back(path + ": no '=' in '" + line + "'");
            continue;
        }
        apply_rule_property(rules[active_rule], line.substr(0, eq), line.substr(eq + 1));
    }
    return rules;
}

std::map<std::string, std::map<std::string, Binding>>
parse_table_rules_dir(const std::string& tables_dir, std::vector<std::string>* warnings)
{
    std::map<std::string, std::map<std::string, Binding>> out;
    std::error_code ec;
    std::vector<fs::path> files;
    for (const auto& e : fs::directory_iterator(tables_dir, ec)) {
        if (!e.is_regular_file(ec)) continue;
        std::string ext = e.path().extension().string();
        std::transform(ext.begin(), ext.end(), ext.begin(),
            [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        if (ext == ".rules") files.push_back(e.path());
    }
    std::sort(files.begin(), files.end());

    for (const auto& f : files) {
        std::ifstream in(f);
        std::string table, line;
        while (std::getline(in, line)) {
            line = strip_inline_comment(line);
            if (line.empty()) continue;
            if (line.front() == '[' && line.back() == ']') {
                std::istringstream ss(trim_copy(line.substr(1, line.size() - 2)));
                std::string word, name;
                ss >> word >> name;
                table = (up_copy(word) == "TABLE") ? up_copy(trim_copy(name)) : std::string();
                continue;
            }
            if (table.empty()) continue;
            const std::size_t eq = line.find('=');
            if (eq == std::string::npos) continue;
            Binding b;
            b.table = table;
            b.field = up_copy(trim_copy(line.substr(0, eq)));
            if (b.field.empty()) continue;
            parse_binding_value(line.substr(eq + 1), b, warnings);
            if (b.rule.empty() && !b.ov.any()) continue;
            out[table][b.field] = std::move(b);
        }
    }
    return out;
}

// ---- chain + cache ----------------------------------------------------------

std::vector<std::string> schemas_chain_for_dir_uncached(const std::string& dir);

std::vector<std::string> schemas_chain_for_dir(const std::string& dir)
{
    if (t_snapshot) {
        auto it = t_snapshot->chains.find(dir);
        if (it != t_snapshot->chains.end()) return it->second;
        auto chain = schemas_chain_for_dir_uncached(dir);
        t_snapshot->chains.emplace(dir, chain);
        return chain;
    }
    return schemas_chain_for_dir_uncached(dir);
}

// The data root, canonical, as the walk compares it. Measured 2026-12-17 PT
// (Process Monitor on Grimwood): every write resolved its rules by probing
// SCHEMAS and schemas in EVERY folder up to the drive root -- 48 file calls per
// REPLACE and per SQLSEL UPDATE, through the user profile and into C:\. No
// enclosing database lives above the data root (R-m nests databases INSIDE
// it), and a stray C:\SCHEMAS should not be able to add rules to every table,
// so the walk stops at the data root for a table under it. A table opened
// from outside the data root walks as before. Cached per data-root string,
// because weakly_canonical probes every component on each call.
static fs::path data_root_bound()
{
    static std::mutex m;
    static std::string raw_seen;
    static fs::path canon;
    const fs::path raw = dottalk::paths::get_slot(dottalk::paths::Slot::DATA);
    std::lock_guard<std::mutex> lk(m);
    if (raw.string() != raw_seen) {
        raw_seen = raw.string();
        canon.clear();
        if (!raw.empty()) {
            std::error_code ec;
            canon = fs::weakly_canonical(raw, ec);
            if (ec) canon = fs::absolute(raw, ec);
            if (ec) canon = raw;
        }
    }
    return canon;
}

// Is `p` the folder `root` or inside it? Both already canonical.
static bool path_within(const fs::path& p, const fs::path& root)
{
    if (root.empty()) return false;
    auto pi = p.begin();
    for (auto ri = root.begin(); ri != root.end(); ++ri, ++pi) {
        if (ri->empty()) continue;   // trailing separator
        if (pi == p.end()) return false;
#if defined(_WIN32)
        if (up_copy(pi->string()) != up_copy(ri->string())) return false;
#else
        if (*pi != *ri) return false;
#endif
    }
    return true;
}

static bool same_dir(const fs::path& a, const fs::path& b)
{
#if defined(_WIN32)
    return up_copy(a.lexically_normal().string()) == up_copy(b.lexically_normal().string());
#else
    return a.lexically_normal() == b.lexically_normal();
#endif
}

std::vector<std::string> schemas_chain_for_dir_uncached(const std::string& dir)
{
    std::vector<std::string> chain;
    std::vector<std::string> keys;
    std::error_code ec;
    // SEALED (R-n): a table in the RAM VFS resolves only against schemas
    // folders in the VFS. The walk stops at the mount root and never climbs
    // onto the real disk above it -- the mount directory exists physically
    // (data/ram), so before P3 a RAM table found the data root's rules.
    const bool sealed = virtual_path(fs::path(dir) / "x");
    fs::path p = sealed ? fs::path(abs_norm(fs::path(dir))) : fs::weakly_canonical(fs::path(dir), ec);
    if (ec) p = fs::absolute(fs::path(dir), ec);
    if (ec) p = fs::path(dir);

    // Bounded at the data root for a table under it (see data_root_bound).
    const fs::path bound = sealed ? fs::path() : data_root_bound();
    const bool bounded = !bound.empty() && path_within(p, bound);

#if defined(_WIN32)
    // One probe per level: Windows folder names are case-insensitive, so the
    // two spellings name the same folder (the break below already assumed it).
    static const char* const kSpellings[] = {"SCHEMAS"};
#else
    static const char* const kSpellings[] = {"SCHEMAS", "schemas"};
#endif

    for (fs::path cur = p; !cur.empty(); cur = cur.parent_path()) {
        if (sealed && !virtual_path(cur / "x")) break;
        for (const char* name : kSpellings) {
            const fs::path cand = cur / name;
            if (!dir_exists(cand)) continue;
            const std::string key = canonical_key(cand);
            if (std::find(keys.begin(), keys.end(), key) != keys.end()) continue;
            keys.push_back(key);
            chain.push_back(cand.string());
            break;   // one schemas folder per level; the two spellings are one on Windows
        }
        if (bounded && same_dir(cur, bound)) break;
        if (cur == cur.parent_path()) break;
    }
    return chain;
}

std::vector<std::string> schemas_chain_for_area(const xbase::DbArea& A)
{
    return schemas_chain_for_dir(start_dir_for_area(A).string());
}

std::shared_ptr<const Database> load_database_uncached(const std::string& schemas_dir);

std::shared_ptr<const Database> load_database(const std::string& schemas_dir)
{
    if (t_snapshot) {
        auto it = t_snapshot->databases.find(schemas_dir);
        if (it != t_snapshot->databases.end()) return it->second;
        auto db = load_database_uncached(schemas_dir);
        t_snapshot->databases.emplace(schemas_dir, db);
        return db;
    }
    return load_database_uncached(schemas_dir);
}

std::shared_ptr<const Database> load_database_uncached(const std::string& schemas_dir)
{
    const fs::path dir(schemas_dir);
    const std::string key = canonical_key(dir);
    const std::string stamp = stamp_of(dir);
    {
        std::lock_guard<std::mutex> lk(cache_mutex());
        auto it = cache().find(key);
        if (it != cache().end() && it->second.stamp == stamp) return it->second.db;
    }

    auto db = std::make_shared<Database>();
    db->schemas_dir = dir.string();
    if (file_exists(dir / "SYSRULEBIND.dbf")) {
        db->kind = SourceKind::Catalog;
        load_catalog(*db);
    } else if (file_exists(dir / "rules.meta") || dir_exists(dir / "tables")) {
        db->kind = SourceKind::Text;
        load_text(*db);
    }

    std::lock_guard<std::mutex> lk(cache_mutex());
    cache()[key] = CacheEntry{stamp, db};
    return db;
}

bool path_is_virtual(const std::string& path)
{
    return virtual_path(fs::path(path));
}

bool rule_file_exists(const std::string& path)
{
    return file_exists(fs::path(path));
}

void invalidate_cache()
{
    if (t_snapshot) {
        t_snapshot->chains.clear();
        t_snapshot->databases.clear();
    }
    std::lock_guard<std::mutex> lk(cache_mutex());
    cache().clear();
}

SnapshotScope::SnapshotScope()
{
    if (!t_snapshot) {
        t_snapshot = new Snapshot();
        owner_ = true;
    }
}

SnapshotScope::~SnapshotScope()
{
    if (owner_) {
        delete t_snapshot;
        t_snapshot = nullptr;
    }
}

// ---- resolution -------------------------------------------------------------

FieldConstraint apply_overrides(const FieldConstraint& base, const Overrides& ov, const std::string& field_upper)
{
    FieldConstraint c = base;
    bool value_changed = false;
    auto opt = [&](std::optional<std::string>& target, const std::optional<std::string>& o) {
        if (!o) return;
        if (*o == "-") target.reset(); else target = *o;
        value_changed = true;
    };
    opt(c.min_value, ov.min_value);
    opt(c.max_value, ov.max_value);
    if (ov.enum_csv) {
        c.enum_values = (*ov.enum_csv == "-") ? std::vector<std::string>{} : split_csv(*ov.enum_csv);
        value_changed = true;
    }
    if (ov.pattern) {
        if (*ov.pattern == "-") c.pattern.reset(); else c.pattern = normalize_pattern_token(*ov.pattern);
        value_changed = true;
    }
    if (ov.required) {
        c.required = (*ov.required == "T");
        value_changed = true;
    }
    // A default is not a limit, so it leaves the refusal's message alone.
    if (ov.default_value) {
        if (*ov.default_value == "-") c.default_value.reset(); else c.default_value = *ov.default_value;
    }
    if (ov.message) {
        c.message = (*ov.message == "-") ? std::string() : *ov.message;
    } else if (value_changed) {
        c.message = compose_message(c, field_upper);
    }
    return c;
}

std::string own_schemas_dir_for_area(const xbase::DbArea& A)
{
    const auto chain = schemas_chain_for_area(A);
    if (!chain.empty()) return chain.front();
    return (start_dir_for_area(A) / "SCHEMAS").string();
}

std::string table_name_for_area(const xbase::DbArea& A)
{
    std::string name = A.logicalName();
    if (name.empty()) name = A.dbfBasename();
    return up_copy(name);
}

std::string rules_catalog_path_for_area(const xbase::DbArea& A)
{
    return (fs::path(own_schemas_dir_for_area(A)) / "rules.meta").string();
}

std::string table_rules_path_for_area(const xbase::DbArea& A)
{
    return (fs::path(own_schemas_dir_for_area(A)) / "tables" / (table_name_for_area(A) + ".rules")).string();
}

std::optional<Resolved> resolve_field(const xbase::DbArea& A, int field1)
{
    if (!A.isOpen()) return std::nullopt;
    if (field1 < 1 || field1 > static_cast<int>(A.fields().size())) return std::nullopt;

    const auto chain = schemas_chain_for_area(A);
    if (chain.empty()) return std::nullopt;

    const auto own = load_database(chain.front());
    if (own->kind == SourceKind::None) return std::nullopt;

    const std::string table = table_name_for_area(A);
    const std::string field = up_copy(A.fields().at(static_cast<std::size_t>(field1 - 1)).name);

    const auto t = own->bindings.find(table);
    if (t == own->bindings.end()) return std::nullopt;
    const auto b = t->second.find(field);
    if (b == t->second.end()) return std::nullopt;
    const Binding& bind = b->second;
    // A UNIQUE-only binding (P4) constrains no value: the field resolves as if
    // unbound, so the field carries no rule (the hidden catalog went in P5).
    if (bind.rule.empty() && !bind.ov.any()) return std::nullopt;

    Resolved out;
    out.rule = bind.rule;
    out.source = own->kind == SourceKind::Catalog ? "CATALOG" : "FILE";

    FieldConstraint base;
    if (!bind.rule.empty()) {
        bool found = false;
        for (const auto& dir : chain) {
            const auto db = (dir == chain.front()) ? own : load_database(dir);
            const auto r = db->rules.find(bind.rule);
            if (r == db->rules.end()) continue;
            base = r->second.c;
            out.defined_in = dir;
            found = true;
            break;
        }
        // A binding to a rule that is defined nowhere enforces nothing, as
        // before AIF-184; RULE STATUS reports it as unresolved.
        if (!found && !bind.ov.any()) return std::nullopt;
    }

    out.overridden = bind.ov.any();
    out.c = out.overridden ? apply_overrides(base, bind.ov, field) : base;
    return out;
}

std::vector<std::string> unique_fields_for_area(const xbase::DbArea& A)
{
    std::vector<std::string> out;
    if (!A.isOpen()) return out;
    const auto chain = schemas_chain_for_area(A);
    if (chain.empty()) return out;
    const auto own = load_database(chain.front());
    const auto t = own->bindings.find(table_name_for_area(A));
    if (t == own->bindings.end()) return out;
    for (const auto& [field, b] : t->second) if (b.unique) out.push_back(field);
    return out;
}

std::string table_dir_for_area(const xbase::DbArea& A)
{
    return start_dir_for_area(A).string();
}

bool own_database_is_catalog(const xbase::DbArea& A)
{
    if (!A.isOpen()) return false;
    const auto chain = schemas_chain_for_area(A);
    return !chain.empty() && load_database(chain.front())->kind == SourceKind::Catalog;
}

std::optional<FieldConstraint> constraint_for_field(const xbase::DbArea& A, int field1)
{
    auto r = resolve_field(A, field1);
    if (!r) return std::nullopt;
    return r->c;
}

} // namespace dottalk::constraints::rules
