// @dottalk.file v1
// subsystem: cli
// layer: command
// owns: DESCRIBE DATABASE (whole-database metadata, read-only)
// project: project.x64base.runtime
// lane: self_describing_objects
// owner: member.derald
// status: experimental
//
// See include/cli/describe_database.hpp for the contract and why every read
// here is read-only. Metadata viewer M1 (DQ-0082).

#include "cli/describe_database.hpp"

#include <algorithm>
#include <cstring>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

#include "cdx/cdx.hpp"
#include "cdx/cdx_meta.hpp"
#include "cnx/cnx.hpp"
#include "xbase/formats/cdx.gen.hpp"
#include "xbase/formats/cnx.gen.hpp"
#include "cli/command_output.hpp"
#include "cli/display_catalog_read.hpp"
#include "cli/rule_catalog.hpp"
#include "common/path_resolver.hpp"
#include "common/path_state.hpp"
#include "xbase.hpp"
#include "xbase/field_name_policy.hpp"

namespace fs = std::filesystem;
using nlohmann::ordered_json;

namespace cli::describedb {

ordered_json field_json(const cli::fielddisp::FieldDescription& d)
{
    ordered_json f;
    f["ordinal"]  = d.ordinal;
    f["name"]     = d.name;
    f["type"]     = std::string(1, d.type);
    f["length"]   = d.length;
    f["decimals"] = d.decimals;
    f["nullable"] = d.nullable;
    f["primary"]  = d.primary;
    f["display_width"] = ordered_json{{"value", d.display_width}, {"prov", d.display_width_prov}};
    f["align"]         = ordered_json{{"value", d.align},         {"prov", d.align_prov}};
    f["caption"]       = ordered_json{{"value", d.caption},       {"prov", d.caption_prov}};
    if (!d.caption_msgid.empty()) f["caption"]["msgid"] = d.caption_msgid;
    f["format"]        = ordered_json{{"value", d.format},        {"prov", d.format_prov}};
    f["hidden"]        = ordered_json{{"value", d.hidden},        {"prov", d.hidden_prov}};
    f["help"]          = ordered_json{{"value", d.help},          {"prov", d.help_prov}};
    if (!d.domain.empty()) f["domain"] = d.domain;
    return f;
}

namespace {

// Same bit order_hooks.cpp and cmd_use.cpp read for UNIQUE (CDX and CNX).
constexpr std::uint32_t kTagUnique = 0x0001;

std::string up(std::string s)
{
    for (char& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return s;
}

bool is_file(const fs::path& p)
{
    std::error_code ec;
    return fs::is_regular_file(p, ec);
}

bool is_dir(const fs::path& p)
{
    std::error_code ec;
    return fs::is_directory(p, ec);
}

// A file in `dir` whose name matches `name` ignoring case (Linux has case;
// the tree's bundles mix CASCADE_Customers.dbf with .CDX spellings).
fs::path find_ci(const fs::path& dir, const std::string& name)
{
    if (!is_dir(dir)) return {};
    const fs::path exact = dir / name;
    if (is_file(exact)) return exact;
    const std::string want = up(name);
    std::error_code ec;
    for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
        if (!it->is_regular_file(ec)) continue;
        if (up(it->path().filename().string()) == want) return it->path();
    }
    return {};
}

// Where a found file sits, said so that the answer is the same on every
// machine: relative to the database root when under it, else <SLOT>/<name>.
std::string where(const fs::path& root, const fs::path& p, const char* slot_label)
{
    std::error_code ec;
    const fs::path r = fs::weakly_canonical(root, ec);
    const fs::path q = fs::weakly_canonical(p, ec);
    const fs::path rel = q.lexically_relative(r);
    if (!rel.empty() && rel.generic_string().rfind("..", 0) != 0) return rel.generic_string();
    return std::string(slot_label) + "/" + p.filename().string();
}

std::string flavor_of(const xbase::DbArea& a)
{
    switch (a.kind()) {
    case xbase::AreaKind::V32:  return "x32";
    case xbase::AreaKind::V64:  return "x64";
    case xbase::AreaKind::V128: return "x64 vector";
    case xbase::AreaKind::Tup:  return "tup";
    default:                    return "unknown";
    }
}

template <class Header, class Entry, std::uint32_t Magic>
bool read_tags(const fs::path& p, std::vector<Entry>& out, std::string& err)
{
    std::ifstream in(p, std::ios::binary);   // read-only, never creates
    if (!in) { err = "cannot be read"; return false; }
    Header h{};
    bool ok = false;
    if constexpr (Magic == cdxfile::CDX_MAGIC) ok = cdxfile::disk::read(in, h);
    else                                       ok = cnxfile::disk::read(in, h);
    if (!ok || h.magic != Magic) { err = "not a container of this kind (bad magic)"; return false; }
    if (h.tagdir_offset == 0 || h.tag_count == 0) return true;
    if (h.tag_count > 4096) { err = "tag count " + std::to_string(h.tag_count) + " out of range"; return false; }
    in.clear();
    in.seekg(static_cast<std::streamoff>(h.tagdir_offset), std::ios::beg);
    for (std::uint32_t i = 0; i < h.tag_count; ++i) {
        Entry e{};
        bool rd = false;
        if constexpr (Magic == cdxfile::CDX_MAGIC) rd = cdxfile::disk::read(in, e);
        else                                       rd = cnxfile::disk::read(in, e);
        if (!rd) { err = "tag directory cut short"; return false; }
        out.push_back(e);
    }
    return true;
}

std::string entry_name(const char* raw, std::size_t n)
{
    std::string s(raw, strnlen(raw, n));
    return up(s);
}

ordered_json index_block(const xbase::DbArea& a, const fs::path& root, const fs::path& dbf_dir,
                         const std::string& stem)
{
    ordered_json list = ordered_json::array();
    // Search order: beside the DBF, the bundle's indexes/ folder, the INDEXES slot.
    std::vector<std::pair<fs::path, const char*>> dirs = {
        {dbf_dir, "DBF"}, {dbf_dir.parent_path() / "indexes", "INDEXES"}, {root / "indexes", "INDEXES"}};
    try { dirs.push_back({dottalk::paths::get_slot(dottalk::paths::Slot::INDEXES), "INDEXES"}); } catch (...) {}

    // A tag is named for its field: the logical name, or, for an x64 name
    // longer than 10 bytes, the descriptor token the writer used
    // (xbase::field_name_policy::plan_x64_unique_fallback: CASCADE's
    // Shipment_ID -> SHIPMENT_I, a colliding Warehouse_Name -> WAREHOUS~1).
    std::map<std::string, int> fieldno;   // upper name or token -> 1-based
    std::vector<std::string> logical;
    for (const auto& f : a.fields()) logical.push_back(f.name);
    const auto plans = xbase::field_name_policy::plan_x64_unique_fallback(logical);
    for (std::size_t i = 0; i < logical.size(); ++i) {
        fieldno.emplace(up(logical[i]), static_cast<int>(i + 1));
        if (i < plans.size()) fieldno.emplace(up(plans[i].descriptor_name), static_cast<int>(i + 1));
    }

    for (const char* ext : {".cdx", ".cnx"}) {
        fs::path hit;
        const char* label = "INDEXES";
        for (const auto& [d, l] : dirs) {
            hit = find_ci(d, stem + ext);
            if (!hit.empty()) { label = l; break; }
        }
        if (hit.empty()) continue;
        const bool cdx = std::string(ext) == ".cdx";
        ordered_json c;
        c["container"] = where(root, hit, label);
        c["format"] = cdx ? "CDX" : "CNX";
        std::string err;
        ordered_json tags = ordered_json::array();
        auto add_tag = [&](const std::string& name, std::uint32_t flags, std::uint32_t key_len) {
            ordered_json t;
            t["name"] = name;
            const auto f = fieldno.find(name);
            if (f != fieldno.end()) t["field"] = a.fields()[static_cast<std::size_t>(f->second - 1)].name;
            else                    t["field"] = nullptr;   // expression tag or renamed field
            t["unique"] = (flags & kTagUnique) != 0;
            // BUILDLMDB fills keys into the env and never writes the tag
            // directory back, so a CDX tag reads key_len 0 there (METAREPORT
            // note, 2026-09-22): only a real length is reported.
            if (key_len > 0) t["key_len"] = key_len;
            tags.push_back(std::move(t));
        };
        bool ok = false;
        if (cdx) {
            std::vector<cdxfile::TagDirEntry> es;
            ok = read_tags<cdxfile::CDXHeader, cdxfile::TagDirEntry, cdxfile::CDX_MAGIC>(hit, es, err);
            for (const auto& e : es) add_tag(entry_name(e.name, sizeof e.name), e.flags, e.key_len);
        } else {
            std::vector<cnxfile::TagDirEntry> es;
            ok = read_tags<cnxfile::CNXHeader, cnxfile::TagDirEntry, cnxfile::CNX_MAGIC>(hit, es, err);
            for (const auto& e : es) add_tag(entry_name(e.name, sizeof e.name), e.flags, e.key_len);
        }
        c["tags"] = std::move(tags);
        if (!ok) c["error"] = err;
        if (cdx) {
            ordered_json env;
            try {
                const fs::path ep = dottalk::paths::resolve_lmdb_env_for_cdx(hit);
                env["present"] = is_dir(ep);
                env["name"] = ep.filename().string();
            } catch (...) {
                env["present"] = false;
                env["name"] = nullptr;
            }
            std::string merr;
            const auto meta = xindex::cdxmeta::read_meta(hit.string(), &merr);   // read-only
            if (meta) env["key_format"] = meta->key_format;
            else      env["key_format"] = nullptr;
            c["lmdb_env"] = std::move(env);
        }
        list.push_back(std::move(c));
    }
    return list;
}

ordered_json relation_block(const fs::path& root, const fs::path& dbf_dir, const std::string& stem)
{
    // The DDL sidecar DDL CREATE ... EMIT SIDECARS writes: beside the DBF,
    // the bundle's meta/ folder, then the SCHEMAS slot (SchemaResolver's slot).
    std::vector<std::pair<fs::path, const char*>> dirs = {
        {dbf_dir, "DBF"}, {dbf_dir.parent_path() / "meta", "META"}, {root / "meta", "META"}};
    try { dirs.push_back({dottalk::paths::get_slot(dottalk::paths::Slot::SCHEMAS), "SCHEMAS"}); } catch (...) {}
    ordered_json r;
    fs::path hit;
    const char* label = "SCHEMAS";
    for (const auto& [d, l] : dirs) {
        hit = find_ci(d, stem + ".ddl.json");
        if (!hit.empty()) { label = l; break; }
    }
    ordered_json items = ordered_json::array();
    if (hit.empty()) {
        r["source"] = "none";
        r["items"] = std::move(items);
        return r;
    }
    r["source"] = where(root, hit, label);
    try {
        std::ifstream in(hit);
        const auto j = nlohmann::json::parse(in, nullptr, true, true);
        if (j.contains("relations") && j["relations"].is_array()) {
            for (const auto& rel : j["relations"]) {
                ordered_json o;
                o["name"] = rel.value("name", "");
                o["parent"] = rel.value("parent_table", "");
                o["child"] = rel.value("child_table", "");
                ordered_json on = ordered_json::array();
                if (rel.contains("on") && rel["on"].is_array())
                    for (const auto& p : rel["on"])
                        on.push_back(ordered_json{{"child", p.value("child", "")}, {"parent", p.value("parent", "")}});
                o["on"] = std::move(on);
                if (rel.contains("cardinality")) o["cardinality"] = rel["cardinality"];
                items.push_back(std::move(o));
            }
        }
    } catch (const std::exception& e) {
        r["error"] = std::string("sidecar unreadable: ") + e.what();
    }
    r["items"] = std::move(items);
    return r;
}

ordered_json rule_block(const xbase::DbArea& a, const fs::path& root)
{
    namespace rules = dottalk::constraints::rules;
    ordered_json r;
    ordered_json bindings = ordered_json::array();
    const auto chain = rules::schemas_chain_for_area(a);
    if (chain.empty()) {
        r["source"] = "none";
        r["bindings"] = std::move(bindings);
        return r;
    }
    const auto db = rules::load_database(chain.front());
    if (db->kind == rules::SourceKind::None) r["source"] = "none";
    else r["source"] = where(root, fs::path(chain.front()), "SCHEMAS") +
                       (db->kind == rules::SourceKind::Catalog ? " (SYSRULE/SYSRULEBIND)" : " (text rules)");
    const auto t = db->bindings.find(rules::table_name_for_area(a));
    if (t != db->bindings.end()) {
        for (const auto& [field, b] : t->second)
            bindings.push_back(ordered_json{{"field", field}, {"rule", b.rule}, {"unique", b.unique}});
    }
    r["bindings"] = std::move(bindings);
    return r;
}

} // namespace

bool describe_database(const std::string& dir_in, ordered_json& out, std::string& err)
{
    fs::path root(dir_in);
    if (root.is_relative()) {
        try { root = dottalk::paths::get_slot(dottalk::paths::Slot::DATA) / root; } catch (...) {}
    }
    if (!is_dir(root)) { err = "no folder '" + dir_in + "'."; return false; }

    // A plain folder of DBFs, or a bundle root that keeps them in dbf/.
    auto list_dbfs = [](const fs::path& d) {
        std::vector<fs::path> v;
        std::error_code ec;
        for (fs::directory_iterator it(d, ec), end; !ec && it != end; it.increment(ec)) {
            if (!it->is_regular_file(ec)) continue;
            if (up(it->path().extension().string()) == ".DBF") v.push_back(it->path());
        }
        std::sort(v.begin(), v.end(), [](const fs::path& x, const fs::path& y) {
            return up(x.filename().string()) < up(y.filename().string());
        });
        return v;
    };
    std::string layout = "folder";
    fs::path dbf_dir = root;
    auto dbfs = list_dbfs(root);
    if (dbfs.empty() && is_dir(root / "dbf")) {
        layout = "bundle";
        dbf_dir = root / "dbf";
        dbfs = list_dbfs(dbf_dir);
    }
    if (dbfs.empty()) { err = "no .dbf tables in '" + dir_in + "'."; return false; }

    ordered_json doc;
    doc["describe"] = cli::fielddisp::kContract;
    doc["object"] = ordered_json{{"kind", "database"}, {"path", dir_in}, {"layout", layout},
                                 {"dbf_dir", where(root, dbf_dir, "DBF")}};
    ordered_json tables = ordered_json::array();
    ordered_json skipped = ordered_json::array();
    std::size_t nfields = 0, with_idx = 0, with_rel = 0, with_pk = 0;

    for (const auto& p : dbfs) {
        const std::string stem = p.stem().string();
        xbase::DbArea a;
        try {
            a.open(p.string(), xbase::DbArea::OpenMode::ReadOnly);
        } catch (const std::exception& e) {
            skipped.push_back(ordered_json{{"file", p.filename().string()}, {"why", e.what()}});
            continue;
        } catch (...) {
            skipped.push_back(ordered_json{{"file", p.filename().string()}, {"why", "could not be opened"}});
            continue;
        }
        auto fs_ = cli::fielddisp::describe_fields(a);
        std::string stored;
        dottalk::display::overlay_all(a, fs_, stored);

        ordered_json t;
        t["name"] = stem;
        t["file"] = p.filename().string();
        t["flavor"] = flavor_of(a);
        t["records"] = a.recCount();
        t["stored"] = stored;
        ordered_json fields = ordered_json::array();
        ordered_json pk = ordered_json::array();
        for (const auto& d : fs_) {
            fields.push_back(field_json(d));
            if (d.primary) pk.push_back(d.name);
        }
        nfields += fs_.size();
        if (!pk.empty()) ++with_pk;
        t["primary_key"] = std::move(pk);
        t["fields"] = std::move(fields);
        t["indexes"] = index_block(a, root, dbf_dir, stem);
        if (!t["indexes"].empty()) ++with_idx;
        t["relations"] = relation_block(root, dbf_dir, stem);
        if (!t["relations"]["items"].empty()) ++with_rel;
        t["rules"] = rule_block(a, root);
        try { a.close(); } catch (...) {}
        tables.push_back(std::move(t));
    }

    doc["summary"] = ordered_json{{"tables", tables.size()}, {"fields", nfields},
                                  {"with_primary_key", with_pk}, {"with_indexes", with_idx},
                                  {"with_relations", with_rel}, {"skipped", skipped.size()}};
    doc["tables"] = std::move(tables);
    doc["skipped"] = std::move(skipped);
    out = std::move(doc);
    return true;
}

void print_database_text(const ordered_json& doc)
{
    const auto& o = doc["object"];
    const auto& s = doc["summary"];
    cli::cmdout::print_line("DESCRIBE DATABASE " + o["path"].get<std::string>() + "  (" +
                            doc["describe"].get<std::string>() + ", " + o["layout"].get<std::string>() +
                            ", tables in " + o["dbf_dir"].get<std::string>() + ")");
    cli::cmdout::print_line("  tables: " + std::to_string(s["tables"].get<std::size_t>()) +
                            "  fields: " + std::to_string(s["fields"].get<std::size_t>()) +
                            "  with primary key: " + std::to_string(s["with_primary_key"].get<std::size_t>()) +
                            "  with indexes: " + std::to_string(s["with_indexes"].get<std::size_t>()) +
                            "  with relations: " + std::to_string(s["with_relations"].get<std::size_t>()) +
                            "  skipped: " + std::to_string(s["skipped"].get<std::size_t>()));
    for (const auto& t : doc["tables"]) {
        std::string line = "  " + t["name"].get<std::string>() + "  " + t["flavor"].get<std::string>() +
                           "  records " + std::to_string(t["records"].get<long long>()) +
                           "  fields " + std::to_string(t["fields"].size());
        if (!t["primary_key"].empty()) line += "  key " + t["primary_key"][0].get<std::string>();
        cli::cmdout::print_line(line);
        for (const auto& c : t["indexes"]) {
            std::string l = "      index " + c["format"].get<std::string>() + " " + c["container"].get<std::string>() + ":";
            for (const auto& g : c["tags"]) {
                l += " " + g["name"].get<std::string>();
                if (g["unique"].get<bool>()) l += "(unique)";
                if (g["field"].is_null()) l += "(no field)";
            }
            if (c.contains("lmdb_env"))
                l += c["lmdb_env"]["present"].get<bool>() ? "  [lmdb env present]" : "  [lmdb env MISSING]";
            if (c.contains("error")) l += "  [" + c["error"].get<std::string>() + "]";
            cli::cmdout::print_line(l);
        }
        const auto& r = t["relations"];
        for (const auto& it : r["items"]) {
            std::string l = "      relation " + it["parent"].get<std::string>() + " -> " + it["child"].get<std::string>() + " on";
            for (const auto& p : it["on"]) l += " " + p["child"].get<std::string>() + "=" + p["parent"].get<std::string>();
            cli::cmdout::print_line(l);
        }
        for (const auto& b : t["rules"]["bindings"]) {
            std::string l = "      rule " + b["field"].get<std::string>() + " -> " +
                            (b["rule"].get<std::string>().empty() ? std::string("(inline)") : b["rule"].get<std::string>());
            if (b["unique"].get<bool>()) l += " unique";
            cli::cmdout::print_line(l);
        }
    }
    for (const auto& k : doc["skipped"])
        cli::cmdout::print_line("  skipped " + k["file"].get<std::string>() + ": " + k["why"].get<std::string>());
}

} // namespace cli::describedb
