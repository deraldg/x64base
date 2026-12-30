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
// here is read-only. Metadata viewer M1 (DQ-0091).

#include "cli/describe_database.hpp"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

#include "cdx/cdx_meta.hpp"
#include "cli/command_output.hpp"
#include "cli/ddl_sidecar_relations.hpp"
#include "cli/display_catalog_read.hpp"
#include "cli/key_catalog.hpp"
#include "cli/rule_catalog.hpp"
#include "cli/table_index_locate.hpp"
#include "common/path_resolver.hpp"
#include "common/path_state.hpp"
#include "xbase.hpp"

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
    if (d.autoinc) f["autoinc"] = true;                                 // AUTOINC plan, VFP step
    if (d.key_seq > 0 && d.key_parts >= 2) f["key_seq"] = d.key_seq;   // DQ-0149 K1
    if (d.required) f["required"] = true;                               // AIF-184 RD3
    if (!d.default_value.empty()) f["default"] = d.default_value;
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

std::string up(std::string s)
{
    for (char& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return s;
}

bool is_dir(const fs::path& p)
{
    std::error_code ec;
    return fs::is_directory(p, ec);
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

// Index containers through the shared finder (cli::tableidx, metadata
// refactor R2): the container WORKSPACE OPEN would attach, by the same
// search, plus a bundle's own indexes/ folders right after the DBF's.
ordered_json index_block(const xbase::DbArea& a, const fs::path& root, const fs::path& dbf_dir,
                         const fs::path& dbf_path)
{
    namespace ti = cli::tableidx;
    ordered_json list = ordered_json::array();
    const std::vector<fs::path> extra = {dbf_dir.parent_path() / "indexes", root / "indexes"};
    const auto ix = ti::table_index(a, dbf_path, extra);
    if (!ix) return list;
    const fs::path* hit = &ix->container;
    const bool cdx = ix->format == "CDX";
    ordered_json c;
    // Name the slot the finder took it from: a flavor slot is WORKSPACE
    // OPEN's last resort (AIF-099), and saying INDEXES there would hide it.
    const char* slot = "INDEXES";
    auto same_dir = [&](dottalk::paths::Slot s) {
        try {
            std::error_code e1, e2;
            return fs::weakly_canonical(hit->parent_path(), e1) ==
                   fs::weakly_canonical(dottalk::paths::get_slot(s), e2);
        } catch (...) { return false; }
    };
    if (!same_dir(dottalk::paths::Slot::INDEXES)) {
        if (same_dir(dottalk::paths::Slot::INDEXES_X32))      slot = "INDEXES_X32";
        else if (same_dir(dottalk::paths::Slot::INDEXES_X64)) slot = "INDEXES_X64";
    }
    c["container"] = where(root, *hit, slot);
    c["format"] = ix->format;
    ordered_json tags = ordered_json::array();
    for (const auto& e : ix->tags) {
        ordered_json t;
        t["name"] = e.name;
        if (!e.field.empty()) t["field"] = e.field;
        else                  t["field"] = nullptr;   // expression tag or renamed field
        t["unique"] = e.unique;
        // BUILDLMDB fills keys into the env and never writes the tag
        // directory back, so a CDX tag reads key_len 0 there (METAREPORT
        // note, 2026-09-22): only a real length is reported.
        if (e.key_len > 0) t["key_len"] = e.key_len;
        tags.push_back(std::move(t));
    }
    c["tags"] = std::move(tags);
    if (!ix->error.empty()) c["error"] = ix->error;
    if (cdx) {
        ordered_json env;
        try {
            const fs::path ep = dottalk::paths::resolve_lmdb_env_for_cdx(*hit);
            env["present"] = is_dir(ep);
            env["name"] = ep.filename().string();
        } catch (...) {
            env["present"] = false;
            env["name"] = nullptr;
        }
#if DOTTALK_HAS_XINDEX
        std::string merr;
        const auto meta = xindex::cdxmeta::read_meta(hit->string(), &merr);   // read-only
        if (meta) env["key_format"] = meta->key_format;
        else      env["key_format"] = nullptr;
#else
        env["key_format"] = nullptr;   // a build without the index library cannot read .meta
#endif
        c["lmdb_env"] = std::move(env);
    }
    list.push_back(std::move(c));
    return list;
}

ordered_json relation_block(const fs::path& root, const fs::path& dbf_dir, const std::string& stem)
{
    // The DDL sidecar DDL CREATE ... EMIT SIDECARS writes, through the shared
    // reader (cli::ddlrel, M5a): x64base_sqld's META kind 7 reads it too.
    const auto rels = cli::ddlrel::read_table_relations(root, dbf_dir, stem);
    ordered_json r;
    ordered_json items = ordered_json::array();
    if (rels.sidecar.empty()) {
        r["source"] = "none";
        r["items"] = std::move(items);
        return r;
    }
    r["source"] = where(root, rels.sidecar, rels.where_label.c_str());
    for (const auto& rel : rels.items) {
        ordered_json o;
        o["name"] = rel.name;
        o["parent"] = rel.parent;
        o["child"] = rel.child;
        ordered_json on = ordered_json::array();
        for (const auto& p : rel.on) on.push_back(ordered_json{{"child", p.child}, {"parent", p.parent}});
        o["on"] = std::move(on);
        if (rel.has_cardinality) o["cardinality"] = rel.cardinality;
        items.push_back(std::move(o));
    }
    if (!rels.error.empty()) r["error"] = rels.error;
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
        r["definitions"] = ordered_json::array();
        return r;
    }
    const auto db = rules::load_database(chain.front());
    if (db->kind == rules::SourceKind::None) r["source"] = "none";
    else r["source"] = where(root, fs::path(chain.front()), "SCHEMAS") +
                       (db->kind == rules::SourceKind::Catalog ? " (SYSRULE/SYSRULEBIND)" : " (text rules)");
    const auto t = db->bindings.find(rules::table_name_for_area(a));
    // The definition of each bound rule (M3b, DQ-0093): the Workbench shows
    // what a rule asks for, not only its name. Found up the schemas chain the
    // way rules::resolve_field finds it (nearest database first).
    ordered_json defs = ordered_json::array();
    std::vector<std::string> named;
    if (t != db->bindings.end()) {
        for (const auto& [field, b] : t->second) {
            ordered_json o{{"field", field}, {"rule", b.rule}, {"unique", b.unique}};
            if (b.ov.any()) {
                ordered_json ov;
                if (b.ov.required) ov["required"] = *b.ov.required;
                if (b.ov.min_value) ov["min"] = *b.ov.min_value;
                if (b.ov.max_value) ov["max"] = *b.ov.max_value;
                if (b.ov.enum_csv) ov["enum"] = *b.ov.enum_csv;
                if (b.ov.pattern) ov["pattern"] = *b.ov.pattern;
                if (b.ov.default_value) ov["default"] = *b.ov.default_value;
                if (b.ov.message) ov["message"] = *b.ov.message;
                o["overrides"] = std::move(ov);
            }
            bindings.push_back(std::move(o));
            if (!b.rule.empty() && std::find(named.begin(), named.end(), b.rule) == named.end())
                named.push_back(b.rule);
        }
    }
    std::sort(named.begin(), named.end());
    for (const auto& name : named) {
        ordered_json d{{"name", name}};
        bool found = false;
        for (const auto& dir : chain) {
            const auto ddb = (dir == chain.front()) ? db : rules::load_database(dir);
            const auto it = ddb->rules.find(name);
            if (it == ddb->rules.end()) continue;
            const auto& c = it->second.c;
            d["defined_in"] = where(root, fs::path(dir), "SCHEMAS");
            d["descr"] = it->second.descr;
            d["required"] = c.required;
            if (c.min_value) d["min"] = *c.min_value;
            if (c.max_value) d["max"] = *c.max_value;
            if (!c.enum_values.empty()) d["enum"] = c.enum_values;
            if (c.pattern) d["pattern"] = *c.pattern;
            if (c.default_value) d["default"] = *c.default_value;
            if (!c.message.empty()) d["message"] = c.message;
            found = true;
            break;
        }
        if (!found) d["defined_in"] = "";   // bound but defined nowhere: enforces nothing
        defs.push_back(std::move(d));
    }
    r["bindings"] = std::move(bindings);
    r["definitions"] = std::move(defs);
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
    // The same walk WORKSPACE OPEN uses (cli::tableidx::list_dbfs).
    const auto list_dbfs = [](const fs::path& d) { return cli::tableidx::list_dbfs(d); };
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
        // DQ-0149 K1: the key's fields in key order, one-field or composite.
        std::vector<std::string> pk_names;
        bool composite = false;
        for (const auto& d : fs_) {
            fields.push_back(field_json(d));
            if (d.key_seq > 0) {
                if (pk_names.size() < static_cast<std::size_t>(d.key_seq)) pk_names.resize(static_cast<std::size_t>(d.key_seq));
                pk_names[static_cast<std::size_t>(d.key_seq - 1)] = d.name;
                composite = composite || d.key_parts >= 2;
            }
        }
        ordered_json pk = ordered_json::array();
        for (const auto& n : pk_names) pk.push_back(n);
        nfields += fs_.size();
        if (!pk.empty()) ++with_pk;
        t["primary_key"] = std::move(pk);
        if (composite) t["primary_key_enforced"] = false;
        {
            // DQ-0149 K1, second part: UNIQUE keys (SYSKEY/SYSKEYFLD), only when present.
            ordered_json keys = ordered_json::array();
            for (const auto& k : dottalk::keys::keys_for_area(a)) {
                ordered_json kf = ordered_json::array();
                for (const auto& f : k.fields) kf.push_back(f);
                keys.push_back(ordered_json{{"name", k.name}, {"kind", k.kind}, {"fields", std::move(kf)},
                                            {"enforced", false}});
            }
            if (!keys.empty()) t["keys"] = std::move(keys);
        }
        t["fields"] = std::move(fields);
        t["indexes"] = index_block(a, root, dbf_dir, p);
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
        if (!t["primary_key"].empty()) {
            std::string pk;
            for (const auto& n : t["primary_key"]) pk += (pk.empty() ? "" : ",") + n.get<std::string>();
            line += "  key " + pk;
        }
        cli::cmdout::print_line(line);
        if (t.contains("keys")) {
            for (const auto& k : t["keys"]) {
                std::string l = "      unique key " + k["name"].get<std::string>() + ":";
                std::string sep = " ";
                for (const auto& f : k["fields"]) { l += sep + f.get<std::string>(); sep = ", "; }
                l += " (declared, not enforced)";
                cli::cmdout::print_line(l);
            }
        }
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
