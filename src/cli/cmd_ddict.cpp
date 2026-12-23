// @dottalk.file v1
// subsystem: cli
// layer: command
// owns: 
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

// @dottalk.usage v1
// owner: DOT|DDICT
// command: DDICT
// category: data-dictionary
// status: supported
// noargs: report
// effect: report
// mutates: none
// read-mode: READ_ONLY
// profiles: ENGINE, PROFESSIONAL
// usage-access: DDICT USAGE
// summary:
//   Read-only Data Dictionary inspection command for active catalog metadata.
//
// usage:
//   DDICT
//   DDICT HELP
//   DDICT STATUS
//   DDICT TABLES
//   DDICT FIELDS <table-or-alias>
//   DDICT TAGS <table-or-alias>
//   DDICT REL <object> [IN|OUT|BOTH]
//   DDICT EVIDENCE <object>
//   DDICT OBJECTS [TYPE <type>] [PROFILE <profile>] [FAMILY LEGACY|X64]
//   DDICT FROM <folder> <any of the above>
//   DDICT DIFF <folderA> <folderB> [FAMILY <id>] [AS JSON]
//   DDICT [FROM <folder>] DIFF FAMILY <a> <b> [AS JSON]
//   DDICT [FROM <folder>] DIFF COPY <family> [AS JSON]
//   DDICT [FROM <folder>] ANOMALIES [FAMILY <id>] [AS JSON]
//
// notes:
//   FROM <folder> reads that folder instead of the active catalog (a dated
//     harvest snapshot, datadict/harvest/<date>); relative to the DATA root; its
//     CDX/LMDB lookups stay inside the folder (M2c, DQ-0104).
//   DIFF and ANOMALIES (M4, DQ-0094) read harvest snapshots through the model
//     the Workbench Metadata page uses; without FROM they take the newest
//     datadict/harvest/<date>. Changes: family/table/field/tag/relation added,
//     removed or changed; display and rule changes; rows (information).
//     Anomalies are review items (SchemaSpy anomalies, tbls lint ideas).
//   DIFF COPY (M4c) pairs a family with the one it is an x64 copy of (copy_of in
//     test_schemas.yaml): fields by type class (SQLite affinity), indexes by key
//     field, and what the copy did not carry (primary key, relation, index).
//   Bare DDICT reports STATUS, so the command behaves like a status-first inspector.
//   The long-name DATA_DICTIONARY_* tables are the official dictionary (owner
//     ruling 2026-12-22 PT, DQ-0097); every subcommand reads them. The DD* tables
//     are a read-only record of the older set, whose rows were moved across with
//     their IDs: OBJECTS FAMILY LEGACY lists them. A folder that has only DD*
//     tables is still read.
//   Alias bridge -- legacy DD* spellings preserved as compatibility names, resolved
//     for owner lookup:
//       DDOBJECT -> DATA_DICTIONARY_OBJECTS
//       DDATTR   -> DATA_DICTIONARY_OBJECT_ATTRIBUTES
//       DDEDGE   -> DATA_DICTIONARY_RELATION_EDGES
//       DDEVID   -> DATA_DICTIONARY_EVIDENCE_RECORDS
//       DDGATE   -> DATA_DICTIONARY_GATE_RECORDS
//       DDRUN    -> DATA_DICTIONARY_RUNS
//       DDBASE   -> DATA_DICTIONARY_BASELINES
//       DDSOURCE -> DATA_DICTIONARY_SOURCE_ARTIFACTS
//       DDREVIEW -> DATA_DICTIONARY_REVIEW_RECORDS
//       DDARTIF  -> DATA_DICTIONARY_RUN_ARTIFACTS
//       DDPROFILE -> DATA_DICTIONARY_PROFILES
//   Active roots: DBF dottalkpp/data/datadict; CDX dottalkpp/data/indexes/datadict;
//     LMDB dottalkpp/data/lmdb/datadict.
//   FIELDS keeps DDICT FIELDS DDOBJECT working while bridging DATA_DICTIONARY_OBJECTS.
//   TAGS distinguishes catalog tag rows from physical CDX/LMDB artifacts; if physical
//     tag artifacts exist but catalog tag rows are absent, it reports an honest
//     physical-artifact status instead of a plain NO_CATALOG_TAGS_FOUND.
//   Evidence lane: DD096Z-D2ZS reviewed source patch lane.
// risk:
//   mutates_table_data: no
//   mutates_dbf: no (no append/replace/delete/pack/zap/create/load)
//   rebuilds_index: no (no active CDX/LMDB rebuild)
//   mutates_help_meta_or_ddict_catalog: no
//   runtime_surface: read-only inspection
// related:
//   DDL
//   MANUAL
// @dottalk.end

/*
@dottalk.location v1
id: DOTSRC-DOTTALKPP-CLI-CMD-DDICT
home: src/cli
canonical-path: src/cli/cmd_ddict.cpp
project: dottalkpp
role: command-implementation
@dottalk.end
*/

#include "cli/cmd_ddict.hpp"
#include "cli/command_output.hpp"
#include "common/path_resolver.hpp"
#include "common/path_state.hpp"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <set>
#include <map>
#include <sstream>
#include <string>
#include <unordered_map>
#include <vector>

