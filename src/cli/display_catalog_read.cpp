// @dottalk.file v1
// subsystem: cli
// layer: helper
// owns: SYSDISPDOM / SYSDISPFLD read and overlay
// project: project.x64base.runtime
// lane: self-describing-objects
// owner: member.derald
// status: experimental

// display_catalog_read.cpp -- the read side of the display catalog, split from
// display_catalog.cpp in AIF-201 phase U3 (ruling U-f) so the GUI and the ODBC
// driver can link it without the writer. Contract:
// include/cli/display_catalog_read.hpp. The code is MOVED, not rewritten: the
// D2 reader and the PR 209 MSVC fix in overlay_one are unchanged.
//
// Database discovery is rule_catalog.hpp's own (schemas_chain_for_area,
// table_name_for_area), so a display row and a rule row for the same field
// are always found in the same database.

#include "cli/display_catalog_read.hpp"
#include "cli/rule_catalog.hpp"

#include <cctype>
#include <filesystem>
#include <memory>
#include <mutex>

namespace fs = std::filesystem;
namespace rules = dottalk::constraints::rules;

namespace dottalk::display {

// ---- shared row helpers -----------------------------------------------------
namespace detail {

std::string up_copy(std::string s)
{
    for (char& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return s;
}

std::string trim_copy(std::string s)
{
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.front()))) s.erase(s.begin());
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back()))) s.pop_back();
    return s;
}

std::string lower_copy(std::string s)
{
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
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

bool file_exists(const std::string& path)
{
    return rules::rule_file_exists(path);
}

Props read_props(const xbase::DbArea& a)
{
    Props p;
    auto opt = [&](const char* c) -> std::optional<std::string> {
        std::string v = get(a, c);
        if (v.empty()) return std::nullopt;
        return v;
    };
    p.caption = opt("CAPTION");
    p.msgid = opt("MSGID");
    p.format = opt("FORMAT");
    if (auto v = opt("ALIGN")) p.align = lower_copy(*v);
    if (auto v = opt("WIDTH")) {
        try {
            const int w = std::stoi(*v);
            if (w > 0) p.width = w;
        } catch (...) {}
    }
    if (auto v = opt("HIDDEN")) p.hidden = (up_copy(*v) == "T");
    p.help = opt("HELP");
    return p;
}

void scan_active(const std::string& path, std::vector<std::string>& warnings,
                 const std::function<void(const xbase::DbArea&)>& on_row)
{
    xbase::DbArea a;
    try {
        a.open(path, rules::path_is_virtual(path) ? xbase::DbArea::OpenMode::ReadWrite
                                                  : xbase::DbArea::OpenMode::ReadOnly);
    } catch (const std::exception& e) {
        warnings.push_back("cannot open " + path + ": " + e.what());
        return;
    } catch (...) {
        warnings.push_back("cannot open " + path);
        return;
    }
    if (!a.isOpen()) {
        warnings.push_back("cannot open " + path);
        return;
    }
    const std::uint64_t n = a.recCount64();
    for (std::uint64_t r = 1; r <= n; ++r) {
        if (!a.gotoRec64(r) || !a.readCurrent()) continue;
        if (a.isDeleted()) continue;
        if (up_copy(get(a, "ACTIVE")) != "T") continue;
        on_row(a);
    }
    a.close();
}

std::string db_label(const std::string& schemas_dir)
{
    const fs::path p = fs::path(schemas_dir).parent_path();
    const std::string n = p.filename().string();
    return n.empty() ? std::string("(unnamed)") : n;
}

} // namespace detail

using namespace detail;

