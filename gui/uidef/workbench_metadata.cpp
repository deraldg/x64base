// @dottalk.file v1
// subsystem: gui
// layer: service
// owns: Workbench Metadata page model (metadata viewer M3, DQ-0093)
// project: project.x64base.gui
// lane: AIF-201
// owner: member.derald
// status: candidate
#include "workbench_metadata.hpp"
#include "datadict/ddict_catalog_view.hpp"
#include "datadict/ddict_read_helpers.hpp"
#include <algorithm>
#include <map>
#include <unordered_map>

namespace dottalk::workbench {
namespace fs = std::filesystem;
using dottalk::datadict::DDictRow;
using dottalk::datadict::value_of;

namespace {

bool has_dictionary(const fs::path& dir) {
    std::error_code ec;
    for (const char* stem : {"DATA_DICTIONARY_OBJECTS", "data_dictionary_objects", "DDOBJECT", "ddobject"})
        for (const char* ext : {".dbf", ".DBF"})
            if (fs::is_regular_file(dir / (std::string(stem) + ext), ec)) return true;
    return false;
}

std::string lower(std::string s) { return dottalk::datadict::lower_copy(std::move(s)); }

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
    const auto view = dottalk::datadict::read_catalog_view(folder);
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
                     a(id, "lives"), a(id, "licence"), {}, {}};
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
        t.primary_key = a(id, "primary_key"); t.where = a(id, "where");
        t.evidence = evidence[id];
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
    if (!loose.empty()) m.families.push_back({"", "(no family)", "", "", "", "", loose, {}});

    for (const auto& r : edges) {
        const auto type = value_of(r, "EDGETYPE");
        const auto from = value_of(r, "FROMOBJ"), to = value_of(r, "TOOBJ");
        const auto ft = tab_ix.find(from);
        if (type == "HAS_FIELD" && ft != tab_ix.end()) {
            m.tables[ft->second].fields.push_back({a(to, "ordinal"), obj.count(to) ? value_of(*obj[to], "NAME") : to,
                                                  a(to, "type"), a(to, "width"), a(to, "decimals")});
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

std::vector<std::size_t> metadata_family_matches(const MetadataModel& m, const std::string& text) {
    const auto needle = lower(dottalk::datadict::trim_copy(text));
    std::vector<std::size_t> out;
    for (std::size_t i = 0; i < m.families.size(); ++i) {
        const auto& f = m.families[i];
        bool hit = contains(f.name, needle);
        for (std::size_t k = 0; !hit && k < f.tables.size(); ++k) hit = contains(m.tables[f.tables[k]].name, needle);
        if (hit) out.push_back(i);
    }
    return out;
}

std::vector<std::size_t> metadata_table_matches(const MetadataModel& m, std::size_t family, const std::string& text) {
    std::vector<std::size_t> out;
    if (family >= m.families.size()) return out;
    const auto needle = lower(dottalk::datadict::trim_copy(text));
    const auto& f = m.families[family];
    const bool whole = contains(f.name, needle);
    for (const auto ti : f.tables)
        if (whole || contains(m.tables[ti].name, needle)) out.push_back(ti);
    return out;
}

}