#include "datadict/ddict_read_helpers.hpp"
#include "datadict/ddict_catalog_paths.hpp"
#include "datadict/ddict_dbf_reader.hpp"
#include "datadict/ddict_catalog_view.hpp"
#include "datadict/ddict_object_resolver.hpp"
#include "datadict/ddict_catalog_resolver.hpp"
#include "datadict/ddict_callsite_bridge.hpp"
#include "datadict/ddict_schema_model.hpp"
#include <nlohmann/json.hpp>
namespace {

namespace fs = std::filesystem;
using namespace dottalk::datadict;
using dottalk::datadict::CatalogStats;
using dottalk::datadict::DDictRow;
using dottalk::datadict::FieldDef;
using dottalk::helpdata::MessageId;
using Row = dottalk::datadict::DDictRow;
 // DD-089E preview: helper namespace bridge

// DD-089E preview: local helper `lower_copy` moved to datadict helper module.

// DD-089E preview: local helper `trim_copy` moved to datadict helper module.

// DD-089E preview: local helper `upper_copy` moved to datadict helper module.

// DD-089E preview: local helper `value_of` moved to datadict helper module.

// DD-089E preview: local helper `exists_quiet` moved to datadict helper module.

// DD-089E preview: local helper `size_quiet` moved to datadict helper module.

// DD-089E preview: local helper `normalize_quiet` moved to datadict helper module.

// DD-089E preview: local helper `base_roots` moved to datadict helper module.

// DD-089E preview: local helper `catalog_candidates` moved to datadict helper module.

// DD-089E preview: local helper `find_catalog_dir` moved to datadict helper module.

// DD-089E preview: local helper `find_cdx_file` moved to datadict helper module.

// DD-089E preview: local helper `find_lmdb_dir` moved to datadict helper module.

// DD-089E preview: local helper `collect_stats` moved to datadict helper module.

// DD-089E preview: local helper `plausible_name` moved to datadict helper module.

// DD-089E preview: local helper `plausible_descriptor` moved to datadict helper module.

// DD-089E preview: local helper `descriptor_start` moved to datadict helper module.

// DD-089E preview: local helper `le16` moved to datadict helper module.

// DD-089E preview: local helper `le32` moved to datadict helper module.

// DD-089E preview: local helper `descriptor_name` moved to datadict helper module.

// DD-089E preview: local helper `read_binary` moved to datadict helper module.

// DD-089E preview: local helper `parse_fields` moved to datadict helper module.

// DD-089E preview: local helper `read_dbf_table` moved to datadict helper module.

// DD-089E preview: local helper `short_text` moved to datadict helper module.

std::vector<std::string> owner_lookup_candidates(const std::string& token) {
    std::vector<std::string> candidates;

    auto add_candidate = [&](const std::string& value) {
        std::string normalized = upper_copy(trim_copy(value));
        if (!normalized.empty() &&
            std::find(candidates.begin(), candidates.end(), normalized) == candidates.end()) {
            candidates.push_back(normalized);
        }
    };

    add_candidate(token);
    add_candidate(ddict_bridge_legacy_owner_token(token));
    add_candidate(ddict_bridge_x64_owner_token(token));

    return candidates;
}

bool owner_matches_any(const std::string& owner,
                       const std::vector<std::string>& candidates) {
    std::string normalized_owner = upper_copy(trim_copy(owner));
    return std::find(candidates.begin(), candidates.end(), normalized_owner) != candidates.end();
}

std::string joined_owner_candidates(const std::vector<std::string>& candidates) {
    std::ostringstream out;
    for (std::size_t i = 0; i < candidates.size(); ++i) {
        if (i != 0) {
            out << ",";
        }
        out << candidates[i];
    }
    return out.str();
}

CatalogView load_catalog(const fs::path& dir, CatalogScope scope = CatalogScope::Official) {
    auto view = read_catalog_view(dir, scope);
    for (const auto& diagnostic : view.diagnostics)
        cli::cmdout::print_note("DDICT", "CATALOG_REVIEW: " + diagnostic);
    std::size_t legacy = 0, extended = 0;
    for (const auto& row : view.rows("DDOBJECT"))
        (value_of(row, "_DD_FAMILY") == "X64" ? extended : legacy)++;
    cli::cmdout::print_info("DDICT", "Catalog objects: LEGACY=" + std::to_string(legacy) +
        " X64=" + std::to_string(extended) + " diagnostics=" + std::to_string(view.diagnostics.size()));
    return view;
}

void print_ddict_usage() {
    cli::cmdout::print_message(MessageId::DDictUsageText);
}

void print_pending(const std::string& sub) {
    std::cout
        << "DDICT " << sub
        << " is accepted by contract but runtime read implementation is pending.\n";
}

void print_status() {
    CatalogStats stats = collect_stats();
    const auto catalog = load_catalog(stats.dir);
    cli::cmdout::print_message(MessageId::DDictStatusTitle);
    cli::cmdout::print_message(MessageId::DDictActiveCatalogLine, {{"path", stats.dir.string()}});
    cli::cmdout::print_message(MessageId::DDictReadModeLine);
    cli::cmdout::print_message(
        MessageId::DDictDbfTablesLine,
        {{"present", std::to_string(stats.dbf_present)},
         {"expected", std::to_string(ddict_catalog_bindings().size())}});
    cli::cmdout::print_message(
        MessageId::DDictDtxSidecarsLine,
        {{"present", std::to_string(stats.dtx_present)},
         {"expected", std::to_string(ddict_catalog_bindings().size())}});
    cli::cmdout::print_message(
        MessageId::DDictDbfBytesLine,
        {{"bytes", std::to_string(stats.total_dbf_bytes)}});
    if (stats.dbf_present == static_cast<int>(ddict_catalog_bindings().size()) && catalog.diagnostics.empty()) {
        cli::cmdout::print_message(MessageId::DDictCatalogStatePresentLine);
    } else {
        cli::cmdout::print_message(MessageId::DDictCatalogStateReviewLine);
    }
}

void print_catalog_tables(const CatalogView& catalog) {
    for (const auto& table : catalog.physical_tables) {
        const char* state = table.state == TableReadState::Ready ? "READY" : table.state == TableReadState::Missing ? "MISSING" : "ERROR";
        cli::cmdout::print_info("DDICT", table.family + " " + table.physical_name + " " + state + " rows=" + std::to_string(table.rows) + " logical=" + table.logical_name);
    }
}

void print_tables() {
    fs::path dir = find_catalog_dir();
    cli::cmdout::print_message(MessageId::DDictTablesTitle);
    cli::cmdout::print_message(MessageId::DDictActiveCatalogLine, {{"path", dir.string()}});
    cli::cmdout::print_message(MessageId::DDictReadModeLine);
    print_catalog_tables(load_catalog(dir));
    // The header texts are laid out for the ten-character DD* names; widen the
    // name column for the long ones.
    constexpr std::size_t kNameWidth = 34, kOldNameWidth = 10;
    auto widen = [&](std::string text, char fill) {
        if (text.size() >= 2 + kOldNameWidth) text.insert(2 + kOldNameWidth, kNameWidth - kOldNameWidth, fill);
        return text;
    };
    std::cout << widen(cli::cmdout::message_text(MessageId::DDictTablesColumnHeader), ' ') << "\n"
              << widen(cli::cmdout::message_text(MessageId::DDictTablesDivider), '-') << "\n";
    std::vector<std::string> names;
    for (const auto& b : ddict_catalog_bindings()) names.push_back(b.x64_name);
    for (const auto& b : ddict_catalog_bindings()) names.push_back(b.legacy_name);
    for (const auto& name : names) {
        fs::path dbf = dir / (name + ".dbf");
        fs::path dtx = dir / (name + ".dtx");
        bool has_dbf = exists_quiet(dbf);
        bool has_dtx = exists_quiet(dtx);
        std::cout
            << "  " << std::left << std::setw(kNameWidth) << name
            << "  " << (has_dbf ? "YES" : "NO ")
            << "  " << (has_dtx ? "YES" : "NO ")
            << "  " << size_quiet(dbf)
            << "\n";
    }
}

void print_fields(std::istringstream& args) {
    std::string table_token;
    args >> table_token;
    table_token = upper_copy(trim_copy(table_token));

    if (table_token.empty()) {
        cli::cmdout::print_prefixed_message("DDICT", MessageId::DDictFieldsRequiresTableName);
        return;
    }

    fs::path dir = find_catalog_dir();
    const auto catalog = load_catalog(dir);
    std::vector<Row> objects = catalog.rows("DDOBJECT");
    std::vector<Row> attrs = catalog.rows("DDATTR");
    std::vector<Row> fields;
    for (const auto& physical : catalog.physical_tables) {
        if (upper_copy(physical.physical_name) != table_token || physical.state != TableReadState::Ready) continue;
        cli::cmdout::print_info("DDICT", "Physical schema: " + physical.physical_name + " logical=" + physical.logical_name);
        for (const auto& field : physical.fields)
            cli::cmdout::print_line("  " + field.name + "  " + std::string(1, field.type) + "  " + std::to_string(field.width));
    }
    std::vector<std::string> owner_candidates = owner_lookup_candidates(table_token);
    std::string metadata_owner_used;

    for (const auto& row : objects) {
        std::string objtype = upper_copy(value_of(row, "OBJTYPE"));
        std::string owner = upper_copy(value_of(row, "OWNER"));
        if (objtype == "CATALOG_FIELD" && owner_matches_any(owner, owner_candidates)) {
            if (metadata_owner_used.empty()) {
                metadata_owner_used = owner;
            }
            fields.push_back(row);
        }
    }

    cli::cmdout::print_message(MessageId::DDictFieldsTitle, {{"table", table_token}});
    cli::cmdout::print_message(MessageId::DDictActiveCatalogLine, {{"path", dir.string()}});
    cli::cmdout::print_message(MessageId::DDictReadModeLine);
    cli::cmdout::print_message(
        MessageId::DDictFieldRowsLine,
        {{"count", std::to_string(fields.size())}});

    if (!metadata_owner_used.empty() && metadata_owner_used != table_token) {
        cli::cmdout::print_message(
            MessageId::DDictMetadataOwnerLine,
            {{"owner", metadata_owner_used}});
    }

    if (fields.empty()) {
        // DD096Z-D2ZP FIELDS OWNER-LOOKUP PATCH MARKER
        // Runtime bridge: table aliases are resolved through owner_lookup_candidates() before final NO_FIELDS_FOUND.
        cli::cmdout::print_message(MessageId::DDictFieldsNoFieldsLine);
        cli::cmdout::print_message(
            MessageId::DDictFieldsExpectedOwnersNote,
            {{"owners", joined_owner_candidates(owner_candidates)}});
        return;
    }

    std::unordered_map<std::string, int> attr_counts;
    for (const auto& attr : attrs) {
        std::string objid = value_of(attr, "OBJID");
        if (!objid.empty()) {
            ++attr_counts[objid];
        }
    }

    std::cout << cli::cmdout::message_text(MessageId::DDictFieldsColumnHeader) << "\n"
              << cli::cmdout::message_text(MessageId::DDictFieldsDivider) << "\n";

    for (const auto& field : fields) {
        std::string objid = value_of(field, "OBJID");
        std::string name = value_of(field, "NAME");
        std::string status = value_of(field, "STATUS");
        std::string profile = value_of(field, "PROFILE");
        int acount = objid.empty() ? 0 : attr_counts[objid];

        std::cout
            << "  " << std::left << std::setw(10) << name
            << "  " << std::setw(24) << objid
            << "  " << std::setw(24) << status
            << "  " << std::setw(12) << profile
            << "  " << acount
            << "\n";
    }
}

void print_tags(std::istringstream& args) {
    std::string table_token;
    args >> table_token;
    table_token = upper_copy(trim_copy(table_token));

    if (table_token.empty()) {
        cli::cmdout::print_prefixed_message("DDICT", MessageId::DDictTagsRequiresTableName);
        return;
    }

    fs::path dir = find_catalog_dir();
    fs::path dbf = dir / (table_token + ".dbf");
    fs::path cdx = find_cdx_file(table_token);
    fs::path lmdb = find_lmdb_dir(table_token);
    const auto catalog = load_catalog(dir);
    std::vector<Row> objects = catalog.rows("DDOBJECT");
    std::vector<Row> attrs = catalog.rows("DDATTR");
    std::vector<Row> tags;
    std::vector<std::string> owner_candidates = owner_lookup_candidates(table_token);
    std::string metadata_owner_used;

    for (const auto& row : objects) {
        std::string objtype = upper_copy(value_of(row, "OBJTYPE"));
        std::string owner = upper_copy(value_of(row, "OWNER"));
        if (objtype == "CATALOG_TAG" && owner_matches_any(owner, owner_candidates)) {
            if (metadata_owner_used.empty()) {
                metadata_owner_used = owner;
            }
            tags.push_back(row);
        }
    }

    std::unordered_map<std::string, int> attr_counts;
    for (const auto& attr : attrs) {
        std::string objid = value_of(attr, "OBJID");
        if (!objid.empty()) {
            ++attr_counts[objid];
        }
    }

    cli::cmdout::print_message(MessageId::DDictTagsTitle, {{"table", table_token}});
    cli::cmdout::print_message(MessageId::DDictActiveCatalogLine, {{"path", dir.string()}});
    cli::cmdout::print_message(MessageId::DDictReadModeLine);
    cli::cmdout::print_message(
        MessageId::DDictTableDbfLine,
        {{"value", exists_quiet(dbf) ? "YES" : "NO"}});
    cli::cmdout::print_message(
        MessageId::DDictCdxArtifactLine,
        {{"value", cdx.empty() ? "NO" : cdx.string()}});
    cli::cmdout::print_message(
        MessageId::DDictLmdbMirrorLine,
        {{"value", lmdb.empty() ? "NO" : lmdb.string()}});
    cli::cmdout::print_message(
        MessageId::DDictCatalogTagsLine,
        {{"count", std::to_string(tags.size())}});

    if (!metadata_owner_used.empty() && metadata_owner_used != table_token) {
        cli::cmdout::print_message(
            MessageId::DDictMetadataOwnerLine,
            {{"owner", metadata_owner_used}});
    }

    if (tags.empty()) {
        // DD096Z-D2ZP TAGS PHYSICAL-REPORT PATCH MARKER
        // Runtime bridge: catalog tag lookup uses owner_lookup_candidates(); physical artifacts are reported honestly.
        bool has_physical_artifact = !cdx.empty() || !lmdb.empty();
        if (has_physical_artifact) {
            cli::cmdout::print_message(MessageId::DDictTagsPhysicalNoCatalogLine);
            cli::cmdout::print_message(
                MessageId::DDictTagsPhysicalArtifactsNote,
                {{"owners", joined_owner_candidates(owner_candidates)}});
        } else {
            cli::cmdout::print_message(MessageId::DDictTagsNoCatalogLine);
            cli::cmdout::print_message(
                MessageId::DDictTagsExpectedOwnersNote,
                {{"owners", joined_owner_candidates(owner_candidates)}});
        }
        return;
    }

    std::cout << cli::cmdout::message_text(MessageId::DDictTagsColumnHeader) << "\n"
              << cli::cmdout::message_text(MessageId::DDictTagsDivider) << "\n";

    for (const auto& tag : tags) {
        std::string objid = value_of(tag, "OBJID");
        std::string name = value_of(tag, "NAME");
        std::string status = value_of(tag, "STATUS");
        std::string profile = value_of(tag, "PROFILE");
        int acount = objid.empty() ? 0 : attr_counts[objid];

        std::cout
            << "  " << std::left << std::setw(10) << name
            << "  " << std::setw(24) << objid
            << "  " << std::setw(24) << status
            << "  " << std::setw(12) << profile
            << "  " << acount
            << "\n";
    }
}

// DD-089E preview: local helper `resolve_object` moved to datadict helper module.

// DD-089E preview: local helper `object_index` moved to datadict helper module.

void print_rel_edge_row(const std::string& dir_label,
                        const Row& edge,
                        const Row* other,
                        bool outgoing) {
    std::string edgeid = value_of(edge, "EDGEID");
    std::string edgetype = value_of(edge, "EDGETYPE");
    std::string evid = value_of(edge, "EVID");
    std::string other_id = value_of(edge, outgoing ? "TOOBJ" : "FROMOBJ");
    std::string other_type = other ? value_of(*other, "OBJTYPE") : value_of(edge, outgoing ? "_DD_TO_KIND" : "_DD_FROM_KIND");
    std::string other_name = other ? value_of(*other, "NAME") : value_of(edge, outgoing ? "_DD_TO_NAME" : "_DD_FROM_NAME");
    std::string other_owner = other ? value_of(*other, "OWNER") : "";

    std::cout
        << "  " << std::left << std::setw(3) << dir_label
        << "  " << std::setw(18) << edgetype
        << "  " << std::setw(24) << other_id
        << "  " << std::setw(18) << other_type
        << "  " << std::setw(14) << other_owner
        << "  " << std::setw(14) << other_name
        << "  " << evid
        << "\n";
}

void print_rel(std::istringstream& args) {
    std::string token;
    std::string direction;
    args >> token;
    args >> direction;
    token = upper_copy(trim_copy(token));
    direction = upper_copy(trim_copy(direction));
    if (direction.empty()) {
        direction = "BOTH";
    }

    if (token.empty()) {
        cli::cmdout::print_prefixed_message("DDICT", MessageId::DDictRelRequiresObjectToken);
        return;
    }
    if (!(direction == "IN" || direction == "OUT" || direction == "BOTH")) {
        cli::cmdout::print_prefixed_message("DDICT", MessageId::DDictRelInvalidDirection);
        return;
    }

    fs::path dir = find_catalog_dir();
    const auto catalog = load_catalog(dir);
    std::vector<Row> objects = catalog.rows("DDOBJECT");
    std::vector<Row> edges = catalog.rows("DDEDGE");
    auto by_id = object_index(objects);
    const Row* obj = resolve_object(objects, token);

    cli::cmdout::print_message(
        MessageId::DDictRelTitle,
        {{"token", token}, {"direction", direction}});
    cli::cmdout::print_message(MessageId::DDictActiveCatalogLine, {{"path", dir.string()}});
    cli::cmdout::print_message(MessageId::DDictReadModeLine);

    if (!obj) {
        cli::cmdout::print_message(MessageId::DDictObjectNotFoundLine);
        cli::cmdout::print_message(MessageId::DDictObjectLookupNote);
        return;
    }

    std::string objid = value_of(*obj, "OBJID");
    std::string objtype = value_of(*obj, "OBJTYPE");
    std::string name = value_of(*obj, "NAME");
    std::string owner = value_of(*obj, "OWNER");

    cli::cmdout::print_message(MessageId::DDictObjectObjidLine, {{"value", objid}});
    cli::cmdout::print_message(MessageId::DDictObjectTypeLine, {{"value", objtype}});
    cli::cmdout::print_message(MessageId::DDictObjectOwnerLine, {{"value", owner}});
    cli::cmdout::print_message(MessageId::DDictObjectNameLine, {{"value", name}});

    std::vector<const Row*> incoming;
    std::vector<const Row*> outgoing;
    for (const auto& edge : edges) {
        if (value_of(edge, "FROMOBJ") == objid) {
            outgoing.push_back(&edge);
        }
        if (value_of(edge, "TOOBJ") == objid) {
            incoming.push_back(&edge);
        }
    }

    cli::cmdout::print_message(
        MessageId::DDictIncomingEdgesLine,
        {{"count", std::to_string(incoming.size())}});
    cli::cmdout::print_message(
        MessageId::DDictOutgoingEdgesLine,
        {{"count", std::to_string(outgoing.size())}});
    cli::cmdout::print_message(
        MessageId::DDictRowsShownPerDirectionLine,
        {{"count", "40"}});
    std::cout << cli::cmdout::message_text(MessageId::DDictRelColumnHeader) << "\n"
              << cli::cmdout::message_text(MessageId::DDictRelDivider) << "\n";

    constexpr std::size_t kLimit = 40;
    if (direction == "OUT" || direction == "BOTH") {
        std::size_t shown = 0;
        for (const Row* edge : outgoing) {
            if (shown++ >= kLimit) {
                break;
            }
            std::string other_id = value_of(*edge, "TOOBJ");
            const Row* other = nullptr;
            auto it = by_id.find(other_id);
            if (it != by_id.end()) {
                other = it->second;
            }
            print_rel_edge_row("OUT", *edge, other, true);
        }
    }
    if (direction == "IN" || direction == "BOTH") {
        std::size_t shown = 0;
        for (const Row* edge : incoming) {
            if (shown++ >= kLimit) {
                break;
            }
            std::string other_id = value_of(*edge, "FROMOBJ");
            const Row* other = nullptr;
            auto it = by_id.find(other_id);
            if (it != by_id.end()) {
                other = it->second;
            }
            print_rel_edge_row("IN", *edge, other, false);
        }
    }
}


void print_evidence(std::istringstream& args) {
    std::string token;
    args >> token;
    token = upper_copy(trim_copy(token));

    if (token.empty()) {
        cli::cmdout::print_prefixed_message("DDICT", MessageId::DDictEvidenceRequiresObjectToken);
        return;
    }

    fs::path dir = find_catalog_dir();
    const auto catalog = load_catalog(dir);
    std::vector<Row> objects = catalog.rows("DDOBJECT");
    std::vector<Row> attrs = catalog.rows("DDATTR");
    std::vector<Row> evids = catalog.rows("DDEVID");
    std::vector<Row> sources = catalog.rows("DDSOURCE");
    std::vector<Row> artifacts = catalog.rows("DDARTIF");

    const Row* obj = resolve_object(objects, token);

    cli::cmdout::print_message(MessageId::DDictEvidenceTitle, {{"token", token}});
    cli::cmdout::print_message(MessageId::DDictActiveCatalogLine, {{"path", dir.string()}});
    cli::cmdout::print_message(MessageId::DDictReadModeLine);

    if (!obj) {
        cli::cmdout::print_message(MessageId::DDictObjectNotFoundLine);
        cli::cmdout::print_message(MessageId::DDictObjectLookupNote);
        return;
    }

    std::string objid = value_of(*obj, "OBJID");
    std::string objtype = value_of(*obj, "OBJTYPE");
    std::string name = value_of(*obj, "NAME");
    std::string owner = value_of(*obj, "OWNER");

    std::vector<const Row*> direct_evidence;
    for (const auto& ev : evids) {
        if (value_of(ev, "OBJID") == objid) {
            direct_evidence.push_back(&ev);
        }
    }

    std::vector<const Row*> object_attrs;
    for (const auto& attr : attrs) {
        if (value_of(attr, "OBJID") == objid) {
            object_attrs.push_back(&attr);
        }
    }

    std::unordered_map<std::string, const Row*> source_by_id;
    for (const auto& src : sources) {
        std::string srcid = value_of(src, "SRCID");
        if (!srcid.empty()) {
            source_by_id[srcid] = &src;
        }
    }

    std::unordered_map<std::string, const Row*> artifact_by_id;
    for (const auto& art : artifacts) {
        std::string artid = value_of(art, "ARTID");
        if (!artid.empty()) {
            artifact_by_id[artid] = &art;
        }
    }

    cli::cmdout::print_message(MessageId::DDictObjectObjidLine, {{"value", objid}});
    cli::cmdout::print_message(MessageId::DDictObjectTypeLine, {{"value", objtype}});
    cli::cmdout::print_message(MessageId::DDictObjectOwnerLine, {{"value", owner}});
    cli::cmdout::print_message(MessageId::DDictObjectNameLine, {{"value", name}});
    cli::cmdout::print_message(
        MessageId::DDictDirectEvidenceRowsLine,
        {{"count", std::to_string(direct_evidence.size())}});
    cli::cmdout::print_message(
        MessageId::DDictAttributeEvidenceRowsLine,
        {{"count", std::to_string(object_attrs.size())}});
    cli::cmdout::print_message(
        MessageId::DDictRowsShownPerSectionLine,
        {{"count", "20"}});

    std::cout << cli::cmdout::message_text(MessageId::DDictEvidenceRowsTitle) << "\n"
              << cli::cmdout::message_text(MessageId::DDictEvidenceColumnHeader) << "\n"
              << cli::cmdout::message_text(MessageId::DDictEvidenceDivider) << "\n";

    std::size_t shown = 0;
    for (const Row* ev : direct_evidence) {
        if (shown++ >= 20) {
            break;
        }
        std::string srcid = value_of(*ev, "SRCID");
        std::string artid = value_of(*ev, "ARTID");
        const Row* src = nullptr;
        const Row* art = nullptr;
        auto sit = source_by_id.find(srcid);
        if (sit != source_by_id.end()) {
            src = sit->second;
        }
        auto ait = artifact_by_id.find(artid);
        if (ait != artifact_by_id.end()) {
            art = ait->second;
        }

        std::string src_name = src ? (value_of(*src, "PATH").empty() ? value_of(*src, "NAME") : value_of(*src, "PATH")) : "";
        std::string art_name = art ? (value_of(*art, "PATH").empty() ? value_of(*art, "NAME") : value_of(*art, "PATH")) : "";

        std::cout
            << "  " << std::left << std::setw(20) << value_of(*ev, "EVID")
            << "  " << std::setw(20) << value_of(*ev, "KIND")
            << "  " << std::setw(20) << srcid
            << "  " << std::setw(18) << src_name
            << "  " << art_name
            << "  " << value_of(*ev, "DETAIL")
            << "\n";
    }

    if (direct_evidence.empty()) {
        cli::cmdout::print_message(MessageId::DDictNoneLine);
    }

    std::cout << cli::cmdout::message_text(MessageId::DDictAttributeEvidenceTitle) << "\n"
              << cli::cmdout::message_text(MessageId::DDictAttributeEvidenceColumnHeader) << "\n"
              << cli::cmdout::message_text(MessageId::DDictAttributeEvidenceDivider) << "\n";

    shown = 0;
    for (const Row* attr : object_attrs) {
        if (shown++ >= 20) {
            break;
        }
        std::string attrval = value_of(*attr, "ATTRVAL");
        if (attrval.empty()) {
            attrval = value_of(*attr, "ATTRMEMO");
        }
        std::cout
            << "  " << std::left << std::setw(18) << value_of(*attr, "ATTRNAME")
            << "  " << std::setw(30) << attrval
            << "  " << value_of(*attr, "EVID")
            << "\n";
    }

    if (object_attrs.empty()) {
        cli::cmdout::print_message(MessageId::DDictNoneLine);
    }
}


void print_objects(std::istringstream& args) {
    std::string word;
    std::string type_filter;
    std::string profile_filter;
    std::string family_filter;

    while (args >> word) {
        std::string key = upper_copy(trim_copy(word));
        if (key == "TYPE") {
            std::string value;
            args >> value;
            type_filter = upper_copy(trim_copy(value));
        } else if (key == "PROFILE") {
            std::string value;
            args >> value;
            profile_filter = upper_copy(trim_copy(value));
        } else if (key == "FAMILY") {
            args >> family_filter;
            family_filter = upper_copy(family_filter);
            if (family_filter != "LEGACY" && family_filter != "X64") {
                cli::cmdout::print_info("DDICT", "FAMILY requires LEGACY or X64.");
                return;
            }
        } else if (type_filter.empty()) {
            type_filter = key;
        }
    }

    fs::path dir = find_catalog_dir();
    const auto catalog = load_catalog(dir, family_filter == "LEGACY" ? CatalogScope::Legacy : CatalogScope::Official);
    std::vector<Row> objects = catalog.rows("DDOBJECT");
    std::vector<Row> attrs = catalog.rows("DDATTR");

    std::unordered_map<std::string, int> attr_counts;
    for (const auto& attr : attrs) {
        std::string objid = value_of(attr, "OBJID");
        if (!objid.empty()) {
            ++attr_counts[objid];
        }
    }

    std::vector<const Row*> selected;
    for (const auto& obj : objects) {
        std::string objtype = upper_copy(value_of(obj, "OBJTYPE"));
        std::string profile = upper_copy(value_of(obj, "PROFILE"));

        if (!type_filter.empty() && objtype != type_filter) {
            continue;
        }
        if (!profile_filter.empty() && profile != profile_filter) {
            continue;
        }
        if (!family_filter.empty() && value_of(obj, "_DD_FAMILY") != family_filter) continue;
        selected.push_back(&obj);
    }

    cli::cmdout::print_message(MessageId::DDictObjectsTitle);
    cli::cmdout::print_message(MessageId::DDictActiveCatalogLine, {{"path", dir.string()}});
    cli::cmdout::print_message(MessageId::DDictReadModeLine);
    cli::cmdout::print_message(
        MessageId::DDictTypeFilterLine,
        {{"value", type_filter.empty() ? "(none)" : type_filter}});
    cli::cmdout::print_message(
        MessageId::DDictProfileFilterLine,
        {{"value", profile_filter.empty() ? "(none)" : profile_filter}});
    cli::cmdout::print_message(
        MessageId::DDictObjectRowsLine,
        {{"count", std::to_string(selected.size())}});
    cli::cmdout::print_message(
        MessageId::DDictRowsShownBoundedLine,
        {{"count", "80"}});
    std::cout << cli::cmdout::message_text(MessageId::DDictObjectsColumnHeader) << "\n"
              << cli::cmdout::message_text(MessageId::DDictObjectsDivider) << "\n";

    cli::cmdout::print_note("DDICT", "Trailing columns: FAMILY, OBJID. The long-name tables (X64) are the dictionary; FAMILY LEGACY shows the older read-only DD* record.");
    constexpr std::size_t kLimit = 80;
    std::size_t shown = 0;
    for (const Row* obj : selected) {
        if (shown++ >= kLimit) {
            break;
        }
        std::string objid = value_of(*obj, "OBJID");
        int acount = objid.empty() ? 0 : attr_counts[objid];

        std::cout
            << "  " << std::left << std::setw(18) << value_of(*obj, "OBJTYPE")
            << "  " << std::setw(16) << value_of(*obj, "NAME")
            << "  " << std::setw(16) << value_of(*obj, "OWNER")
            << "  " << std::setw(24) << value_of(*obj, "STATUS")
            << "  " << std::setw(12) << value_of(*obj, "PROFILE")
            << "  " << acount
            << "  " << value_of(*obj, "_DD_FAMILY") << "  " << objid
            << "\n";
    }

    if (selected.empty()) {
        cli::cmdout::print_message(MessageId::DDictNoneLine);
    }
}

// DDICT FROM <folder> <subcommand ...> (M2c, DQ-0104): every subcommand reads
// <folder> instead of the active catalog, e.g. a dated harvest snapshot
// written by measure_test_schemas.py --dictionary-snapshot. A relative folder
// is under the DATA root, as DESCRIBE DATABASE takes it. Read-only, like the
// rest of DDICT: the folder must already hold at least one catalog table.
bool scope_from_folder(std::istringstream& args, fs::path& folder) {
    std::string token;
    args >> token;
    token = trim_copy(token);
    if (token.empty()) {
        cli::cmdout::print_info("DDICT", "FROM needs a folder, e.g. DDICT FROM datadict/harvest/2026-12-18 OBJECTS");
        return false;
    }
    fs::path dir(token);
    if (dir.is_relative()) {
        try { dir = dottalk::paths::get_slot(dottalk::paths::Slot::DATA) / dir; } catch (...) {}
    }
    std::error_code ec;
    if (!fs::is_directory(dir, ec)) {
        cli::cmdout::print_info("DDICT", "FROM: no folder '" + token + "'. Nothing was read.");
        return false;
    }
    const auto catalog = load_catalog(dir);
    bool any = false;
    for (const auto& t : catalog.physical_tables)
        if (t.state == TableReadState::Ready) { any = true; break; }
    if (!any) {
        cli::cmdout::print_info("DDICT", "FROM: '" + token + "' holds no Data Dictionary tables "
                                "(DD* or DATA_DICTIONARY_*). Nothing was read.");
        return false;
    }
    folder = normalize_quiet(dir);
    return true;
}


// ---- DDICT DIFF / ANOMALIES (metadata viewer M4, DQ-0094) -----------------
// Both read harvest snapshots through the same model as the Workbench
// Metadata page (dottalk::datadict::inspect_metadata), so the page and the
// command report the same differences. Read-only; never master-data rows.

fs::path data_root_quiet() {
    try { return dottalk::paths::get_slot(dottalk::paths::Slot::DATA); } catch (...) { return {}; }
}

// A folder token as FROM takes it (relative = under the DATA root).
bool resolve_snapshot(const std::string& token, fs::path& out, const char* what) {
    fs::path dir(token);
    if (dir.is_relative()) dir = data_root_quiet() / dir;
    std::error_code ec;
    if (!fs::is_directory(dir, ec)) {
        cli::cmdout::print_info("DDICT", std::string(what) + ": no folder '" + token + "'. Nothing was read.");
        return false;
    }
    out = normalize_quiet(dir);
    return true;
}

// Without FROM: the newest dated harvest snapshot.
bool default_snapshot(fs::path& out, const char* what) {
    for (const auto& s : metadata_sources(data_root_quiet()))
        if (s.snapshot) { out = s.folder; return true; }
    cli::cmdout::print_info("DDICT", std::string(what) + ": no harvest snapshot under datadict/harvest "
                            "(measure_test_schemas.py --engine ... --dictionary-snapshot writes one). Nothing was read.");
    return false;
}

bool read_model(const fs::path& folder, MetadataModel& m, const char* what) {
    m = inspect_metadata(folder);
    if (!m.ok()) {
        cli::cmdout::print_info("DDICT", std::string(what) + ": " + m.error);
        return false;
    }
    return true;
}

// Trailing options: [FAMILY <id>] [AS JSON]. Returns false (and says why) on anything else.
bool read_options(std::istringstream& args, std::string* family, bool& json, const char* what) {
    std::string tok;
    while (args >> tok) {
        const auto u = upper_copy(tok);
        if (u == "FAMILY" && family && family->empty() && (args >> *family)) continue;
        if (u == "AS") {
            std::string j;
            if ((args >> j) && upper_copy(j) == "JSON" && !json) { json = true; continue; }
        }
        cli::cmdout::print_info("DDICT", std::string(what) + ": unexpected '" + tok + "'. Nothing was read.");
        return false;
    }
    return true;
}

void print_diff(const SchemaDiff& d, const std::string& from, const std::string& to, bool json) {
    std::map<std::string, std::size_t> counts;
    for (const auto& c : d.changes) ++counts[c.change + " " + c.object];
    if (json) {
        nlohmann::ordered_json j;
        j["from"] = from; j["to"] = to;
        j["families_compared"] = d.families_compared; j["tables_compared"] = d.tables_compared;
        j["summary"] = counts;
        auto& arr = j["changes"] = nlohmann::ordered_json::array();
        for (const auto& c : d.changes)
            arr.push_back({{"change", c.change}, {"object", c.object}, {"family", c.family}, {"table", c.table},
                           {"name", c.name}, {"before", c.before}, {"after", c.after}});
        if (!d.notes.empty()) {
            auto& notes = j["notes"] = nlohmann::ordered_json::array();
            for (const auto& c : d.notes)
                notes.push_back({{"object", c.object}, {"family", c.family}, {"table", c.table}, {"note", c.after}});
        }
        std::cout << j.dump(2) << "\n";
        return;
    }
    std::cout << "DDICT DIFF: " << from << " -> " << to << "\n"
              << "  " << d.families_compared << " families and " << d.tables_compared << " tables compared; "
              << d.changes.size() << " change" << (d.changes.size() == 1 ? "" : "s") << "\n";
    for (const auto& [k, n] : counts) std::cout << "    " << k << ": " << n << "\n";
    for (const auto& c : d.changes) {
        // DIFF FAMILY a b: the header names both families, so lines start at the table.
        const bool pair = c.family.find(" -> ") != std::string::npos;
        std::string where = pair ? std::string{} : c.family;
        if (!c.table.empty()) where += (where.empty() ? "" : "/") + c.table;
        if (!c.name.empty() && c.object != "relation") where += "." + c.name;
        std::cout << "  " << c.change << " " << c.object << " " << where;
        if (c.object == "relation") std::cout << ": " << c.name;
        else if (c.change == "changed") std::cout << ": " << (c.before.empty() ? "(none)" : c.before) << " -> "
                                                  << (c.after.empty() ? "(none)" : c.after);
        else if (!c.before.empty() || !c.after.empty()) std::cout << " (" << (c.after.empty() ? c.before : c.after) << ")";
        std::cout << "\n";
    }
    if (!d.notes.empty()) {
        std::cout << "  " << d.notes.size() << " note" << (d.notes.size() == 1 ? "" : "s")
                  << " (information, not differences):\n";
        for (const auto& c : d.notes) std::cout << "  note " << c.table << ": " << c.after << "\n";
    }
}

void run_diff(std::istringstream& args, const fs::path& from_folder) {
    std::string first;
    args >> first;
    bool json = false;
    if (upper_copy(first) == "FAMILY") {
        std::string fa, fb;
        if (!(args >> fa >> fb)) {
            cli::cmdout::print_info("DDICT", "DIFF FAMILY needs two families, e.g. DDICT DIFF FAMILY dataset.mcc.x64 dataset.mcc.x32");
            return;
        }
        if (!read_options(args, nullptr, json, "DIFF")) return;
        fs::path folder = from_folder;
        if (folder.empty() && !default_snapshot(folder, "DIFF")) return;
        MetadataModel m;
        if (!read_model(folder, m, "DIFF")) return;
        const auto d = diff_metadata(m, m, fa, fb);
        if (!d.ok()) { cli::cmdout::print_info("DDICT", "DIFF: " + d.error + ". Nothing was compared."); return; }
        print_diff(d, fa, fb, json);
        return;
    }
    if (upper_copy(first) == "COPY") {
        // M4c: an x64 copy against the SQLite database it was converted from
        // (copy_of in test_schemas.yaml); either family may be named.
        std::string fam;
        if (!(args >> fam)) {
            cli::cmdout::print_info("DDICT", "DIFF COPY needs a family, e.g. DDICT DIFF COPY schema.cascade_erp.x64");
            return;
        }
        if (!read_options(args, nullptr, json, "DIFF")) return;
        fs::path folder = from_folder;
        if (folder.empty() && !default_snapshot(folder, "DIFF")) return;
        MetadataModel m;
        if (!read_model(folder, m, "DIFF")) return;
        const auto d = diff_copy(m, fam);
        if (!d.ok()) { cli::cmdout::print_info("DDICT", "DIFF: " + d.error + ". Nothing was compared."); return; }
        const auto i = find_family(m, fam);
        const auto j = copy_partner(m, i);
        const bool is_copy = !m.families[i].copy_of.empty();
        print_diff(d, family_key(m.families[is_copy ? j : i]) + " (original)",
                   family_key(m.families[is_copy ? i : j]) + " (x64 copy)", json);
        return;
    }
    if (!from_folder.empty()) {
        cli::cmdout::print_info("DDICT", "DIFF <folderA> <folderB> names both folders; FROM is for DIFF FAMILY and DIFF COPY. Nothing was read.");
        return;
    }
    std::string second;
    if (first.empty() || !(args >> second)) {
        cli::cmdout::print_info("DDICT", "DIFF needs two folders, e.g. DDICT DIFF datadict/harvest/2026-12-18 datadict/harvest/2026-12-19");
        return;
    }
    std::string family;
    if (!read_options(args, &family, json, "DIFF")) return;
    fs::path a, b;
    if (!resolve_snapshot(first, a, "DIFF") || !resolve_snapshot(second, b, "DIFF")) return;
    MetadataModel ma, mb;
    if (!read_model(a, ma, "DIFF") || !read_model(b, mb, "DIFF")) return;
    const auto d = diff_metadata(ma, mb, family, family);
    if (!d.ok()) { cli::cmdout::print_info("DDICT", "DIFF: " + d.error + ". Nothing was compared."); return; }
    print_diff(d, first, second, json);
}

void run_anomalies(std::istringstream& args, const fs::path& from_folder) {
    std::string family;
    bool json = false;
    if (!read_options(args, &family, json, "ANOMALIES")) return;
    fs::path folder = from_folder;
    if (folder.empty() && !default_snapshot(folder, "ANOMALIES")) return;
    MetadataModel m;
    if (!read_model(folder, m, "ANOMALIES")) return;
    if (!family.empty() && find_family(m, family) == static_cast<std::size_t>(-1)) {
        cli::cmdout::print_info("DDICT", "ANOMALIES: no family '" + family + "' in " + folder.string() + ". Nothing was checked.");
        return;
    }
    const auto found = metadata_anomalies(m, family);
    std::map<std::string, std::size_t> by_rule;
    for (const auto& x : found) ++by_rule[x.rule];
    if (json) {
        nlohmann::ordered_json j;
        j["folder"] = folder.generic_string();
        j["tables"] = m.tables.size();
        j["summary"] = by_rule;
        auto& arr = j["anomalies"] = nlohmann::ordered_json::array();
        for (const auto& x : found)
            arr.push_back({{"rule", x.rule}, {"family", x.family}, {"table", x.table}, {"detail", x.detail}});
        std::cout << j.dump(2) << "\n";
        return;
    }
    std::cout << "DDICT ANOMALIES: " << folder.generic_string() << "\n"
              << "  " << found.size() << " review item" << (found.size() == 1 ? "" : "s") << " over "
              << m.tables.size() << " tables (review, not failure)\n";
    for (const auto& [r, n] : by_rule) std::cout << "    " << r << ": " << n << "  -- " << anomaly_rule_text(r) << "\n";
    // NO_PRIMARY_KEY / NO_INDEX on every table of a family is one line, not N.
    std::map<std::pair<std::string, std::string>, std::size_t> per;
    std::map<std::string, std::size_t> family_tables;
    for (const auto& f : m.families) family_tables[family_key(f)] = f.tables.size();
    for (const auto& x : found) ++per[{x.family, x.rule}];
    std::set<std::pair<std::string, std::string>> folded;
    for (const auto& x : found) {
        const std::pair<std::string, std::string> key{x.family, x.rule};
        const bool whole = (x.rule == "NO_PRIMARY_KEY" || x.rule == "NO_INDEX") && per[key] > 1 &&
                           per[key] == family_tables[x.family];
        if (whole) {
            if (folded.insert(key).second) std::cout << "  " << x.rule << " " << x.family << ": all " << per[key] << " tables\n";
            continue;
        }
        std::cout << "  " << x.rule << " " << x.family << "/" << x.table << ": " << x.detail << "\n";
    }
}

} // anonymous namespace

