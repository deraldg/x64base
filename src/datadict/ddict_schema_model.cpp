// @dottalk.file v1
// subsystem: datadict
// layer: service
// owns: harvest snapshot schema model shared by the Workbench Metadata page and DDICT (metadata viewer M3/M4, DQ-0093/DQ-0094)
// project: project.x64base.runtime
// lane: AIF-201
// owner: member.derald
// status: candidate
#include "datadict/ddict_schema_model.hpp"
#include "datadict/ddict_catalog_view.hpp"
#include "datadict/ddict_read_helpers.hpp"
#include <nlohmann/json.hpp>
#include <algorithm>
#include <cctype>
#include <map>
#include <set>
#include <unordered_map>

namespace dottalk::datadict {
namespace fs = std::filesystem;

namespace {

// "stored" / "domain:MONEY": the distinct provenances of a field's stored
// display properties, as DESCRIBE reports them.
std::string display_source(const std::string& prov_json) {
    std::set<std::string> seen;
    try {
        const auto j = nlohmann::json::parse(prov_json);
        for (const auto& [k, v] : j.items()) if (v.is_string()) seen.insert(v.get<std::string>());
    } catch (...) { return prov_json; }
    std::string out;
    for (const auto& s : seen) out += (out.empty() ? "" : ", ") + s;
    return out;
}

std::string json_text(const nlohmann::json& v) {
    if (v.is_string()) return v.get<std::string>();
    if (v.is_array()) {
        std::string out;
        for (const auto& x : v) out += (out.empty() ? "" : ",") + json_text(x);
        return out;
    }
    return v.dump();
}

// What a rule asks for, in one line: "required; 0 .. 4.0; one of A,B; pattern p".
std::string constraint_text(const nlohmann::json& d) {
    std::string out;
    auto add = [&](const std::string& s) { out += (out.empty() ? "" : "; ") + s; };
    auto get = [&](const char* k) { return d.contains(k) ? json_text(d.at(k)) : std::string{}; };
    if (d.contains("required")) {
        const auto& r = d.at("required");
        if ((r.is_boolean() && r.get<bool>()) || (r.is_string() && r.get<std::string>() == "T")) add("required");
        else if (r.is_string() && r.get<std::string>() == "F") add("not required");
    }
    const auto lo = get("min"), hi = get("max");
    if (!lo.empty() && !hi.empty()) add(lo + " .. " + hi);
    else if (!lo.empty()) add("at least " + lo);
    else if (!hi.empty()) add("at most " + hi);
    if (const auto e = get("enum"); !e.empty()) add("one of " + e);
    if (const auto p = get("pattern"); !p.empty()) add("pattern " + p);
    if (const auto msg = get("message"); !msg.empty()) add("message \"" + msg + "\"");
    return out;
}

void rule_detail(MetaField& f, const std::string& def_json, const std::string& over_json) {
    nlohmann::json def = nlohmann::json::object(), over = nlohmann::json::object();
    try { if (!def_json.empty()) def = nlohmann::json::parse(def_json); } catch (...) {}
    try { if (!over_json.empty()) over = nlohmann::json::parse(over_json); } catch (...) {}
    f.rule_constraint = constraint_text(def);
    if (!over.empty()) {
        const auto o = constraint_text(over);
        f.rule_constraint += (f.rule_constraint.empty() ? "" : "; ") + std::string("overridden: ") + o;
    }
    if (def.contains("defined_in")) {
        f.rule_defined_in = json_text(def.at("defined_in"));
        if (f.rule_defined_in.empty()) f.rule_defined_in = "defined nowhere (enforces nothing)";
    }
    if (def.contains("descr") && !json_text(def.at("descr")).empty())
        f.rule_constraint += (f.rule_constraint.empty() ? "" : " -- ") + json_text(def.at("descr"));
}

bool has_dictionary(const fs::path& dir) {
    std::error_code ec;
    for (const char* stem : {"DATA_DICTIONARY_OBJECTS", "data_dictionary_objects", "DDOBJECT", "ddobject"})
        for (const char* ext : {".dbf", ".DBF"})
            if (fs::is_regular_file(dir / (std::string(stem) + ext), ec)) return true;
    return false;
}

std::string lower(std::string s) { return lower_copy(std::move(s)); }

// The catalog view keeps source artifacts in their own key domain
// ("x64:artifact:<id>"); the page shows the harvest's own run id.
std::string artifact(const std::string& id) {
    const std::string domain = "x64:artifact:";
    return id.rfind(domain, 0) == 0 ? id.substr(domain.size()) : id;
}

bool printable(const std::string& s) {
    return std::all_of(s.begin(), s.end(), [](unsigned char c) { return c >= 0x20 || c == '\t'; });
}

} // namespace

std::vector<MetadataSource> metadata_sources(const fs::path& data_root) {
    std::vector<MetadataSource> out;
    std::error_code ec;
    const fs::path harvest = data_root / "datadict" / "harvest";
    std::vector<fs::path> dated;
    if (fs::is_directory(harvest, ec))
        for (const auto& e : fs::directory_iterator(harvest, ec))
            if (e.is_directory(ec) && has_dictionary(e.path())) dated.push_back(e.path());
    // Folder names are ISO dates, so name order is date order; newest first.
    std::sort(dated.begin(), dated.end(), [](const fs::path& a, const fs::path& b) {
        return a.filename().string() > b.filename().string();
    });
    for (const auto& d : dated)
        out.push_back({"Harvest snapshot " + d.filename().string(), d, true});
    const fs::path live = data_root / "datadict";
    if (has_dictionary(live)) out.push_back({"Live dictionary (datadict)", live, false});
    return out;
}

MetadataModel inspect_metadata(const fs::path& folder) {
    MetadataModel m;
    m.folder = folder;
    std::error_code ec;
    if (!fs::is_directory(folder, ec)) { m.error = "No folder " + folder.string(); return m; }
    if (!has_dictionary(folder)) {
        m.error = "No Data Dictionary tables (DD* or DATA_DICTIONARY_*) in " + folder.string();
        return m;
    }
    const auto view = read_catalog_view(folder);
    m.diagnostics = view.diagnostics;
    const auto& objects = view.rows("DDOBJECT");
    const auto& attrs = view.rows("DDATTR");
    const auto& edges = view.rows("DDEDGE");
    const auto& evids = view.rows("DDEVID");
    m.objects = objects.size(); m.attributes = attrs.size(); m.edges = edges.size();
    if (objects.empty()) { m.error = "The dictionary in " + folder.string() + " has no readable objects"; return m; }

    std::unordered_map<std::string, const DDictRow*> obj;
    for (const auto& r : objects) obj[value_of(r, "OBJID")] = &r;
    std::unordered_map<std::string, std::map<std::string, std::string>> attr;
    for (const auto& r : attrs) {
        std::string v = value_of(r, "ATTRVAL");
        if (v.empty()) { const auto memo = value_of(r, "ATTRMEMO"); if (printable(memo)) v = memo; }
        attr[value_of(r, "OBJID")][lower(value_of(r, "ATTRNAME"))] = v;
    }
    auto a = [&](const std::string& id, const char* name) {
        const auto it = attr.find(id);
        if (it == attr.end()) return std::string{};
        const auto jt = it->second.find(name);
        return jt == it->second.end() ? std::string{} : jt->second;
    };
    std::unordered_map<std::string, std::vector<MetaEvidence>> evidence;
    for (const auto& r : evids)
        evidence[value_of(r, "OBJID")].push_back({value_of(r, "KIND"), value_of(r, "CONF"),
                                                  artifact(value_of(r, "SRCID")), value_of(r, "DETAIL")});

    // Families first, in object order; then their tables through HAS_TABLE.
    std::unordered_map<std::string, std::size_t> fam_ix, tab_ix;
    for (const auto& r : objects) {
        if (value_of(r, "OBJTYPE") != "SCHEMA_FAMILY") continue;
        const auto id = value_of(r, "OBJID");
        MetaFamily f{id, value_of(r, "NAME"), a(id, "category"), value_of(r, "OWNER"),
                     a(id, "lives"), a(id, "licence"), {}, {}, {}, {}};
        try {
            const auto mf = nlohmann::json::parse(a(id, "measured_from"));
            if (mf.contains("register_groups")) f.register_groups = json_text(mf.at("register_groups"));
            if (mf.contains("dbf_dir")) f.dbf_dir = json_text(mf.at("dbf_dir"));
        } catch (...) {}
        f.copy_of = a(id, "copy_of");
        const auto shown = a(id, "family_name");
        if (!shown.empty() && shown != f.name) f.name = f.name + "  (" + shown + ")";
        fam_ix[id] = m.families.size();
        m.families.push_back(std::move(f));
        m.families.back().evidence = evidence[id];
    }
    auto table_for = [&](const std::string& id, std::size_t family) -> std::size_t {
        if (auto it = tab_ix.find(id); it != tab_ix.end()) return it->second;
        const auto o = obj.find(id);
        MetaTable t;
        t.id = id.rfind("x64:", 0) == 0 ? id.substr(4) : id;
        t.family_index = family;
        t.family = family < m.families.size() ? m.families[family].name : "(no family)";
        if (o != obj.end()) {
            t.name = value_of(*o->second, "NAME"); t.profile = value_of(*o->second, "PROFILE");
            t.run = artifact(value_of(*o->second, "SRCID"));
        }
        t.kind = a(id, "kind"); t.rows = a(id, "rows"); t.flavor = a(id, "flavor");
        t.primary_key = a(id, "primary_key"); t.where = a(id, "where"); t.rules_source = a(id, "rules_source");
        t.lane = a(id, "lane"); t.seed = a(id, "seed"); t.schema_doc = a(id, "schema_doc"); t.about = a(id, "about");
        t.evidence = evidence[id];
        try {
            const auto rel = a(id, "relations_on");
            if (!rel.empty())
                for (const auto& r : nlohmann::json::parse(rel)) {
                    DeclaredRelation d;
                    d.parent = r.value("parent", std::string{});
                    d.child = r.value("child", std::string{});
                    for (const auto& pr : r.value("on", nlohmann::json::array()))
                        if (pr.is_array() && pr.size() == 2)   // header / SQLite pairs are [parent, child]
                            d.on.emplace_back(json_text(pr[1]), json_text(pr[0]));
                        else if (pr.is_object())               // DESCRIBE DATABASE: {"child", "parent"}
                            d.on.emplace_back(pr.value("child", std::string{}), pr.value("parent", std::string{}));
                    for (const auto& n : r.value("missing", nlohmann::json::array())) d.missing.push_back(json_text(n));
                    t.declared.push_back(std::move(d));
                }
        } catch (...) {}
        tab_ix[id] = m.tables.size();
        m.tables.push_back(std::move(t));
        return m.tables.size() - 1;
    };
    for (const auto& r : edges)
        if (value_of(r, "EDGETYPE") == "HAS_TABLE") {
            const auto fi = fam_ix.find(value_of(r, "FROMOBJ"));
            if (fi == fam_ix.end()) continue;
            const auto ti = table_for(value_of(r, "TOOBJ"), fi->second);
            m.families[fi->second].tables.push_back(ti);
        }
    // A dictionary with tables but no families (the live DD* catalog) still shows
    // its tables, under one "(no family)" entry.
    std::vector<std::size_t> loose;
    const auto loose_family = m.families.size();
    for (const auto& r : objects)
        if (value_of(r, "OBJTYPE") == "CATALOG_TABLE" && !tab_ix.count(value_of(r, "OBJID")))
            loose.push_back(table_for(value_of(r, "OBJID"), loose_family));
    if (!loose.empty()) m.families.push_back({"", "(no family)", "", "", "", "", {}, {}, {}, loose, {}});

    for (const auto& r : edges) {
        const auto type = value_of(r, "EDGETYPE");
        const auto from = value_of(r, "FROMOBJ"), to = value_of(r, "TOOBJ");
        const auto ft = tab_ix.find(from);
        if (type == "HAS_FIELD" && ft != tab_ix.end()) {
            MetaField f{a(to, "ordinal"), obj.count(to) ? value_of(*obj[to], "NAME") : to,
                        a(to, "type"), a(to, "width"), a(to, "decimals")};
            f.caption = a(to, "display_caption"); f.msgid = a(to, "display_msgid");
            f.format = a(to, "display_format"); f.hidden = a(to, "display_hidden");
            f.help = a(to, "display_help"); f.domain = a(to, "display_domain");
            if (const auto p = a(to, "display_prov"); !p.empty()) f.display_source = display_source(p);
            f.rule = a(to, "rule"); f.rule_unique = a(to, "rule_unique");
            rule_detail(f, a(to, "rule_definition"), a(to, "rule_overrides"));
            m.tables[ft->second].fields.push_back(std::move(f));
        } else if (type == "HAS_INDEX_TAG" && ft != tab_ix.end()) {
            m.tables[ft->second].tags.push_back({obj.count(to) ? value_of(*obj[to], "NAME") : to, a(to, "on"),
                                                a(to, "unique"), a(to, "container"), a(to, "format")});
        } else if (type == "REFERENCES") {
            const auto tt = tab_ix.find(to);
            if (ft == tab_ix.end() || tt == tab_ix.end()) continue;
            auto& child = m.tables[ft->second];
            auto& parent = m.tables[tt->second];
            child.relations.push_back({"references (parent)", parent.name, parent.family});
            parent.relations.push_back({"referenced by (child)", child.name, child.family});
        }
    }
    for (auto& t : m.tables)
        std::stable_sort(t.fields.begin(), t.fields.end(), [](const MetaField& x, const MetaField& y) {
            auto n = [](const std::string& s) { try { return std::stol(s); } catch (...) { return 0L; } };
            return n(x.ordinal) < n(y.ordinal);
        });
    return m;
}

namespace {
bool contains(const std::string& hay, const std::string& needle) {
    return needle.empty() || lower(hay).find(needle) != std::string::npos;
}
}

std::vector<std::size_t> metadata_family_matches(const MetadataModel& m, const std::string& text,
                                                 const std::string& kind) {
    const auto needle = lower(trim_copy(text));
    std::vector<std::size_t> out;
    for (std::size_t i = 0; i < m.families.size(); ++i) {
        const auto& f = m.families[i];
        if (!kind.empty() && lower(f.kind) != lower(kind)) continue;
        bool hit = contains(f.name, needle);
        for (std::size_t k = 0; !hit && k < f.tables.size(); ++k) hit = contains(m.tables[f.tables[k]].name, needle);
        if (hit) out.push_back(i);
    }
    return out;
}

std::vector<std::size_t> metadata_table_matches(const MetadataModel& m, std::size_t family, const std::string& text) {
    std::vector<std::size_t> out;
    if (family >= m.families.size()) return out;
    const auto needle = lower(trim_copy(text));
    const auto& f = m.families[family];
    const bool whole = contains(f.name, needle);
    for (const auto ti : f.tables)
        if (whole || contains(m.tables[ti].name, needle)) out.push_back(ti);
    return out;
}


// ---- M4 (DQ-0094): diff and anomalies ------------------------------------
namespace {
std::string upper(std::string s) {
    for (auto& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return s;
}
std::string field_type(const MetaField& f) {
    std::string t = f.type;
    const bool sized = !f.width.empty() && f.width != "0";
    if (sized) t += "(" + f.width + (f.decimals.empty() || f.decimals == "0" ? "" : "," + f.decimals) + ")";
    return t;
}
std::string tag_text(const MetaTag& g) {
    return "on " + g.on + (g.unique == "T" ? " unique" : "") + (g.format.empty() ? "" : " " + g.format);
}
std::string display_text(const MetaField& f) {
    std::string out;
    auto add = [&](const char* k, const std::string& v) { if (!v.empty()) out += (out.empty() ? "" : "; ") + std::string(k) + " " + v; };
    add("caption", f.caption); add("format", f.format); add("hidden", f.hidden); add("help", f.help); add("domain", f.domain);
    return out;
}
std::string rule_text(const MetaField& f) {
    if (!f.has_rule()) return {};
    return (f.rule.empty() ? "(inline)" : f.rule) + (f.rule_unique == "T" ? " unique" : "") +
           (f.rule_constraint.empty() ? "" : ": " + f.rule_constraint);
}
bool is_view(const MetaTable& t) { return lower(t.kind) == "view"; }
}

std::string family_key(const MetaFamily& f) {
    const auto p = f.name.find("  (");
    return p == std::string::npos ? f.name : f.name.substr(0, p);
}

std::size_t find_family(const MetadataModel& m, const std::string& name) {
    const auto want = lower(trim_copy(name));
    for (std::size_t i = 0; i < m.families.size(); ++i)
        if (lower(family_key(m.families[i])) == want || lower(m.families[i].name) == want) return i;
    return static_cast<std::size_t>(-1);
}

namespace {
// The original's table key a copy's table name maps to: the same name, or the
// one it ends with after a "_" (CASCADE_AP_INVOICES -> AP_INVOICES), longest wins.
std::string copy_key(const std::map<std::string, const MetaTable*>& originals, const std::string& name) {
    if (originals.count(name)) return name;
    std::string best;
    for (const auto& [k, v] : originals)
        if (name.size() > k.size() + 1 && name.compare(name.size() - k.size(), k.size(), k) == 0 &&
            name[name.size() - k.size() - 1] == '_' && k.size() > best.size())
            best = k;
    return best.empty() ? name : best;
}
// An index's key field, for comparing across engines: the first name in its
// key expression ("ArtistId", "UPPER(NAME)" -> NAME, "ID,PID" -> ID).
// A primary key text ("ID" or "A, B") as upper-case field names.
std::vector<std::string> split_key_fields(const std::string& pk) {
    std::vector<std::string> out;
    std::string cur;
    for (const char c : pk + ",") {
        if (c == ',' || c == '+' || c == ' ' || c == '(' || c == ')') {
            if (!cur.empty()) out.push_back(upper(cur));
            cur.clear();
        } else if (c != '"' && c != '[' && c != ']' && c != '\'') cur += c;
    }
    return out;
}
std::string key_field(const std::string& on) {
    std::string s = upper(on);
    if (const auto p = s.find('('); p != std::string::npos) {
        const auto q = s.find(')', p);
        s = s.substr(p + 1, q == std::string::npos ? std::string::npos : q - p - 1);
    }
    std::string out;
    for (const char c : s) {
        if (c == ',' || c == '+' || c == ' ') { if (!out.empty()) break; continue; }
        if (c == '"' || c == '[' || c == ']' || c == '\'') continue;
        out += c;
    }
    return out;
}
bool classes_agree(const std::string& a, const std::string& b) {
    if (a == b || a == "any" || b == "any") return true;
    // A SQLite BOOLEAN is numeric affinity: N(1) or L both carry it.
    return (a == "logical" && b == "number") || (a == "number" && b == "logical");
}
std::string class_text(const MetaField& f) { return field_type(f) + " (" + type_class(f.type) + ")"; }

SchemaDiff diff_core(const MetadataModel& a, const MetadataModel& b,
                     const std::string& family_a, const std::string& family_b, bool copy) {
    SchemaDiff d;
    if (!a.ok()) { d.error = a.error; return d; }
    if (!b.ok()) { d.error = b.error; return d; }
    std::vector<std::pair<std::size_t, std::size_t>> pairs;   // npos = absent on that side
    constexpr auto npos = static_cast<std::size_t>(-1);
    if (!family_a.empty() || !family_b.empty()) {
        const auto ia = find_family(a, family_a.empty() ? family_b : family_a);
        const auto ib = find_family(b, family_b.empty() ? family_a : family_b);
        if (ia == npos) { d.error = "no family '" + (family_a.empty() ? family_b : family_a) + "' in " + a.folder.string(); return d; }
        if (ib == npos) { d.error = "no family '" + (family_b.empty() ? family_a : family_b) + "' in " + b.folder.string(); return d; }
        pairs.emplace_back(ia, ib);
    } else {
        std::map<std::string, std::size_t> kb;
        for (std::size_t i = 0; i < b.families.size(); ++i) kb[lower(family_key(b.families[i]))] = i;
        std::set<std::size_t> seen;
        for (std::size_t i = 0; i < a.families.size(); ++i) {
            const auto it = kb.find(lower(family_key(a.families[i])));
            if (it == kb.end()) { pairs.emplace_back(i, npos); continue; }
            pairs.emplace_back(i, it->second);
            seen.insert(it->second);
        }
        for (std::size_t i = 0; i < b.families.size(); ++i) if (!seen.count(i)) pairs.emplace_back(npos, i);
    }
    auto add = [&](std::string change, std::string object, const std::string& fam, const std::string& table,
                   std::string name, std::string before, std::string after) {
        d.changes.push_back({std::move(change), std::move(object), fam, table, std::move(name), std::move(before), std::move(after)});
    };
    for (const auto& [ia, ib] : pairs) {
        if (ia == npos) { add("added", "family", family_key(b.families[ib]), "", "", "", std::to_string(b.families[ib].tables.size()) + " tables"); continue; }
        if (ib == npos) { add("removed", "family", family_key(a.families[ia]), "", "", std::to_string(a.families[ia].tables.size()) + " tables", ""); continue; }
        ++d.families_compared;
        const auto& fa = a.families[ia];
        const auto& fb = b.families[ib];
        const auto fam = family_key(fa) == family_key(fb) ? family_key(fa) : family_key(fa) + " -> " + family_key(fb);
        std::map<std::string, const MetaTable*> ta, tb;
        for (const auto i : fa.tables) ta[upper(a.tables[i].name)] = &a.tables[i];
        for (const auto i : fb.tables) {
            const auto k = upper(b.tables[i].name);
            tb[copy ? copy_key(ta, k) : k] = &b.tables[i];
        }
        // A copy: each table's key fields (its primary key on either side and
        // the columns of every relation declared in either family), so the
        // tags x64 adds on them become one note, not a change per tag.
        std::map<std::string, std::set<std::string>> keys;
        if (copy) {
            const auto take = [&](const MetadataModel& m, const MetaFamily& f, bool map_names) {
                for (const auto i : f.tables) {
                    const auto& t = m.tables[i];
                    const auto own = map_names ? copy_key(ta, upper(t.name)) : upper(t.name);
                    for (const auto& c : split_key_fields(t.primary_key)) keys[own].insert(c);
                    for (const auto& r : t.declared) {
                        const auto child = map_names ? copy_key(ta, upper(r.child)) : upper(r.child);
                        const auto parent = map_names ? copy_key(ta, upper(r.parent)) : upper(r.parent);
                        for (const auto& [cc, pc] : r.on) { keys[child].insert(upper(cc)); keys[parent].insert(upper(pc)); }
                    }
                }
            };
            take(a, fa, false);
            take(b, fb, true);
        }
        std::set<std::string> names;
        for (const auto& [k, v] : ta) names.insert(k);
        for (const auto& [k, v] : tb) names.insert(k);
        for (const auto& n : names) {
            const auto xa = ta.find(n);
            const auto xb = tb.find(n);
            if (xb == tb.end()) { add("removed", "table", fam, xa->second->name, "", std::to_string(xa->second->fields.size()) + " fields", ""); continue; }
            if (xa == ta.end()) { add("added", "table", fam, xb->second->name, "", "", std::to_string(xb->second->fields.size()) + " fields"); continue; }
            ++d.tables_compared;
            const MetaTable& A = *xa->second;
            const MetaTable& B = *xb->second;
            const auto& tn = A.name;
            // Fields, in A's order then B's new ones.
            std::map<std::string, const MetaField*> fa2, fb2;
            for (const auto& f : A.fields) fa2[upper(f.name)] = &f;
            for (const auto& f : B.fields) fb2[upper(f.name)] = &f;
            for (const auto& f : A.fields) {
                const auto it = fb2.find(upper(f.name));
                if (it == fb2.end()) { add("removed", "field", fam, tn, f.name, field_type(f), ""); continue; }
                const MetaField& g = *it->second;
                if (copy) {
                    if (!classes_agree(type_class(f.type), type_class(g.type)))
                        add("changed", "field", fam, tn, f.name, class_text(f), class_text(g));
                } else if (upper(field_type(f)) != upper(field_type(g))) add("changed", "field", fam, tn, f.name, field_type(f), field_type(g));
                if (display_text(f) != display_text(g)) add("changed", "display", fam, tn, f.name, display_text(f), display_text(g));
                if (rule_text(f) != rule_text(g)) add("changed", "rule", fam, tn, f.name, rule_text(f), rule_text(g));
            }
            for (const auto& g : B.fields)
                if (!fa2.count(upper(g.name))) add("added", "field", fam, tn, g.name, "", field_type(g));
            // Index tags by name (a copy: by key field, since the two engines name them apart).
            if (copy) {
                std::map<std::string, const MetaTag*> ka, kb;
                for (const auto& g : A.tags) ka.emplace(key_field(g.on), &g);
                for (const auto& g : B.tags) kb.emplace(key_field(g.on), &g);
                for (const auto& [k, g] : ka) {
                    const auto it = kb.find(k);
                    if (it == kb.end()) add("removed", "tag", fam, tn, g->name, tag_text(*g), "");
                    // House rule (AIF-184): UNIQUE may live in the rule tables
                    // (SYSRULE/SYSRULEBIND) rather than on the tag; that carries it.
                    else if (g->unique == "T" && it->second->unique != "T" &&
                             std::none_of(B.fields.begin(), B.fields.end(), [&](const MetaField& f) {
                                 return upper(f.name) == k && f.rule_unique == "T"; }))
                        add("changed", "tag", fam, tn, g->name, tag_text(*g), tag_text(*it->second) + " (not unique)");
                }
                std::string on_keys;
                const auto& key_set = keys[n];
                for (const auto& [k, g] : kb) {
                    if (ka.count(k)) continue;
                    if (key_set.count(upper(k))) on_keys += (on_keys.empty() ? "" : ", ") + g->name + " (" + k + ")";
                    else add("added", "tag", fam, tn, g->name, "", tag_text(*g));
                }
                if (!on_keys.empty())
                    d.notes.push_back({"note", "tag", fam, tn, "", "", "x64 indexes key fields: " + on_keys});
            }
            std::map<std::string, const MetaTag*> ga, gb;
            if (!copy) for (const auto& g : A.tags) ga[upper(g.name)] = &g;
            if (!copy) for (const auto& g : B.tags) gb[upper(g.name)] = &g;
            for (const auto& [k, g] : ga) {
                const auto it = gb.find(k);
                if (it == gb.end()) add("removed", "tag", fam, tn, g->name, tag_text(*g), "");
                else if (upper(tag_text(*g)) != upper(tag_text(*it->second))) add("changed", "tag", fam, tn, g->name, tag_text(*g), tag_text(*it->second));
            }
            for (const auto& [k, g] : gb) if (!ga.count(k)) add("added", "tag", fam, tn, g->name, "", tag_text(*g));
            // Relations by direction + other table.
            std::set<std::string> ra, rb;
            for (const auto& r : A.relations) ra.insert(r.direction + " " + upper(r.table));
            for (const auto& r : B.relations) rb.insert(r.direction + " " + (copy ? copy_key(ta, upper(r.table)) : upper(r.table)));
            for (const auto& r : ra) if (!rb.count(r)) add("removed", "relation", fam, tn, r, r, "");
            for (const auto& r : rb) if (!ra.count(r)) add("added", "relation", fam, tn, r, "", r);
            if (copy && !A.primary_key.empty() && B.primary_key.empty())
                add("removed", "primary key", fam, tn, "", A.primary_key, "");
            else if (copy ? upper(A.primary_key) != upper(B.primary_key) : A.primary_key != B.primary_key)
                add("changed", "table", fam, tn, "primary key", A.primary_key, B.primary_key);
            if (!copy && !A.flavor.empty() && !B.flavor.empty() && A.flavor != B.flavor && family_key(fa) == family_key(fb))
                add("changed", "table", fam, tn, "flavor", A.flavor, B.flavor);
            // A SQLite view has no stored rows; its x64 copy is a materialized snapshot.
            if (A.rows != B.rows && !(copy && is_view(A))) add("changed", "rows", fam, tn, "", A.rows, B.rows);
        }
    }
    return d;
}
}  // namespace

SchemaDiff diff_metadata(const MetadataModel& a, const MetadataModel& b,
                         const std::string& family_a, const std::string& family_b) {
    return diff_core(a, b, family_a, family_b, false);
}

std::string type_class(const std::string& type) {
    const auto t = upper(trim_copy(type));
    if (t.empty()) return "any";
    if (t.size() == 1) {
        switch (t[0]) {
            case 'C': case 'V': case 'M': return "text";
            case 'N': case 'F': case 'I': case 'B': case 'Y': return "number";
            case 'D': case 'T': return "date";
            case 'L': return "logical";
            default: return "binary";   // G, P, W, Q, 0 and anything else one letter
        }
    }
    auto has = [&](const char* w) { return t.find(w) != std::string::npos; };
    if (has("DATE") || has("TIME")) return "date";
    if (has("INT")) return "number";
    if (has("CHAR") || has("CLOB") || has("TEXT")) return "text";
    if (has("BLOB")) return "binary";
    if (has("BOOL")) return "logical";
    return "number";   // REAL, FLOA, DOUB and NUMERIC affinity (DECIMAL, NUMERIC(10,2), ...)
}

std::size_t copy_partner(const MetadataModel& m, std::size_t family) {
    constexpr auto npos = static_cast<std::size_t>(-1);
    if (family >= m.families.size()) return npos;
    const auto& f = m.families[family];
    if (!f.copy_of.empty()) return find_family(m, f.copy_of);
    const auto key = lower(family_key(f));
    for (std::size_t i = 0; i < m.families.size(); ++i)
        if (lower(m.families[i].copy_of) == key) return i;
    return npos;
}

SchemaDiff diff_copy(const MetadataModel& m, const std::string& family) {
    SchemaDiff d;
    if (!m.ok()) { d.error = m.error; return d; }
    const auto i = find_family(m, family);
    constexpr auto npos = static_cast<std::size_t>(-1);
    if (i == npos) { d.error = "no family '" + family + "' in " + m.folder.string(); return d; }
    const auto j = copy_partner(m, i);
    if (j == npos) {
        d.error = "family '" + family_key(m.families[i]) + "' is not an x64 copy and has none (copy_of in test_schemas.yaml)";
        return d;
    }
    const bool is_copy = !m.families[i].copy_of.empty();
    const auto& orig = m.families[is_copy ? j : i];
    const auto& cp = m.families[is_copy ? i : j];
    return diff_core(m, m, family_key(orig), family_key(cp), true);
}

std::vector<SchemaAnomaly> metadata_anomalies(const MetadataModel& m, const std::string& family) {
    std::vector<SchemaAnomaly> out;
    constexpr auto npos = static_cast<std::size_t>(-1);
    const auto only = family.empty() ? npos : find_family(m, family);
    if (!family.empty() && only == npos) return out;
    for (std::size_t fi = 0; fi < m.families.size(); ++fi) {
        if (only != npos && fi != only) continue;
        const auto& f = m.families[fi];
        const auto fam = family_key(f);
        // dbf/x64, dbf/x32, dbf/vfp: the folder names the flavor.
        std::string folder_flavor;
        const auto leaf = lower(std::filesystem::path(f.dbf_dir).filename().string());
        if (leaf == "x64" || leaf == "x32" || leaf == "vfp") folder_flavor = leaf;
        std::map<std::string, const MetaTable*> by;
        for (const auto i : f.tables) by[upper(m.tables[i].name)] = &m.tables[i];
        for (const auto i : f.tables) {
            const auto& t = m.tables[i];
            auto add = [&](const char* rule, std::string detail) { out.push_back({rule, fam, t.name, std::move(detail)}); };
            if (t.fields.empty()) add("NO_FIELDS", "the harvest found no fields");
            else if (t.fields.size() == 1) add("ONE_FIELD", "only " + t.fields[0].name);
            if (!is_view(t)) {
                if (t.primary_key.empty()) add("NO_PRIMARY_KEY", "no field is marked primary");
                // A declared primary key is an index in SQL engines (SQLite's rowid key has no index_list row).
                if (t.tags.empty() && t.primary_key.empty()) add("NO_INDEX", "no index tag and no primary key");
            }
            if (!folder_flavor.empty() && !t.flavor.empty() && lower(t.flavor) != folder_flavor)
                add("FLAVOR_MISMATCH", "flavor " + t.flavor + " in a " + f.dbf_dir + " folder");
            std::set<std::string> seen_rel;
            for (const auto& r : t.declared) {
                std::string pairs;
                for (const auto& [c, p] : r.on) pairs += (pairs.empty() ? "" : ",") + c + "=" + p;
                const auto label = r.child + " -> " + r.parent + (pairs.empty() ? "" : " on " + pairs);
                if (!seen_rel.insert(upper(label)).second) { add("DUPLICATE_RELATION", label); continue; }
                if (!r.missing.empty()) {
                    std::string miss;
                    for (const auto& n : r.missing) miss += (miss.empty() ? "" : ", ") + n;
                    add("RELATION_TO_MISSING_TABLE", label + ": not in the family: " + miss);
                    continue;
                }
                const auto ct = by.find(upper(r.child));
                const auto pt = by.find(upper(r.parent));
                for (const auto& [c, p] : r.on) {
                    auto has = [](const MetaTable* tb, const std::string& col) {
                        for (const auto& x : tb->fields) if (upper(x.name) == upper(col)) return true;
                        return false;
                    };
                    if (ct != by.end() && !c.empty() && !has(ct->second, c)) add("RELATION_FIELD_MISSING", label + ": no field " + r.child + "." + c);
                    else if (pt != by.end() && !p.empty() && !has(pt->second, p)) add("RELATION_FIELD_MISSING", label + ": no field " + r.parent + "." + p);
                    else if (ct != by.end() && !c.empty()) {
                        bool indexed = false;
                        // A one-column primary key on the child field counts as its index.
                        if (upper(ct->second->primary_key) == upper(c)) indexed = true;
                        for (const auto& g : ct->second->tags) {
                            // The first column of the tag's key (CDX expressions: A+B, UPPER(A)).
                            std::string on = upper(g.on), tok;
                            for (char ch : on) {
                                if (std::isalnum(static_cast<unsigned char>(ch)) || ch == '_') tok += ch;
                                else if (!tok.empty() && ch == '(') tok.clear();
                                else if (!tok.empty()) break;
                            }
                            if (tok == upper(c)) { indexed = true; break; }
                        }
                        if (!indexed) add("RELATION_FIELD_NO_INDEX", label + ": no index on " + r.child + "." + c);
                    }
                }
            }
        }
    }
    return out;
}

std::string anomaly_rule_text(const std::string& rule) {
    static const std::map<std::string, std::string> text{
        {"NO_FIELDS", "the harvest found no fields (SchemaSpy)"},
        {"ONE_FIELD", "a table with only one field (SchemaSpy)"},
        {"NO_PRIMARY_KEY", "no field is marked primary key"},
        {"NO_INDEX", "a table with no index tag (SchemaSpy)"},
        {"FLAVOR_MISMATCH", "the table's flavor differs from its dbf/<flavor> folder"},
        {"DUPLICATE_RELATION", "the same relation is declared twice (tbls duplicateRelations)"},
        {"RELATION_TO_MISSING_TABLE", "a relation names a table the family does not hold"},
        {"RELATION_FIELD_MISSING", "a relation names a field the table does not have"},
        {"RELATION_FIELD_NO_INDEX", "a relation's child field has no index (tbls requireForeignKeyIndex)"},
    };
    const auto it = text.find(rule);
    return it == text.end() ? rule : it->second;
}

}
