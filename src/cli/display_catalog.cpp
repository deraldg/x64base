// @dottalk.file v1
// subsystem: cli
// layer: helper
// owns: SYSDISPDOM / SYSDISPFLD read, overlay and write; DDL display loading
// project: project.x64base.runtime
// lane: self-describing-objects
// owner: member.derald
// status: experimental

// display_catalog.cpp -- see include/cli/display_catalog.hpp for the contract.
//
// REUSE, ON PURPOSE (owner, 2026-12-14: dogfooding means "reuse our own code
// and ideas whenever possible to normalize"). Database discovery is
// rule_catalog.hpp's own schemas_chain_for_area / own_schemas_dir_for_area /
// table_name_for_area, so a display row and a rule row for the same field are
// always found in the same database. The writer is the AIF-184 supersede chain
// (R-l) under the same FLOCK; it is restated here rather than shared because
// rule_catalog_write.cpp keeps its copy in an anonymous namespace, and moving
// it would change a supported lane's file inside this one's PR. Extracting one
// shared supersede helper is a recorded follow-up, not a silent fork.

#include "cli/display_catalog.hpp"
#include "cli/picture.hpp"
#include "cli/append_fence.hpp"
#include "cli/rule_catalog.hpp"
#include "identity/identity_admin.hpp"
#include "xbase/dbf_create.hpp"
#include "xbase/field_name_policy.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <set>

namespace fs = std::filesystem;
namespace rules = dottalk::constraints::rules;