void cmd_DDICT(xbase::DbArea& area, std::istringstream& args) {
    (void)area;
    // The reports below set std::left on std::cout; put the stream back as
    // it was, so the next command's columns are not shifted (STRUCT printed
    // its first row number left-justified after DDICT, 2026-12-18 PT).
    struct CoutFlagsGuard {
        std::ios_base::fmtflags flags = std::cout.flags();
        ~CoutFlagsGuard() { std::cout.flags(flags); }
    } const cout_flags_guard;

    std::string sub;
    args >> sub;
    sub = upper_copy(trim_copy(sub));

    fs::path folder;
    if (sub == "FROM") {
        if (!scope_from_folder(args, folder)) return;
        args >> sub;
        sub = upper_copy(trim_copy(sub));
        if (sub == "FROM") {
            cli::cmdout::print_info("DDICT", "FROM may be given once. Nothing was read.");
            return;
        }
    }
    const ScopedCatalogDir scope(folder);

    if (sub.empty()) {
        print_status();
        return;
    }

    if (sub == "HELP" || sub == "?" || sub == "USAGE") {
        print_ddict_usage();
        return;
    }

    if (sub == "STATUS") {
        print_status();
        return;
    }

    if (sub == "DIFF") {
        run_diff(args, folder);
        return;
    }

    if (sub == "ANOMALIES") {
        run_anomalies(args, folder);
        return;
    }

    if (sub == "TABLES") {
        print_tables();
        return;
    }

    if (sub == "FIELDS") {
        print_fields(args);
        return;
    }

    if (sub == "TAGS") {
        print_tags(args);
        return;
    }

    if (sub == "REL") {
        print_rel(args);
        return;
    }

    if (sub == "EVIDENCE") {
        print_evidence(args);
        return;
    }

    if (sub == "OBJECTS") {
        print_objects(args);
        return;
    }

    cli::cmdout::print_prefixed_message(
        "DDICT",
        MessageId::DDictUnknownSubcommand,
        {{"subcommand", sub}});
    print_ddict_usage();
}