namespace {

// Apply one layer's properties to `d`, tagging each with `prov`.
void apply_layer(const Props& p, const std::string& prov, cli::fielddisp::FieldDescription& d)
{
    if (p.caption) { d.caption = *p.caption; d.caption_prov = prov; }
    if (p.msgid)   { d.caption_msgid = *p.msgid; }
    if (p.format)  { d.format = *p.format; d.format_prov = prov; }
    if (p.align)   { d.align = *p.align; d.align_prov = prov; }
    if (p.width)   { d.display_width = *p.width; d.display_width_prov = prov; }
    if (p.hidden)  { d.hidden = *p.hidden; d.hidden_prov = prov; }
    if (p.help)    { d.help = *p.help; d.help_prov = prov; }
}


} // namespace

// ---- reader -----------------------------------------------------------------

Catalog load(const std::string& schemas_dir)
{
    Catalog c;
    c.schemas_dir = schemas_dir;
    const fs::path dir(schemas_dir);
    const fs::path dom = dir / (std::string(kDomTable) + ".dbf");
    const fs::path fld = dir / (std::string(kFldTable) + ".dbf");
    if (file_exists(dom.string())) {
        c.present = true;
        scan_active(dom.string(), c.warnings, [&](const xbase::DbArea& a) {
            Domain d;
            d.name = up_copy(get(a, "DOM_NAME"));
            if (d.name.empty()) return;
            d.p = read_props(a);
            d.origin = get(a, "ORIGIN");
            c.domains[d.name] = std::move(d);
        });
    }
    if (file_exists(fld.string())) {
        c.present = true;
        scan_active(fld.string(), c.warnings, [&](const xbase::DbArea& a) {
            FieldEntry e;
            e.table = up_copy(get(a, "TABLE_NAME"));
            e.field = up_copy(get(a, "FIELD_NAME"));
            if (e.table.empty() || e.field.empty()) return;
            e.domain = up_copy(get(a, "DOM_NAME"));
            e.p = read_props(a);
            c.fields[e.table][e.field] = std::move(e);
        });
    }
    return c;
}

namespace {

using CatalogPtr = std::shared_ptr<const Catalog>;

// Size and time of the two files, or empty when they cannot vouch for the
// content (a RAM table has no file time).
std::string stamp_of(const fs::path& dir)
{
    std::string out;
    for (const char* name : {kDomTable, kFldTable}) {
        const fs::path p = dir / (std::string(name) + ".dbf");
        if (rules::path_is_virtual(p.string())) return std::string();
        std::error_code ec;
        const auto size = fs::file_size(p, ec);
        if (ec) { out += "-|"; continue; }
        const auto when = fs::last_write_time(p, ec);
        if (ec) return std::string();
        // The cast: on macOS this count is a 128-bit integer, which to_string does not take.
        out += std::to_string(size) + ":" + std::to_string(static_cast<long long>(when.time_since_epoch().count())) + "|";
    }
    return out;
}

// load(), kept until a file changes. The SQL server overlays the captions after
// every SELECT that names a column, and read both tables from disk each time:
// 399 rows for Cascade. Every change to a catalog appends a row (supersede), so
// the size moves with it. The stamp is taken before the read: a change made
// during it is seen by the next call. A catalog that could not be read is not kept.
CatalogPtr load_cached(const std::string& schemas_dir)
{
    static std::mutex m;
    static std::map<std::string, std::pair<std::string, CatalogPtr>> kept;
    const std::string stamp = stamp_of(fs::path(schemas_dir));
    if (!stamp.empty()) {
        std::lock_guard<std::mutex> lk(m);
        const auto it = kept.find(schemas_dir);
        if (it != kept.end() && it->second.first == stamp) return it->second.second;
    }
    auto c = std::make_shared<const Catalog>(load(schemas_dir));
    if (!stamp.empty() && c->warnings.empty()) {
        std::lock_guard<std::mutex> lk(m);
        kept[schemas_dir] = {stamp, c};
    }
    return c;
}

} // namespace

std::string own_schemas_dir(const xbase::DbArea& A)
{
    const auto chain = rules::schemas_chain_for_area(A);
    return chain.empty() ? std::string() : chain.front();
}