namespace dottalk::display {
namespace {

constexpr const char* kDomTable = "SYSDISPDOM";
constexpr const char* kFldTable = "SYSDISPFLD";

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

// ---- table shapes -----------------------------------------------------------

using xbase::dbf_create::FieldSpec;

void add_c(std::vector<FieldSpec>& f, const char* n, std::uint32_t len)
{
    FieldSpec s; s.name = n; s.type = 'C'; s.len = len; s.dec = 0; f.push_back(s);
}

void add_n(std::vector<FieldSpec>& f, const char* n, std::uint32_t len)
{
    FieldSpec s; s.name = n; s.type = 'N'; s.len = len; s.dec = 0; f.push_back(s);
}

// The property columns both tables carry, in one place so they cannot drift.
void add_prop_columns(std::vector<FieldSpec>& f)
{
    add_c(f, "CAPTION", 64);
    add_c(f, "MSGID", 64);
    add_c(f, "FORMAT", 64);
    add_c(f, "ALIGN", 8);
    add_n(f, "WIDTH", 5);
    add_c(f, "HIDDEN", 1);
    add_c(f, "HELP", 254);
}

void add_history_columns(std::vector<FieldSpec>& f)
{
    add_c(f, "ACTIVE", 1);
    add_c(f, "VER_AT", 20);
    add_c(f, "BY_MEMBER", 48);
}

std::vector<FieldSpec> dom_fields()
{
    std::vector<FieldSpec> f;
    add_n(f, "DOM_ID", 10);
    add_c(f, "DOM_NAME", 32);
    add_prop_columns(f);
    add_c(f, "ORIGIN", 254);
    add_history_columns(f);
    return f;
}

std::vector<FieldSpec> fld_fields()
{
    std::vector<FieldSpec> f;
    add_n(f, "DISP_ID", 10);
    add_c(f, "TABLE_NAME", 64);
    add_c(f, "FIELD_NAME", 32);
    add_c(f, "DOM_NAME", 32);
    add_prop_columns(f);
    add_history_columns(f);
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

// ---- row access -------------------------------------------------------------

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
    if (!i) { err = std::string("DISPLAY: catalog column missing: ") + name; return false; }
    if (!a.set(i, v)) { err = std::string("DISPLAY: cannot set ") + name; return false; }
    return true;
}

bool file_exists(const fs::path& p)
{
    return rules::rule_file_exists(p.string());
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

template <typename Fn>
void scan(const fs::path& path, std::vector<std::string>& warnings, Fn&& on_row)
{
    xbase::DbArea a;
    try {
        a.open(path.string(), rules::path_is_virtual(path.string()) ? xbase::DbArea::OpenMode::ReadWrite
                                                                    : xbase::DbArea::OpenMode::ReadOnly);
    } catch (const std::exception& e) {
        warnings.push_back("cannot open " + path.string() + ": " + e.what());
        return;
    } catch (...) {
        warnings.push_back("cannot open " + path.string());
        return;
    }
    if (!a.isOpen()) {
        warnings.push_back("cannot open " + path.string());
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

std::vector<std::pair<const char*, std::string>> props_image(const Props& p)
{
    return {
        {"CAPTION", p.caption.value_or("")},
        {"MSGID", p.msgid.value_or("")},
        {"FORMAT", p.format.value_or("")},
        {"ALIGN", p.align.value_or("")},
        {"WIDTH", p.width ? std::to_string(*p.width) : std::string()},
        {"HIDDEN", p.hidden ? (*p.hidden ? "T" : "F") : ""},
        {"HELP", p.help.value_or("")},
    };
}

// Supersede-or-append under one FLOCK (the AIF-184 R-l chain; see the file
// header for why it is restated here).
template <typename Match>
bool supersede(const fs::path& path, const char* id_col, Match&& match,
               const std::vector<std::pair<const char*, std::string>>& keys,
               const std::vector<std::pair<const char*, std::string>>& image,
               bool& changed, std::string& err)
{
    changed = false;
    xbase::DbArea a;
    try { a.open(path.string()); }
    catch (const std::exception& e) { err = "DISPLAY: cannot open " + path.string() + ": " + e.what(); return false; }
    catch (...) { err = "DISPLAY: cannot open " + path.string(); return false; }
    if (!a.isOpen()) { err = "DISPLAY: cannot open " + path.string(); return false; }

    bool ok = true;
    {
        cli::fence::TableFence fence(a);
        if (!fence.ready) {
            err = "DISPLAY: " + path.filename().string() + " is busy" +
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
        if (live) {
            a.gotoRec64(live);
            a.readCurrent();
            bool same = true;
            for (const auto& [col, v] : image) if (get(a, col) != trim_copy(v)) { same = false; break; }
            if (same) { a.close(); return true; }
            ok = put(a, "ACTIVE", "F", err) && a.writeCurrent();
        }
        if (ok) {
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
    return ok;
}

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
    if (file_exists(dom)) {
        c.present = true;
        scan(dom, c.warnings, [&](const xbase::DbArea& a) {
            Domain d;
            d.name = up_copy(get(a, "DOM_NAME"));
            if (d.name.empty()) return;
            d.p = read_props(a);
            d.origin = get(a, "ORIGIN");
            c.domains[d.name] = std::move(d);
        });
    }
    if (file_exists(fld)) {
        c.present = true;
        scan(fld, c.warnings, [&](const xbase::DbArea& a) {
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

std::string own_schemas_dir(const xbase::DbArea& A)
{
    const auto chain = rules::schemas_chain_for_area(A);
    return chain.empty() ? std::string() : chain.front();
}

namespace {

// One field: domain layer first (nearest database first up the chain), then
// the stored field row. `cache` holds catalogs already loaded for this chain.
bool overlay_one(const std::vector<std::string>& chain, std::vector<Catalog>& cache,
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
        const Catalog& own = cache.front();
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
            while (cache.size() <= i) cache.push_back(load(chain[cache.size()]));
            const auto dm = cache[i].domains.find(e.domain);
            if (dm == cache[i].domains.end()) continue;
            apply_layer(dm->second.p, "domain:" + e.domain, d);
            found = true;
        }
        if (!found) d.domain += " (not found)";
    }
    apply_layer(e.p, "stored", d);
    return true;
}

std::string db_label(const std::string& schemas_dir)
{
    const fs::path p = fs::path(schemas_dir).parent_path();
    const std::string n = p.filename().string();
    return n.empty() ? std::string("(unnamed)") : n;
}

} // namespace

bool overlay(const xbase::DbArea& A, int field1, cli::fielddisp::FieldDescription& d)
{
    if (!A.isOpen() || field1 < 1 || field1 > static_cast<int>(A.fields().size())) return false;
    const auto chain = rules::schemas_chain_for_area(A);
    if (chain.empty()) return false;
    std::vector<Catalog> cache{load(chain.front())};
    return overlay_one(chain, cache, rules::table_name_for_area(A),
                       up_copy(A.fields()[static_cast<std::size_t>(field1 - 1)].name), d);
}

int overlay_all(const xbase::DbArea& A, std::vector<cli::fielddisp::FieldDescription>& ds,
                std::string& source)
{
    source.clear();
    if (!A.isOpen()) { source = "none (no table open)"; return 0; }
    const auto chain = rules::schemas_chain_for_area(A);
    if (chain.empty()) {
        source = "none (the table is not in a database with a schemas folder)";
        return 0;
    }
    std::vector<Catalog> cache{load(chain.front())};
    if (!cache.front().present) {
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
    for (const auto& w : cache.front().warnings) source += "; warning: " + w;
    return n;
}

bool write_description_table(const std::string& path,
                             const std::vector<cli::fielddisp::FieldDescription>& ds,
                             std::string& err)
{
    const fs::path out(path);
    std::error_code ec;
    if (fs::exists(out, ec)) {
        err = "DESCRIBE: " + out.filename().string() + " already exists; erase it or pick another name.";
        return false;
    }
    if (!out.parent_path().empty()) fs::create_directories(out.parent_path(), ec);

    std::vector<FieldSpec> f;
    add_n(f, "ORDINAL", 5);
    add_c(f, "FIELD_NAME", 32);
    add_c(f, "TYPE", 1);
    add_n(f, "LEN", 5);
    add_n(f, "DEC", 3);
    add_c(f, "NULLABLE", 1);
    add_c(f, "PRIMARY", 1);
    add_n(f, "WIDTH", 5);
    add_c(f, "WIDTH_PROV", 48);
    add_c(f, "ALIGN", 8);
    add_c(f, "ALIGN_PROV", 48);
    add_c(f, "CAPTION", 64);
    add_c(f, "CAPT_PROV", 48);
    add_c(f, "MSGID", 64);
    add_c(f, "FORMAT", 64);
    add_c(f, "FMT_PROV", 48);
    add_c(f, "HIDDEN", 1);
    add_c(f, "HIDE_PROV", 48);
    add_c(f, "HELP", 254);
    add_c(f, "HELP_PROV", 48);
    add_c(f, "DOM_NAME", 48);
    std::string table = up_copy(out.stem().string());
    if (!create_x64(out, table.c_str(), f, err)) {
        if (err.empty()) err = "DESCRIBE: cannot create " + out.filename().string();
        return false;
    }

    xbase::DbArea a;
    try { a.open(out.string()); }
    catch (...) { err = "DESCRIBE: cannot open " + out.filename().string(); return false; }
    if (!a.isOpen()) { err = "DESCRIBE: cannot open " + out.filename().string(); return false; }
    bool ok = true;
    {
        cli::fence::TableFence fence(a);
        if (!fence.ready) { err = "DESCRIBE: " + out.filename().string() + " is busy"; a.close(); return false; }
        auto yn = [](bool b) { return std::string(b ? "T" : "F"); };
        for (const auto& d : ds) {
            if (!ok) break;
            ok = cli::fence::append_fenced(a, &err) != 0
              && put(a, "ORDINAL", std::to_string(d.ordinal), err)
              && put(a, "FIELD_NAME", d.name, err)
              && put(a, "TYPE", std::string(1, d.type), err)
              && put(a, "LEN", std::to_string(d.length), err)
              && put(a, "DEC", std::to_string(d.decimals), err)
              && put(a, "NULLABLE", yn(d.nullable), err)
              && put(a, "PRIMARY", yn(d.primary), err)
              && put(a, "WIDTH", std::to_string(d.display_width), err)
              && put(a, "WIDTH_PROV", d.display_width_prov, err)
              && put(a, "ALIGN", d.align, err)
              && put(a, "ALIGN_PROV", d.align_prov, err)
              && put(a, "CAPTION", d.caption, err)
              && put(a, "CAPT_PROV", d.caption_prov, err)
              && put(a, "MSGID", d.caption_msgid, err)
              && put(a, "FORMAT", d.format, err)
              && put(a, "FMT_PROV", d.format_prov, err)
              && put(a, "HIDDEN", yn(d.hidden), err)
              && put(a, "HIDE_PROV", d.hidden_prov, err)
              && put(a, "HELP", d.help, err)
              && put(a, "HELP_PROV", d.help_prov, err)
              && put(a, "DOM_NAME", d.domain, err)
              && a.writeCurrent();
        }
    }
    a.close();
    return ok;
}

// ---- writers ----------------------------------------------------------------

bool ensure_catalog(const std::string& schemas_dir, std::string& err)
{
    const fs::path dir(schemas_dir);
    std::error_code ec;
    if (!rules::path_is_virtual((dir / "x").string()) && !fs::is_directory(dir, ec)) {
        err = "DISPLAY: no schemas folder at " + dir.string();
        return false;
    }
    const fs::path dom = dir / (std::string(kDomTable) + ".dbf");
    const fs::path fld = dir / (std::string(kFldTable) + ".dbf");
    if (!file_exists(dom) && !create_x64(dom, kDomTable, dom_fields(), err)) return false;
    if (!file_exists(fld) && !create_x64(fld, kFldTable, fld_fields(), err)) return false;
    return true;
}

bool validate(const Props& p, const std::string& where, std::string& err)
{
    if (p.align) {
        const std::string a = lower_copy(*p.align);
        if (a != "left" && a != "right" && a != "center") {
            err = "DISPLAY: " + where + " align '" + *p.align + "' is not left, right or center";
            return false;
        }
    }
    if (p.width && (*p.width < 1 || *p.width > 99999)) {
        err = "DISPLAY: " + where + " width " + std::to_string(*p.width) + " is outside 1..99999 cells";
        return false;
    }
    auto too_long = [&](const std::optional<std::string>& v, std::size_t cap, const char* name) {
        if (v && v->size() > cap) {
            err = "DISPLAY: " + where + " " + name + " is longer than " + std::to_string(cap) + " characters";
            return true;
        }
        return false;
    };
    if (too_long(p.caption, 64, "caption") || too_long(p.msgid, 64, "msgid") ||
        too_long(p.format, 64, "format") || too_long(p.help, 254, "help")) {
        return false;
    }
    // AIF-201 U2: a stored format must be a picture the engine can apply, so a
    // DDL author learns at VALIDATE/CREATE time, not when a GUI renders it.
    if (p.format) {
        const std::string bad = cli::picture::check(*p.format);
        if (!bad.empty()) {
            err = "DISPLAY: " + where + " format: " + bad;
            return false;
        }
    }
    return true;
}

bool put_domain(const std::string& schemas_dir, const Domain& d, bool& changed, std::string& err)
{
    if (!ensure_catalog(schemas_dir, err)) return false;
    const std::string name = up_copy(d.name);
    auto image = props_image(d.p);
    image.push_back({"ORIGIN", d.origin});
    return supersede(fs::path(schemas_dir) / (std::string(kDomTable) + ".dbf"), "DOM_ID",
                     [&](const xbase::DbArea& a) { return up_copy(get(a, "DOM_NAME")) == name; },
                     {{"DOM_NAME", name}}, image, changed, err);
}

bool put_field(const std::string& schemas_dir, const FieldEntry& f, bool& changed, std::string& err)
{
    if (!ensure_catalog(schemas_dir, err)) return false;
    const std::string table = up_copy(f.table);
    const std::string field = up_copy(f.field);
    auto image = props_image(f.p);
    image.insert(image.begin(), {"DOM_NAME", up_copy(f.domain)});
    return supersede(fs::path(schemas_dir) / (std::string(kFldTable) + ".dbf"), "DISP_ID",
                     [&](const xbase::DbArea& a) {
                         return up_copy(get(a, "TABLE_NAME")) == table &&
                                up_copy(get(a, "FIELD_NAME")) == field;
                     },
                     {{"TABLE_NAME", table}, {"FIELD_NAME", field}}, image, changed, err);
}

namespace {

// Read a JSON property object into Props. Unknown keys are refused by name, so
// a typo ("caption ") does not silently state nothing.
bool props_from_json(const nlohmann::json& o, Props& p, std::string& domain,
                     bool allow_domain, const std::string& where, std::string& err)
{
    if (!o.is_object()) {
        err = "DISPLAY: " + where + " must be an object";
        return false;
    }
    for (auto it = o.begin(); it != o.end(); ++it) {
        const std::string k = it.key();
        const auto& v = it.value();
        auto str = [&](std::optional<std::string>& slot) {
            if (!v.is_string()) { err = "DISPLAY: " + where + " " + k + " must be a string"; return false; }
            slot = v.get<std::string>();
            return true;
        };
        if (k == "caption") { if (!str(p.caption)) return false; }
        else if (k == "msgid") { if (!str(p.msgid)) return false; }
        else if (k == "format") { if (!str(p.format)) return false; }
        else if (k == "help") { if (!str(p.help)) return false; }
        else if (k == "align") { if (!str(p.align)) return false; p.align = lower_copy(*p.align); }
        else if (k == "width") {
            if (!v.is_number_integer()) { err = "DISPLAY: " + where + " width must be a whole number"; return false; }
            p.width = v.get<int>();
        }
        else if (k == "hidden") {
            if (!v.is_boolean()) { err = "DISPLAY: " + where + " hidden must be true or false"; return false; }
            p.hidden = v.get<bool>();
        }
        else if (k == "domain" && allow_domain) {
            if (!v.is_string()) { err = "DISPLAY: " + where + " domain must be a string"; return false; }
            domain = up_copy(v.get<std::string>());
        }
        else if (k == "name" && !allow_domain) { /* the domain's own name */ }
        else {
            err = "DISPLAY: " + where + " has unknown key '" + k +
                  "' (known: caption, msgid, format, align, width, hidden, help" +
                  (allow_domain ? ", domain" : "") + ")";
            return false;
        }
    }
    return validate(p, where, err);
}

} // namespace

bool check_schema_display(const nlohmann::json& j, std::vector<std::string>& errors)
{
    const std::size_t before = errors.size();
    std::set<std::string> seen;
    if (j.contains("domains")) {
        if (!j["domains"].is_array()) {
            errors.push_back("domains: must be an array");
        } else {
            for (const auto& o : j["domains"]) {
                if (!o.is_object() || !o.contains("name") || !o["name"].is_string()) {
                    errors.push_back("domains: every domain needs a \"name\" string");
                    continue;
                }
                const std::string n = up_copy(o["name"].get<std::string>());
                if (n.empty() || n.size() > 32) errors.push_back("domains: name '" + n + "' must be 1..32 characters");
                if (!seen.insert(n).second) errors.push_back("domains: " + n + " is declared twice");
                Props p; std::string unused, err;
                if (!props_from_json(o, p, unused, false, "domain " + n, err)) errors.push_back(err);
            }
        }
    }
    if (j.contains("fields") && j["fields"].is_array()) {
        for (const auto& fo : j["fields"]) {
            if (!fo.is_object() || !fo.contains("display")) continue;
            const std::string n = (fo.contains("name") && fo["name"].is_string())
                                      ? up_copy(fo["name"].get<std::string>()) : std::string("?");
            Props p; std::string dom, err;
            if (!props_from_json(fo["display"], p, dom, true, "field " + n + " display", err)) errors.push_back(err);
        }
    }
    return errors.size() == before;
}

bool apply_schema_json(const std::string& schema_path, const xbase::DbArea& A,
                       Report& rep, std::string& err)
{
    std::ifstream in(schema_path);
    if (!in) { err = "DISPLAY: cannot open schema: " + schema_path; return false; }
    nlohmann::json j;
    try { j = nlohmann::json::parse(in, nullptr, true, true); }
    catch (const std::exception& e) { err = std::string("DISPLAY: schema parse failed: ") + e.what(); return false; }

    // Gather and validate EVERYTHING before writing anything.
    std::vector<Domain> domains;
    if (j.contains("domains")) {
        if (!j["domains"].is_array()) { err = "DISPLAY: \"domains\" must be an array"; return false; }
        std::set<std::string> seen;
        for (const auto& o : j["domains"]) {
            if (!o.is_object() || !o.contains("name") || !o["name"].is_string()) {
                err = "DISPLAY: every domain needs a \"name\" string";
                return false;
            }
            Domain d;
            d.name = up_copy(o["name"].get<std::string>());
            if (d.name.empty() || d.name.size() > 32) {
                err = "DISPLAY: domain name '" + d.name + "' must be 1..32 characters";
                return false;
            }
            if (!seen.insert(d.name).second) { err = "DISPLAY: domain " + d.name + " is declared twice"; return false; }
            std::string unused;
            if (!props_from_json(o, d.p, unused, false, "domain " + d.name, err)) return false;
            d.origin = "DDL " + fs::path(schema_path).filename().string();
            domains.push_back(std::move(d));
        }
    }

    const std::string table = rules::table_name_for_area(A);
    std::set<std::string> table_fields;
    for (const auto& f : A.fields()) table_fields.insert(up_copy(f.name));

    std::vector<FieldEntry> fields;
    if (j.contains("fields") && j["fields"].is_array()) {
        for (const auto& fo : j["fields"]) {
            if (!fo.is_object() || !fo.contains("display")) continue;
            if (!fo.contains("name") || !fo["name"].is_string()) continue;
            FieldEntry e;
            e.table = table;
            e.field = up_copy(fo["name"].get<std::string>());
            if (!table_fields.count(e.field)) {
                err = "DISPLAY: field " + e.field + " has a display block but is not in " + table;
                return false;
            }
            if (!props_from_json(fo["display"], e.p, e.domain, true, table + "." + e.field, err)) return false;
            fields.push_back(std::move(e));
        }
    }

    if (domains.empty() && fields.empty()) {
        rep.notes.push_back("no \"domains\" and no field \"display\" blocks: nothing to store");
        return true;
    }

    const std::string schemas = own_schemas_dir(A);
    if (schemas.empty()) {
        err = "DISPLAY: " + table + " has no database (no schemas folder above " +
              rules::table_dir_for_area(A) + "); display properties were not stored";
        return false;
    }

    // A field naming a domain must be able to see it: declared here, or already
    // in this database or one above it.
    for (const auto& e : fields) {
        if (e.domain.empty()) continue;
        bool known = std::any_of(domains.begin(), domains.end(),
                                 [&](const Domain& d) { return d.name == e.domain; });
        for (const auto& dir : rules::schemas_chain_for_area(A)) {
            if (known) break;
            known = load(dir).domains.count(e.domain) > 0;
        }
        if (!known) {
            err = "DISPLAY: " + table + "." + e.field + " names domain " + e.domain +
                  ", which is neither in this schema nor in any database above the table";
            return false;
        }
    }

    for (const auto& d : domains) {
        bool changed = false;
        if (!put_domain(schemas, d, changed, err)) return false;
        (changed ? rep.domains_written : rep.domains_unchanged)++;
    }
    for (const auto& e : fields) {
        bool changed = false;
        if (!put_field(schemas, e, changed, err)) return false;
        (changed ? rep.fields_written : rep.fields_unchanged)++;
    }
    rep.notes.push_back("stored in database " + db_label(schemas));
    return true;
}

} // namespace dottalk::display
