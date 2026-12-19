// @dottalk.file v1
// subsystem: gui
// layer: test
// owns: Workbench Metadata page model proof (metadata viewer M3, DQ-0093)
// project: project.x64base.gui
// lane: AIF-201
// owner: member.derald
// status: candidate
#include "workbench_metadata.hpp"
#include "xbase.hpp"
#include "xbase/dbf_create.hpp"
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <ctime>
namespace fs = std::filesystem;
using namespace dottalk::workbench;
using xbase::dbf_create::FieldSpec;

namespace {
void require(bool ok, const std::string& reason) { if (!ok) throw std::runtime_error(reason); }

std::string bytes(const fs::path& p) {
    std::ifstream in(p, std::ios::binary); return {std::istreambuf_iterator<char>(in), {}};
}

// One x64 long-name dictionary table, as the harvest snapshot writes it.
void table(const fs::path& dir, const std::string& name, const std::vector<std::pair<std::string, int>>& cols,
           const std::vector<std::vector<std::string>>& rows) {
    std::vector<FieldSpec> fields;
    for (std::size_t i = 0; i < cols.size(); ++i)
        fields.push_back({cols[i].first, 'C', static_cast<std::uint32_t>(cols[i].second), 0,
                          "F" + std::to_string(i + 1)});
    std::string err;
    const auto path = (dir / (name + ".dbf")).string();
    require(xbase::dbf_create::create_dbf(path, fields, xbase::dbf_create::Flavor::X64, err), name + ": " + err);
    xbase::DbArea a; a.open(path);
    for (const auto& r : rows) {
        require(a.appendBlank(), name + " append");
        for (std::size_t i = 0; i < r.size(); ++i) require(a.set(static_cast<int>(i + 1), r[i]), name + " set");
        require(a.writeCurrent(), name + " write");
    }
}

void build_snapshot(const fs::path& dir) {
    fs::create_directories(dir);
    table(dir, "DATA_DICTIONARY_OBJECTS",
          {{"CATALOG_OBJECT_ID", 24}, {"CATALOG_OBJECT_TYPE", 20}, {"CATALOG_OBJECT_NAME", 40},
           {"CATALOG_OWNER_NAME", 40}, {"CATALOG_STATUS_CODE", 12}, {"CATALOG_PROFILE_CODE", 12},
           {"SOURCE_ARTIFACT_ID", 24}},
          {{"FAM_A", "SCHEMA_FAMILY", "schema.alpha", "schema", "HARVESTED", "HARVEST", "RUN1"},
           {"FAM_B", "SCHEMA_FAMILY", "catalog.beta", "catalog", "HARVESTED", "HARVEST", "RUN1"},
           {"TAB_A1", "CATALOG_TABLE", "STUDENTS", "schema.alpha", "HARVESTED", "ENGINE", "RUN1"},
           {"TAB_A2", "CATALOG_TABLE", "ENROLL", "schema.alpha", "HARVESTED", "ENGINE", "RUN1"},
           {"TAB_B1", "CATALOG_TABLE", "STUDENTS", "catalog.beta", "HARVESTED", "HEADER", "RUN1"},
           {"FLD_A1_2", "CATALOG_FIELD", "NAME", "STUDENTS", "HARVESTED", "ENGINE", "RUN1"},
           {"FLD_A1_1", "CATALOG_FIELD", "SID", "STUDENTS", "HARVESTED", "ENGINE", "RUN1"},
           {"FLD_B1_1", "CATALOG_FIELD", "ID", "STUDENTS", "HARVESTED", "HEADER", "RUN1"},
           {"TAG_A1", "CATALOG_TAG", "SID", "STUDENTS", "HARVESTED", "ENGINE", "RUN1"}});
    table(dir, "DATA_DICTIONARY_OBJECT_ATTRIBUTES",
          {{"CATALOG_ATTRIBUTE_ID", 24}, {"CATALOG_OBJECT_ID", 24}, {"CATALOG_ATTRIBUTE_NAME", 30},
           {"CATALOG_ATTRIBUTE_VALUE", 60}, {"EVIDENCE_RECORD_ID", 24}, {"CATALOG_ATTRIBUTE_DETAIL", 40}},
          {{"AT1", "FAM_A", "category", "testing", "EV1"},
           {"AT2", "TAB_A1", "rows", "12", "EV1"},
           {"AT3", "FLD_A1_1", "ordinal", "1", "EV1"}, {"AT4", "FLD_A1_1", "type", "N", "EV1"},
           {"AT5", "FLD_A1_1", "width", "6", "EV1"}, {"AT6", "FLD_A1_1", "decimals", "0", "EV1"},
           {"AT7", "FLD_A1_2", "ordinal", "2", "EV1"}, {"AT8", "FLD_A1_2", "type", "C", "EV1"},
           {"AT9", "FLD_A1_2", "width", "30", "EV1"},
           {"AT10", "TAG_A1", "on", "SID", "EV1"}, {"AT11", "TAG_A1", "unique", "T", "EV1"},
           {"AT12", "TAG_A1", "container", "STUDENTS.cdx", "EV1"}, {"AT13", "TAG_A1", "format", "CDX", "EV1"},
           // M3b: stored display on NAME, a bound rule on SID.
           {"AT14", "FLD_A1_2", "display_caption", "Student name", "EV1"},
           {"AT15", "FLD_A1_2", "display_help", "Last, first", "EV1"},
           {"AT16", "FLD_A1_2", "display_prov", R"({"caption":"stored","help":"domain:NAMES"})", "EV1"},
           {"AT17", "FLD_A1_1", "rule", "POSITIVE_ID", "EV1"}, {"AT18", "FLD_A1_1", "rule_unique", "F", "EV1"},
           {"AT19", "FLD_A1_1", "rule_definition", R"({"defined_in":"schemas","min":"1","required":true})", "EV1"},
           {"AT20", "FLD_A1_1", "rule_overrides", R"({"max":"999"})", "EV1"},
           {"AT21", "TAB_A1", "rules_source", "schemas (SYSRULE/SYSRULEBIND)", "EV1"},
           // M3b house catalogs: a catalog family's register groups and a table's register line.
           {"AT22", "FAM_B", "measured_from", R"({"register_groups": ["metadata", "sys"]})", "EV1"},
           {"AT23", "TAB_B1", "lane", "metacollect", "EV1"},
           {"AT24", "TAB_B1", "seed", "scripts/SEED_v1.dts", "EV1"},
           {"AT25", "TAB_B1", "about", "engine command metadata", "EV1"}});
    table(dir, "DATA_DICTIONARY_RELATION_EDGES",
          {{"RELATION_EDGE_ID", 24}, {"RELATION_FROM_OBJECT_ID", 24}, {"RELATION_TO_OBJECT_ID", 24},
           {"RELATION_EDGE_TYPE", 20}, {"EVIDENCE_RECORD_ID", 24}},
          {{"E1", "FAM_A", "TAB_A1", "HAS_TABLE", "EV1"}, {"E2", "FAM_A", "TAB_A2", "HAS_TABLE", "EV1"},
           {"E3", "FAM_B", "TAB_B1", "HAS_TABLE", "EV1"},
           {"E4", "TAB_A1", "FLD_A1_2", "HAS_FIELD", "EV1"}, {"E5", "TAB_A1", "FLD_A1_1", "HAS_FIELD", "EV1"},
           {"E6", "TAB_B1", "FLD_B1_1", "HAS_FIELD", "EV1"}, {"E7", "TAB_A1", "TAG_A1", "HAS_INDEX_TAG", "EV1"},
           {"E8", "TAB_A2", "TAB_A1", "REFERENCES", "EV1"}});
    table(dir, "DATA_DICTIONARY_EVIDENCE_RECORDS",
          {{"EVIDENCE_RECORD_ID", 24}, {"CATALOG_OBJECT_ID", 24}, {"SOURCE_ARTIFACT_ID", 24},
           {"EVIDENCE_KIND_CODE", 20}, {"EVIDENCE_CONFIDENCE_CODE", 20}, {"EVIDENCE_DETAIL_TEXT", 60}},
          {{"EV1", "FAM_A", "RUN1", "SCHEMA_HARVEST", "ENGINE", ""}});
}

const MetaTable& by(const MetadataModel& m, const std::string& family, const std::string& name) {
    for (const auto& t : m.tables) if (t.family == family && t.name == name) return t;
    throw std::runtime_error("no table " + family + "/" + name);
}
} // namespace