namespace {

// One field: domain layer first (nearest database first up the chain), then
// the stored field row. `cache` holds catalogs already loaded for this chain.
bool overlay_one(const std::vector<std::string>& chain, std::vector<CatalogPtr>& cache,
                 const std::string& table, const std::string& field,
                 cli::fielddisp::FieldDescription& d)
{
    // COPY the entry: the loop below may push_back onto `cache`, which can
    // reallocate and leave a reference into cache.front() dangling. Measured
    // 2026-12-14 on MSVC Release: a child database's field read its domain
    // name through such a reference after the parent catalog was loaded and
    // reported "domain=MONEY (not found)". It passed on g++ and under ASan
    // there because libstdc++'s std::map move is noexcept, so the vector MOVES
    // the maps and the tree nodes (and the reference) survive; MSVC's map move
    // constructor is not noexcept, so the vector COPIES and frees the originals.
    FieldEntry e;
    {
        const Catalog& own = *cache.front();
        const auto t = own.fields.find(table);
        if (t == own.fields.end()) return false;
        const auto f = t->second.find(field);
        if (f == t->second.end()) return false;
        e = f->second;
    }
    cache.reserve(chain.size());

    if (!e.domain.empty()) {
        d.domain = e.domain;
        bool found = false;
        for (std::size_t i = 0; i < chain.size() && !found; ++i) {
            while (cache.size() <= i) cache.push_back(load_cached(chain[cache.size()]));
            const auto dm = cache[i]->domains.find(e.domain);
            if (dm == cache[i]->domains.end()) continue;
            apply_layer(dm->second.p, "domain:" + e.domain, d);
            found = true;
        }
        if (!found) d.domain += " (not found)";
    }
    apply_layer(e.p, "stored", d);
    return true;
}


} // namespace

bool overlay(const xbase::DbArea& A, int field1, cli::fielddisp::FieldDescription& d)
{
    if (!A.isOpen() || field1 < 1 || field1 > static_cast<int>(A.fields().size())) return false;
    const auto chain = rules::schemas_chain_for_area(A);
    if (chain.empty()) return false;
    std::vector<CatalogPtr> cache{load_cached(chain.front())};
    return overlay_one(chain, cache, rules::table_name_for_area(A),
                       up_copy(A.fields()[static_cast<std::size_t>(field1 - 1)].name), d);
}

int overlay_all(const xbase::DbArea& A, std::vector<cli::fielddisp::FieldDescription>& ds,
                std::string& source)
{
    source.clear();
    if (!A.isOpen()) { source = "none (no table open)"; return 0; }
    // One rule lookup for the whole table, not one per column. The SQL server
    // comes here after every SELECT that names a column; without the scope each
    // column walked the folder chain again, about 1,000 file checks a statement.
    const rules::SnapshotScope one_rule_set;
    for (auto& d : ds) {
        const auto c = rules::constraint_for_field(A, d.ordinal);
        if (!c || d.primary || d.autoinc) continue;   // the file numbers these itself
        d.required = c->required;
        d.default_value = c->default_value.value_or("");
    }
    const auto chain = rules::schemas_chain_for_area(A);
    if (chain.empty()) {
        source = "none (the table is not in a database with a schemas folder)";
        return 0;
    }
    std::vector<CatalogPtr> cache{load_cached(chain.front())};
    if (!cache.front()->present) {
        source = "none (database " + db_label(chain.front()) + " has no display catalog)";
        return 0;
    }
    const std::string table = rules::table_name_for_area(A);
    const auto& f = A.fields();
    int n = 0;
    for (auto& d : ds) {
        if (d.ordinal < 1 || d.ordinal > static_cast<int>(f.size())) continue;
        if (overlay_one(chain, cache, table, up_copy(f[static_cast<std::size_t>(d.ordinal - 1)].name), d)) ++n;
    }
    source = std::to_string(n) + " field(s) from database " + db_label(chain.front());
    for (const auto& w : cache.front()->warnings) source += "; warning: " + w;
    return n;
}

} // namespace dottalk::display