int main(int argc, char** argv) {
    // --keep leaves the fixture DATA root for the Workbench GUI smoke
    // (verify_workbench.py runs --metadata-smoke over it) and prints it.
    const bool keep = argc > 1 && std::string(argv[1]) == "--keep";
    try {
        const auto root = fs::temp_directory_path() / ("wb_metadata_" + std::to_string(::time(nullptr)));
        const auto data = root / "data";
        build_snapshot(data / "datadict" / "harvest" / "2026-12-18");
        build_snapshot(data / "datadict" / "harvest" / "2026-12-17");
        fs::create_directories(data / "datadict" / "harvest" / "2026-12-19-empty");
        fs::create_directories(data / "dbf");          // a DATA root the Workbench recognises
        fs::create_directories(data / "workspaces");

        const auto sources = metadata_sources(data);
        require(sources.size() == 2, "two snapshots listed, the empty folder and the missing live dictionary are not");
        require(sources[0].folder.filename() == "2026-12-18" && sources[0].snapshot, "newest snapshot first");

        std::vector<std::pair<fs::path, std::string>> before;
        for (const auto& e : fs::recursive_directory_iterator(data))
            if (e.is_regular_file()) before.emplace_back(e.path(), bytes(e.path()));

        const auto m = inspect_metadata(sources[0].folder);
        require(m.ok(), m.error);
        require(m.families.size() == 2, "two families");
        require(m.families[0].name == "schema.alpha" && m.families[0].category == "testing", "family name and category: got " + m.families[0].name + " / " + m.families[0].category + " attrs=" + std::to_string(m.attributes));
        require(m.families[0].tables.size() == 2 && m.families[1].tables.size() == 1, "tables follow HAS_TABLE edges");

        const auto& a1 = by(m, "schema.alpha", "STUDENTS");
        const auto& b1 = by(m, "catalog.beta", "STUDENTS");
        require(a1.fields.size() == 2 && b1.fields.size() == 1, "same-named tables in two families stay apart");
        require(a1.fields[0].name == "SID" && a1.fields[0].type == "N" && a1.fields[0].width == "6",
                "fields in ordinal order with type and width");
        require(a1.rows == "12" && a1.profile == "ENGINE", "table attributes and profile");
        require(a1.fields[1].has_display() && a1.fields[1].caption == "Student name" &&
                    a1.fields[1].help == "Last, first" && a1.fields[1].display_source == "domain:NAMES, stored",
                "stored display: got " + a1.fields[1].caption + " / " + a1.fields[1].display_source);
        require(!a1.fields[0].has_display() && !a1.fields[1].has_rule(), "nothing stored = nothing shown");
        require(a1.fields[0].rule == "POSITIVE_ID" && a1.fields[0].rule_defined_in == "schemas" &&
                    a1.fields[0].rule_constraint == "required; at least 1; overridden: at most 999",
                "bound rule: got " + a1.fields[0].rule_constraint + " / " + a1.fields[0].rule_defined_in);
        require(a1.rules_source == "schemas (SYSRULE/SYSRULEBIND)", "rules source");
        require(a1.tags.size() == 1 && a1.tags[0].on == "SID" && a1.tags[0].unique == "T" && a1.tags[0].format == "CDX",
                "index tag");
        require(a1.relations.size() == 1 && a1.relations[0].table == "ENROLL" &&
                a1.relations[0].direction.find("referenced by") == 0, "parent side of REFERENCES");
        const auto& a2 = by(m, "schema.alpha", "ENROLL");
        require(a2.relations.size() == 1 && a2.relations[0].table == "STUDENTS", "child side of REFERENCES");
        require(m.families[0].evidence.size() == 1 && m.families[0].evidence[0].source == "RUN1" && a1.run == "RUN1",
                "family evidence and the table's harvest run");

        require(metadata_family_matches(m, "").size() == 2, "empty search keeps every family");
        require(metadata_family_matches(m, "enr").size() == 1, "search by table name keeps its family");
        require(metadata_table_matches(m, 0, "enr").size() == 1, "and only the matching table");
        require(metadata_table_matches(m, 0, "ALPHA").size() == 2, "a family-name match keeps all its tables");
        // M3b: Show = schemas / house catalogs.
        require(m.families[0].kind == "schema" && m.families[1].kind == "catalog", "family kind from the harvest");
        const auto cats = metadata_family_matches(m, "", "catalog");
        const auto schs = metadata_family_matches(m, "", "schema");
        require(cats.size() == 1 && cats[0] == 1 && schs.size() == 1 && schs[0] == 0, "show filter by kind");
        require(metadata_family_matches(m, "enr", "catalog").empty(), "search and show filter combine");
        require(m.families[1].register_groups == "metadata,sys", "register groups: got " + m.families[1].register_groups);
        require(b1.lane == "metacollect" && b1.seed == "scripts/SEED_v1.dts" && b1.about == "engine command metadata" &&
                    b1.schema_doc.empty() && a1.lane.empty(),
                "register line on a catalog table only");

        // M4 (DQ-0094): the same model diffs to nothing; the two dated copies too.
        {
            const auto same = dottalk::datadict::diff_metadata(m, m);
            require(same.ok() && same.changes.empty() && same.families_compared == 2, "a snapshot diffs to nothing against itself");
            const auto older = inspect_metadata(sources[1].folder);
            const auto d = dottalk::datadict::diff_metadata(older, m);
            require(d.ok() && d.changes.empty() && d.tables_compared == 3, "two identical dated snapshots: no changes");
            const auto x = dottalk::datadict::diff_metadata(m, m, "schema.alpha", "catalog.beta");
            require(x.ok() && x.tables_compared == 1, "DIFF FAMILY matches STUDENTS across two families");
            bool removed_enroll = false;
            for (const auto& c : x.changes) removed_enroll |= c.change == "removed" && c.object == "table" && c.table == "ENROLL";
            require(removed_enroll, "ENROLL is only in schema.alpha");
            const auto an = dottalk::datadict::metadata_anomalies(m);
            bool enroll_no_fields = false;
            for (const auto& a : an) enroll_no_fields |= a.rule == "NO_FIELDS" && a.table == "ENROLL";
            require(enroll_no_fields, "ENROLL has no fields: an anomaly");
            require(dottalk::datadict::metadata_anomalies(m, "schema.nope").empty(), "unknown family: nothing");
        }
        // M4c: type classes across engines, and a family with no copy is refused.
        {
            using dottalk::datadict::type_class;
            require(type_class("INTEGER") == "number" && type_class("N") == "number" && type_class("NUMERIC(10,2)") == "number" &&
                    type_class("REAL") == "number", "number class: INTEGER, N, NUMERIC(10,2), REAL");
            require(type_class("NVARCHAR(40)") == "text" && type_class("TEXT") == "text" && type_class("C") == "text" &&
                    type_class("M") == "text", "text class: NVARCHAR, TEXT, C, M");
            require(type_class("DATETIME") == "date" && type_class("D") == "date" && type_class("T") == "date", "date class");
            require(type_class("") == "any" && type_class("BLOB") == "binary" && type_class("G") == "binary" &&
                    type_class("BOOLEAN") == "logical" && type_class("L") == "logical", "any, binary, logical classes");
            const auto none = dottalk::datadict::diff_copy(m, "schema.alpha");
            require(!none.ok() && none.error.find("is not an x64 copy and has none") != std::string::npos,
                    "a family that is not a copy and has none is refused");
            require(dottalk::datadict::copy_partner(m, 0) == static_cast<std::size_t>(-1), "no copy_of: no partner");
        }

        const auto none = inspect_metadata(data / "datadict" / "harvest" / "2026-12-19-empty");
        require(!none.ok() && none.error.find("No Data Dictionary tables") == 0, "refuses a folder with no dictionary");

        for (const auto& [p, b] : before) require(bytes(p) == b, "read-only: " + p.string() + " changed");
        std::size_t files = 0;
        for (const auto& e : fs::recursive_directory_iterator(data)) files += e.is_regular_file();
        require(files == before.size(), "read-only: no file created");

        if (keep) std::cout << "metadata_root=" << data.string() << "\n"; else fs::remove_all(root);
        std::cout << "PASS workbench metadata model: 2 snapshots listed newest first; families, tables, fields, "
                     "tags and relations follow the graph edges; same-named tables stay apart; search; "
                     "show by kind and register lines; diff and anomalies; type classes and copy refusal; refusal; read-only (" << before.size() << " files unchanged)\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "FAIL workbench metadata model: " << e.what() << "\n";
        return 1;
    }
}
