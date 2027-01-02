// @dottalk.file v1
// subsystem: cli
// layer: command
// owns: 
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

// src/cli/cmd_export.cpp
// @dottalk.usage v1
// owner: DOT|EXPORT
// command: EXPORT
// category: io
// status: supported
// noargs: usage
// effect: export
// mutates: filesystem
// usage-access: EXPORT USAGE
// summary:
//   Export the current DBF rowset, or an already-open named work area, to a delimited file.
//
// usage:
//   EXPORT USAGE
//   EXPORT [TO] <file> [CSV|PIPE|SDF|JSON|NDJSON] [MEMO TEXT]
//   EXPORT <open-area-token> TO <file> [CSV|PIPE|SDF|JSON|NDJSON] [MEMO TEXT]
//   EXPORT [TO] <db> SQLITE TABLE <name> [REPLACE]
//   EXPORT <open-area-token> TO <db> SQLITE TABLE <name> [REPLACE]
//   EXPORT [TO] <file> GEOJSON|GEOJSONSEQ GEOMETRY <field> [ID <field>]
//   EXPORT <open-area-token> TO <file> GEOJSON|GEOJSONSEQ GEOMETRY <field> [ID <field>]
//   EXPORT [TO] <file.vcf> VCARD [VERSION 3.0|4.0]
//   EXPORT <open-area-token> TO <file.vcf> VCARD [VERSION 3.0|4.0]
//   EXPORT MAP <mapfile> TO <file> [SELECT ...]
//
// notes:
//   EXPORT [TO] <file> writes the current table to the named file.
//   EXPORT <open-area-token> TO <file> writes an already-open work area without changing
//   the user's selected area intentionally.
//   Named tokens may be an area number, #area, alias/name, logical name, DBF basename/stem,
//   filename, or full path, if those values resolve uniquely to an open area.
//   Named EXPORT does not auto-open tables from disk.
//   CSV is the default format; PIPE uses a pipe delimiter; SDF writes fixed-width rows.
//   A missing extension is added automatically (.csv for CSV, .txt for PIPE, .sdf for SDF).
//   EXPORT writes a header row for CSV and PIPE; SDF writes data records only.
//   SDF WIDTHS (2026-12-31 PT): C, N, F, D and L get the width of the field; I 11,
//   Y 21, B 24 and T 18 places, because their text is longer than the 4 or 8 bytes
//   they take in the record (before that date the rest was cut off). A value that
//   still does not fit refuses the whole export; nothing is cut. IMPORTSQL FILE
//   ... FORMAT SDF reads the file back. Graded by REGRESSION SDF_IMPORT.
//   TEXT IS WRITTEN AS UTF-8 (DQ-0243, 2026-12-22 PT), read in the table's own
//   code page (see CODEPAGE); text that is already UTF-8 is unchanged. SDF keeps
//   the stored bytes, because its columns are counted in bytes.
//   EXPORT honors the active SET FILTER for the exported area.
//   EXPORT reads records in physical table order.
//   EXPORT may report file/write errors and still emit a summary when appropriate.
//   By default a memo field exports its stored value: on an x64 table that is the
//   memo object id, unchanged from earlier releases.
//   MEMO TEXT (opt-in, CSV and PIPE only) writes each memo's text instead. A memo
//   that cannot be read as text (binary object, General/Picture, dBASE .dbt, no
//   memo backend, unreadable object) refuses the whole export, naming the row and
//   field, and no output file is left behind. MEMO TEXT with SDF is refused.
//   JSON writes one array of objects, NDJSON one object per line (AIF-206 M2):
//   keys are the field names, N/F/I/B/Y numbers, L true/false, D "YYYY-MM-DD",
//   C trimmed text, M memo text (JSON implies MEMO TEXT), NULL -> null, a
//   blank number/date/logical -> key left out. Same block reads, same all-or-nothing side file as MEMO TEXT.
//   SQLITE TABLE <name> (AIF-206 M3 S4) writes one table of a SQLite database
//   (created if missing): declared types DDL SCHEMA FROM SQLITE maps back, a
//   plain (not STRICT) table, memo text, blank number/date/logical/datetime and
//   NULL -> SQL NULL, one prepared INSERT per row in one transaction. An
//   existing table is refused unless REPLACE; any refusal leaves the database
//   as it was (new file: side file + rename; existing file: rollback).
//   GEOJSON (one FeatureCollection, RFC 7946) or GEOJSONSEQ (one Feature per
//   line, RS-prefixed, RFC 8142) (AIF-206 M4 G2): one Feature per row; the
//   GEOMETRY field's GeoJSON text is the geometry (whitespace outside strings
//   removed, numbers as written; blank or NULL -> null; text that fails
//   IMPORTSQL's geometry checks refuses the export); the ID field, if named, is the
//   feature id (left out when blank); every other field is a property by the
//   JSON value rules. Same block reads and side file as JSON.
//   BLOB FIELDS (W, DQ-0084 B3, 2026-12-18 PT): CSV and PIPE write a BLOB as
//   RFC 4648 base64 text, JSON and NDJSON as {"base64": "..."} (NULL -> an empty
//   cell / null), SQLITE TABLE as a BLOB column with the same bytes; SDF is
//   refused (fixed widths). A table with a BLOB always writes through the side
//   file. After the count line one check line per BLOB field:
//   EXPORT: BLOB <f>: <n> value(s), <bytes> byte(s), <k> NULL, sha256 <hex>
//   (SHA-256 over the values in row order, each prefixed by its 8-byte
//   big-endian length); IMPORTSQL prints the same line, so the two ends of a
//   move compare. CSV and PIPE have no NULL: a NULL BLOB reads back empty.
//   Graded by REGRESSION BLOB_B3.
//   VCARD [VERSION 3.0|4.0] (AIF-206 M5 V2, src/cli/export_vcard.cpp): a
//   CARDPROP-shaped table (CARD_ID, SEQ, NAME, VALUE; GRP, PARAMS) written as
//   vCard 4.0 (default) or 3.0, one card per CARD_ID in CARD_ID/SEQ order:
//   values escaped, CRLF, folded at 75 octets without splitting a UTF-8
//   character; a card with no FN (3.0: no N) refuses the export; same block
//   reads and side file as JSON.
//   MAP <mapfile> TO <file> [SELECT ...] (2026-12-31 PT, AIF-206, DQ-0419)
//   writes a file for somebody else's program, by the map file that IMPORTSQL
//   MAP reads one with (include/cli/import_map.hpp): their column names and
//   places, days, codes, cents, code page. The rows are the open table, or the
//   answer to the SELECT, which sees the session's own uncommitted changes.
//   Every row is read back by the map before it is written, and one that would
//   come back different refuses the export, naming row and field; so does a
//   value that does not fit its places. CSV, SEMICOLON, TAB, PIPE and SDF lines
//   end with CR LF. A LEFT OUT column is written empty. The file is written
//   whole or not at all, and replaces one of that name. A file name with a
//   space goes in double quotes. Graded by REGRESSION EXPORT_MAP.
//
// risk:
//   reads_table_records: yes
//   writes_files: yes
//   overwrites_output_file: yes if target exists
//   mutates_table_data: no
//   mutates_cursor: current-area form preserves existing cursor behavior;
//                   named-area form uses WorkAreaCursorRestore safety guard
//
// related:
//   DUMP
//   IMPORTSQL
//   LIST
//   COPY TO
//   DDL
//   WORKSPACE
//   WSREPORT
//

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

#include "xbase/table_protect.hpp"
#include "xbase.hpp"
#include "cli/fixed_width_row.hpp"
#include "cli/command_output.hpp"
#include "textio.hpp"
#include "filters/filter_registry.hpp"
#include "cli/workarea_cursor_restore.hpp"
#include "cli/bulk_source.hpp"
#include "cli/memo_display.hpp"
#include "cli/base64.hpp"       // DQ-0084 B3: a BLOB is base64 in a text format
#include "cli/blob_tally.hpp"   // DQ-0084 B3: length + SHA-256 per BLOB field
#include "cli/export_sqlite.hpp"
#include "cli/export_vcard.hpp"
#include "cli/geojson_tree.hpp"
#include "cli/import_map.hpp"
#include "sqlsel_statement.hpp"
#include <nlohmann/json.hpp>
#include "cli/text_show.hpp"   // DQ-0243

using namespace xbase;

namespace {

namespace fs = std::filesystem;

enum class ExportFormat {
    Csv,
    Pipe,
    Sdf,
    Json,     // AIF-206 M2: one array of objects
    Ndjson,   // AIF-206 M2: one object per line (JSON Lines)
    Geojson,  // AIF-206 M4 G2: one FeatureCollection (RFC 7946)
    GeojsonSeq // AIF-206 M4 G2: one Feature per record, RS-prefixed (RFC 8142)
};

// GeoJSON export choices (AIF-206 M4 G2): the memo or text field holding each
// row's geometry as GeoJSON text, and an optional field for the feature id
// (0-based indexes, -1 when not used).
struct GeoExport {
    int geometry = -1;
    int id = -1;
};

extern "C" xbase::XBaseEngine* shell_engine();

struct NamedAreaMatch {
    int slot = -1;
    xbase::DbArea* area = nullptr;
    std::string label;
    std::string matched_by;
};

struct NamedAreaResolveResult {
    bool ok = false;
    bool ambiguous = false;
    std::vector<NamedAreaMatch> matches;
    std::string error;
};

static std::string export_trim(std::string s)
{
    return textio::trim(std::move(s));
}

static std::string export_upper(std::string s)
{
    for (char& ch : s) ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
    return s;
}

static std::string export_lower(std::string s)
{
    for (char& ch : s) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    return s;
}

static bool is_export_usage_request(std::string raw)
{
    std::string t = export_upper(export_trim(std::move(raw)));

    // Some dispatch paths pass the whole raw line ("EXPORT USAGE")
    // instead of only the command tail ("USAGE"). Accept both.
    if (t.rfind("EXPORT ", 0) == 0) {
        t = export_upper(export_trim(t.substr(7)));
    }

    return t == "USAGE" || t == "HELP" || t == "?";
}

static void print_export_usage()
{
    cli::cmdout::print_message(dottalk::helpdata::MessageId::ExportUsageText);
}

static bool ieq_to(const std::string& s) {
    if (s.size() != 2) return false;
    return (s[0] == 'T' || s[0] == 't') && (s[1] == 'O' || s[1] == 'o');
}

static bool has_any_extension(const std::string& path) {
    const std::size_t slash = path.find_last_of("/\\");
    const std::size_t dot = path.find_last_of('.');
    return dot != std::string::npos && (slash == std::string::npos || dot > slash);
}

static void add_default_export_extension(std::string& dest, ExportFormat format) {
    if (has_any_extension(dest)) return;
    switch (format) {
        case ExportFormat::Csv:
            dest += ".csv";
            break;
        case ExportFormat::Pipe:
            dest += ".txt";
            break;
        case ExportFormat::Sdf:
            dest += ".sdf";
            break;
        case ExportFormat::Json:
            dest += ".json";
            break;
        case ExportFormat::Ndjson:
            dest += ".ndjson";
            break;
        case ExportFormat::Geojson:
            dest += ".geojson";
            break;
        case ExportFormat::GeojsonSeq:
            dest += ".geojsons";
            break;
    }
}

static char export_delimiter(ExportFormat format)
{
    return format == ExportFormat::Pipe ? '|' : ',';
}

static void write_delimited_cell(std::ostream& out, const std::string& value, char delimiter)
{
    bool quote = false;
    for (char c : value) {
        if (c == delimiter || c == '"' || c == '\r' || c == '\n') {
            quote = true;
            break;
        }
    }

    if (!quote) {
        out << value;
        return;
    }

    out << '"';
    for (char c : value) {
        if (c == '"') out << "\"\"";
        else out << c;
    }
    out << '"';
}

static void write_delimited_row(std::ostream& out, const std::vector<std::string>& cells, char delimiter)
{
    for (std::size_t i = 0; i < cells.size(); ++i) {
        if (i) out << delimiter;
        write_delimited_cell(out, cells[i], delimiter);
    }
    out << "\n";
}

static bool try_parse_area_number(const std::string& token, int& out)
{
    std::string t = export_trim(token);
    if (t.empty()) return false;
    if (t[0] == '#') t.erase(t.begin());
    if (t.empty()) return false;

    for (char c : t) {
        if (!std::isdigit(static_cast<unsigned char>(c))) return false;
    }

    try {
        out = std::stoi(t);
        return true;
    } catch (...) {
        return false;
    }
}

static bool safe_is_open(xbase::DbArea& area)
{
    try { return area.isOpen(); } catch (...) { return false; }
}

static std::string safe_filename(xbase::DbArea& area)
{
    try { return area.filename(); } catch (...) { return {}; }
}

static std::string safe_name(xbase::DbArea& area)
{
    try { return area.name(); } catch (...) { return {}; }
}

static std::string safe_logical_name(xbase::DbArea& area)
{
    try { return area.logicalName(); } catch (...) { return {}; }
}

static std::string safe_dbf_basename(xbase::DbArea& area)
{
    try { return area.dbfBasename(); } catch (...) { return {}; }
}

static std::string safe_area_label(int slot, xbase::DbArea& area)
{
    const std::string logical = safe_logical_name(area);
    if (!logical.empty()) return logical;
    const std::string name = safe_name(area);
    if (!name.empty()) return name;
    const std::string base = safe_dbf_basename(area);
    if (!base.empty()) return base;
    const std::string filename = safe_filename(area);
    if (!filename.empty()) {
        try { return fs::path(filename).stem().string(); } catch (...) { return filename; }
    }
    return "area " + std::to_string(slot);
}

static void add_candidate(std::vector<std::pair<std::string, std::string>>& out,
                          std::string value,
                          std::string kind)
{
    value = export_trim(std::move(value));
    if (value.empty()) return;
    out.push_back({ export_lower(value), std::move(kind) });
}

static std::vector<std::pair<std::string, std::string>> area_candidates(int slot,
                                                                        xbase::DbArea& area)
{
    std::vector<std::pair<std::string, std::string>> c;
    add_candidate(c, std::to_string(slot), "area number");
    add_candidate(c, "#" + std::to_string(slot), "#area number");

    const std::string filename = safe_filename(area);
    add_candidate(c, safe_name(area), "name/alias");
    add_candidate(c, safe_logical_name(area), "logical name");
    add_candidate(c, safe_dbf_basename(area), "dbf basename");

    if (!filename.empty()) {
        add_candidate(c, filename, "full path");
        try {
            fs::path p(filename);
            add_candidate(c, p.filename().string(), "filename");
            add_candidate(c, p.stem().string(), "filename stem");
        } catch (...) {}
    }

    return c;
}

static NamedAreaResolveResult resolve_open_area_token(const std::string& token)
{
    NamedAreaResolveResult r;
    std::string needle = export_lower(export_trim(token));
    if (needle.empty()) {
        r.error = "empty area token";
        return r;
    }

    auto* eng = shell_engine();
    if (!eng) {
        r.error = "engine not available";
        return r;
    }

    int numeric = -1;
    if (try_parse_area_number(needle, numeric)) {
        if (numeric < 0 || numeric >= xbase::MAX_AREA) {
            r.error = "area out of range: " + std::to_string(numeric);
            return r;
        }
        try {
            xbase::DbArea& area = eng->area(numeric);
            if (!safe_is_open(area)) {
                r.error = "area is not open: " + std::to_string(numeric);
                return r;
            }
            r.matches.push_back({ numeric, &area, safe_area_label(numeric, area), "area number" });
            r.ok = true;
            return r;
        } catch (const std::exception& ex) {
            r.error = ex.what();
            return r;
        } catch (...) {
            r.error = "unable to resolve area number";
            return r;
        }
    }

    for (int slot = 0; slot < xbase::MAX_AREA; ++slot) {
        try {
            xbase::DbArea& area = eng->area(slot);
            if (!safe_is_open(area)) continue;

            for (const auto& cand : area_candidates(slot, area)) {
                if (cand.first == needle) {
                    bool already = false;
                    for (const auto& m : r.matches) {
                        if (m.slot == slot) { already = true; break; }
                    }
                    if (!already) {
                        r.matches.push_back({ slot, &area, safe_area_label(slot, area), cand.second });
                    }
                    break;
                }
            }
        } catch (...) {}
    }

    if (r.matches.empty()) {
        r.error = "no open area matches '" + token + "'";
        return r;
    }

    if (r.matches.size() > 1) {
        r.ambiguous = true;
        r.error = "ambiguous area token '" + token + "'";
        return r;
    }

    r.ok = true;
    return r;
}

static void print_ambiguous_export_token(const std::string& token,
                                         const NamedAreaResolveResult& r)
{
    std::string matches;
    if (!r.matches.empty()) {
        matches = ": ";
        for (std::size_t i = 0; i < r.matches.size(); ++i) {
            if (i) matches += ", ";
            matches += "area " + std::to_string(r.matches[i].slot) + " " + r.matches[i].label;
        }
    }
    cli::cmdout::print_prefixed_message(
        "EXPORT", dottalk::helpdata::MessageId::ExportAmbiguousTokenText,
        {{"token", token}, {"matches", matches}});
}

// JSON / NDJSON ROWS (AIF-206 M2, 2026-12-16 PT; owner card "Engine
// EXPORT/IMPORT JSON"). One object per row, keys = the field names (long x64
// names), in field order. Types follow RFC 8259: N F I B Y are JSON numbers,
// L is true/false, D is an ISO "YYYY-MM-DD" string, C is its text without the
// pad spaces, M is the memo's TEXT (always: a memo object id means nothing
// outside this table, so JSON implies MEMO TEXT, strict). null means NULL
// (the field's NULL flag is set). A BLANK N/F/I/B/Y, D or L is left out of the
// object: JSON has no blank number or date, and IMPORTSQL FILE ... FORMAT JSON
// reads a missing key as blank and null as NULL, so both round-trip. Text must be valid
// UTF-8 or the export is refused, row and field named, nothing written.
static bool is_geojson_format(ExportFormat f)
{
    return f == ExportFormat::Geojson || f == ExportFormat::GeojsonSeq;
}

static bool is_json_format(ExportFormat f)
{
    return f == ExportFormat::Json || f == ExportFormat::Ndjson || is_geojson_format(f);
}

static const char* json_format_label(ExportFormat f)
{
    switch (f) {
        case ExportFormat::Json: return "JSON";
        case ExportFormat::Ndjson: return "NDJSON";
        case ExportFormat::Geojson: return "GEOJSON";
        case ExportFormat::GeojsonSeq: return "GEOJSONSEQ";
        default: return "MEMO TEXT";
    }
}

// GEOMETRY CELL (AIF-206 M4 G2, rulings G-a, G-d, G-e). The stored text is
// written compact (so a pretty-printed geometry still fits one GeoJSONSeq
// line) with every number kept as written. It must pass the same checks
// IMPORTSQL FORMAT GEOJSON applies (cli/geojson_tree.hpp: the seven RFC 7946
// types, 2 or 3 numbers per position, closed rings of >= 4 positions, no
// extra members); anything else refuses the export, row and field named.
// A blank cell or an x64 NULL is "geometry": null.
static bool geometry_json_text(const std::string& raw, bool is_null, std::string& out, std::string& why)
{
    const std::string trimmed = textio::trim(raw);
    if (is_null || trimmed.empty()) { out = "null"; return true; }
    // The same tree and checks IMPORTSQL FORMAT GEOJSON uses (cli/geojson_tree.hpp),
    // so every geometry written here re-seeds through G1.
    return cli_geojson::geometry_text_ok(trimmed, out, why);
}

static bool json_number_text(std::string t, std::string& out)
{
    t = textio::trim(t);
    if (!t.empty() && t[0] == '+') t.erase(0, 1);
    bool neg = false;
    if (!t.empty() && t[0] == '-') { neg = true; t.erase(0, 1); }
    if (!t.empty() && t[0] == '.') t.insert(0, "0");
    std::size_t i = 0;
    while (i + 1 < t.size() && t[i] == '0' && std::isdigit(static_cast<unsigned char>(t[i + 1]))) ++i;
    t.erase(0, i);
    // JSON number grammar: int [frac] [exp]
    std::size_t p = 0;
    auto digits = [&]() { std::size_t s0 = p; while (p < t.size() && std::isdigit(static_cast<unsigned char>(t[p]))) ++p; return p > s0; };
    if (!digits()) return false;
    if (p < t.size() && t[p] == '.') { ++p; if (!digits()) return false; }
    if (p < t.size() && (t[p] == 'e' || t[p] == 'E')) {
        ++p;
        if (p < t.size() && (t[p] == '+' || t[p] == '-')) ++p;
        if (!digits()) return false;
    }
    if (p != t.size()) return false;
    out = (neg ? "-" : "") + t;
    return true;
}

static bool json_value_text(const xbase::FieldDef& f, const std::string& raw, bool is_null,
                            std::string& out, std::string& why)
{
    const char t = static_cast<char>(std::toupper(static_cast<unsigned char>(f.type)));
    if (is_null) { out = "null"; return true; }
    const std::string trimmed = textio::trim(raw);
    try {
        switch (t) {
        case 'N': case 'F': case 'I': case 'B': case 'Y':
            if (trimmed.empty()) { out.clear(); return true; }   // blank: key left out
            if (!json_number_text(trimmed, out)) { why = "'" + trimmed + "' is not a number"; return false; }
            return true;
        case 'L': {
            const char c = trimmed.empty() ? ' ' : static_cast<char>(std::toupper(static_cast<unsigned char>(trimmed[0])));
            if (c == 'T' || c == 'Y') { out = "true"; return true; }
            if (c == 'F' || c == 'N') { out = "false"; return true; }
            out.clear();                                        // blank: key left out
            return true;
        }
        case 'D':
            if (trimmed.empty()) { out.clear(); return true; }   // blank: key left out
            if (trimmed.size() == 8) {
                out = nlohmann::json(trimmed.substr(0, 4) + "-" + trimmed.substr(4, 2) + "-" +
                                     trimmed.substr(6, 2)).dump();
                return true;
            }
            why = "'" + trimmed + "' is not a date";
            return false;
        case 'M':
            out = nlohmann::json(raw).dump(-1, ' ', false, nlohmann::json::error_handler_t::strict);
            return true;
        default: {
            std::string text = raw;
            while (!text.empty() && text.back() == ' ') text.pop_back();
            out = nlohmann::json(text).dump(-1, ' ', false, nlohmann::json::error_handler_t::strict);
            return true;
        }
        }
    } catch (const std::exception&) {
        why = "the text is not valid UTF-8";
        return false;
    }
}

static void write_geo_row(std::ostream& out, const std::vector<xbase::FieldDef>& fields,
                          const std::vector<std::string>& values, bool first, ExportFormat format,
                          const GeoExport& geo)
{
    if (format == ExportFormat::Geojson) out << (first ? "" : ",\n");
    else out << '\x1e';                                // RFC 8142 record separator
    out << "{\"type\":\"Feature\"";
    if (geo.id >= 0 && !values[static_cast<std::size_t>(geo.id)].empty() &&
        values[static_cast<std::size_t>(geo.id)] != "null" &&
        values[static_cast<std::size_t>(geo.id)] != "\"\"")      // a blank id is left out
        out << ",\"id\":" << values[static_cast<std::size_t>(geo.id)];
    out << ",\"properties\":{";
    bool any = false;
    for (std::size_t i = 0; i < fields.size(); ++i) {
        if (static_cast<int>(i) == geo.geometry || static_cast<int>(i) == geo.id) continue;
        if (values[i].empty()) continue;                 // a blank value is left out
        if (any) out << ',';
        any = true;
        out << nlohmann::json(std::string(fields[i].name)).dump() << ':' << values[i];
    }
    out << "},\"geometry\":" << values[static_cast<std::size_t>(geo.geometry)] << '}';
    if (format == ExportFormat::GeojsonSeq) out << '\n';
}

static void write_json_row(std::ostream& out, const std::vector<xbase::FieldDef>& fields,
                           const std::vector<std::string>& values, bool first, ExportFormat format)
{
    if (format == ExportFormat::Json) out << (first ? "" : ",\n");
    out << '{';
    bool any = false;
    for (std::size_t i = 0; i < fields.size(); ++i) {
        if (values[i].empty()) continue;                 // a blank value is left out
        if (any) out << ',';
        any = true;
        out << nlohmann::json(std::string(fields[i].name)).dump() << ':' << values[i];
    }
    out << '}';
    if (format == ExportFormat::Ndjson) out << '\n';
}

// BLOB cell (DQ-0084 B3, ruling B-m). A BLOB's bytes leave a text format as
// base64 (RFC 4648), never raw: a plain cell in CSV, PIPE and TAB, and
// {"base64": "..."} in JSON and NDJSON (null for NULL). A NULL BLOB is an empty
// cell in a delimited file (as a blank value is). The tally records length and
// SHA-256 for the check line.
static bool blob_cell(xbase::DbArea& area, int field1, bool is_null, bool json,
                      std::string& cell, cli_blob::BlobTally& tally, std::string& reason)
{
    if (is_null) {
        tally.add_null(static_cast<std::size_t>(field1 - 1));
        cell = json ? "null" : std::string();
        return true;
    }
    std::string bytes;
    bool ok = true;
    std::string why;
    cli_memo::x64_blob_bytes(area, field1, cell, bytes, &ok, &why);
    if (!ok) {
        reason = "the BLOB could not be read" + (why.empty() ? std::string() : ": " + why);
        return false;
    }
    tally.add(static_cast<std::size_t>(field1 - 1), bytes);
    const std::string b64 = cli_base64::encode(bytes);
    cell = json ? "{\"base64\":\"" + b64 + "\"}" : b64;
    return true;
}

// MEMO TEXT cell (opt-in, 2026-12-15). Non-memo fields pass through unchanged;
// a memo becomes its text or a refusal. The default path never calls this.
static bool memo_text_cell(xbase::DbArea& area,
                           int field1,
                           std::string& cell,
                           std::string& reason)
{
    std::string text;
    switch (cli_memo::read_memo_text_strict(area, field1, cell, text, reason)) {
        case cli_memo::MemoTextAnswer::NotMemo:
            return true;
        case cli_memo::MemoTextAnswer::Text:
            cell = std::move(text);
            return true;
        case cli_memo::MemoTextAnswer::Refused:
            return false;
    }
    return false;
}

// Text leaves in UTF-8, read in the table's own code page (DQ-0243). Without
// MEMO TEXT a memo cell is its stored pointer or object id and stays as it is.
static std::string exported_text(const xbase::DbArea& area, int field1, bool memo_text,
                                 std::string value)
{
    return memo_text ? xbase::codepage::field_text(area, field1, std::move(value))
                     : cli::shown_field(area, field1, std::move(value));
}

static bool export_area_to_file(xbase::DbArea& area,
                                std::string dest,
                                ExportFormat format,
                                bool restore_cursors,
                                bool memo_text = false,
                                const GeoExport& geo = GeoExport{})
{
    add_default_export_extension(dest, format);
    if (is_json_format(format)) memo_text = true;   // JSON implies MEMO TEXT (AIF-206)

    if (memo_text && format == ExportFormat::Sdf) {
        cli::cmdout::print_prefixed_message(
            "EXPORT", dottalk::helpdata::MessageId::ExportErrorDetailText,
            {{"detail", "MEMO TEXT is for CSV and PIPE; SDF has fixed widths and cannot hold memo text. Nothing was exported."}});
        return false;
    }
    // DQ-0084 B3: a table with a BLOB field writes its bytes as base64, and
    // like MEMO TEXT through a side file, so a refusal leaves no partial file.
    // SDF has fixed widths and cannot hold them.
    bool has_blob = false;
    std::string blob_name;
    for (const auto& f : area.fields())
        if (std::toupper(static_cast<unsigned char>(f.type)) == 'W') { has_blob = true; blob_name = textio::trim(f.name); break; }
    if (has_blob && format == ExportFormat::Sdf) {
        cli::cmdout::print_prefixed_message(
            "EXPORT", dottalk::helpdata::MessageId::ExportErrorDetailText,
            {{"detail", "field " + blob_name + " is a BLOB; SDF has fixed widths and cannot hold its bytes "
                        "(CSV, PIPE, JSON and NDJSON write them as base64). Nothing was exported."}});
        return false;
    }
    cli_blob::BlobTally blobTally;
    const bool side_file = memo_text || has_blob || format == ExportFormat::Sdf;

    // MEMO TEXT writes to a side file and renames it into place only when every
    // memo was read, so a refusal leaves no partial file (and leaves an existing
    // file at dest untouched). The default path writes dest directly, as before.
    const std::string final_dest = dest;
    if (std::string why; !xbase::protect::may_overwrite(final_dest, why)) {
        cli::cmdout::print_line("EXPORT: refused -- " + why);
        return false;
    }
    if (side_file) dest = final_dest + ".exporting";

    std::unique_ptr<dottalk::tupleaugment::WorkAreaCursorRestore> restore_guard;
    if (restore_cursors) {
        restore_guard = std::make_unique<dottalk::tupleaugment::WorkAreaCursorRestore>();
    }

    std::ofstream out(dest, std::ios::binary);
    if (!out) {
        cli::cmdout::print_message(
            dottalk::helpdata::MessageId::ExportUnableToOpenText, {{"dest", dest}});
        return false;
    }

    const auto& fields = area.fields();

    if (format == ExportFormat::Json) out << "[\n";
    if (format == ExportFormat::Geojson) out << "{\"type\":\"FeatureCollection\",\"features\":[\n";
    if (format != ExportFormat::Sdf && !is_json_format(format)) {
        std::vector<std::string> header;
        header.reserve(fields.size());
        for (const auto& f : fields) header.push_back(f.name);
        write_delimited_row(out, header, export_delimiter(format));
    }

    std::size_t exported = 0;
    std::string refusal;
    std::uint64_t refusal_row = 0;
    std::string refusal_field;

    // BLOCK READS for the common case (bulk-write lane PR 3b): CSV or PIPE
    // with no SET FILTER and SET DELETED OFF reads the table through the
    // shared block reader (cli/bulk_source.hpp) and decodes each value from
    // the record buffer. SDF and any filtered view keep the per-row loop
    // below, because they need the fully decoded row. DOTTALK_BULK=0 makes
    // the reader go row by row; the file written is the same either way.
    if (format != ExportFormat::Sdf && !filter::view_is_filtered(&area)) {
        cli::bulk::RowSource src(area);
        std::vector<std::string> row;
        while (src.next()) {
            row.clear();
            row.reserve(fields.size());
            for (std::size_t i = 0; i < fields.size(); ++i) {
                row.push_back(area.decodeFieldFromBuffer(static_cast<int>(i + 1)));
                if (std::toupper(static_cast<unsigned char>(fields[i].type)) == 'W') {
                    if (!blob_cell(area, static_cast<int>(i + 1),
                                   area.fieldIsNullFromBuffer(static_cast<int>(i + 1)),
                                   is_json_format(format), row.back(), blobTally, refusal)) {
                        refusal_row = static_cast<std::uint64_t>(exported + 1);
                        refusal_field = fields[i].name;
                        break;
                    }
                    continue;
                }
                if (memo_text && !memo_text_cell(area, static_cast<int>(i + 1), row.back(), refusal)) {
                    refusal_row = static_cast<std::uint64_t>(exported + 1);
                    refusal_field = fields[i].name;
                    break;
                }
                row.back() = exported_text(area, static_cast<int>(i + 1), memo_text, std::move(row.back()));
                if (is_json_format(format) &&
                    !(static_cast<int>(i) == geo.geometry
                          ? geometry_json_text(row.back(),
                                               area.fieldIsNullFromBuffer(static_cast<int>(i + 1)),
                                               row.back(), refusal)
                          : json_value_text(fields[i], row.back(),
                                            area.fieldIsNullFromBuffer(static_cast<int>(i + 1)),
                                            row.back(), refusal))) {
                    refusal_row = static_cast<std::uint64_t>(exported + 1);
                    refusal_field = fields[i].name;
                    break;
                }
            }
            if (!refusal.empty()) break;
            if (is_geojson_format(format)) write_geo_row(out, fields, row, exported == 0, format, geo);
            else if (is_json_format(format)) write_json_row(out, fields, row, exported == 0, format);
            else write_delimited_row(out, row, export_delimiter(format));
            ++exported;
        }
        src.finish();
    } else {
    // ONE READ PER ROW, 64-BIT RECORD NUMBERS (bulk-write lane, 2026-12-15).
    // gotoRec64() already ends in readCurrent(), so the extra readCurrent()
    // that stood here read every row twice; and the int recCount()/gotoRec()
    // pair stopped at INT32_MAX on an x64 table.
    const std::uint64_t nrecs = area.recCount64();

    for (std::uint64_t recno = 1; recno <= nrecs; ++recno) {
        try {
            if (!area.gotoRec64(recno)) continue;
        } catch (...) {
            continue;
        }

        // Honor persistent SET FILTER. Null FOR AST means no additional ad-hoc predicate.
        if (!filter::visible(&area, nullptr)) continue;

        if (format == ExportFormat::Sdf) {
            std::string line;
            int over = 0;
            if (!cli::fixed_width::build_sdf_row(area, line, over)) {
                refusal = "the value needs more places than SDF gives this field";
                refusal_row = recno;
                refusal_field = fields[static_cast<std::size_t>(over - 1)].name;
                break;
            }
            out << line << "\n";
        } else {
            std::vector<std::string> row;
            row.reserve(fields.size());
            for (std::size_t i = 0; i < fields.size(); ++i) {
                row.push_back(area.get(static_cast<int>(i + 1)));
                if (std::toupper(static_cast<unsigned char>(fields[i].type)) == 'W') {
                    if (!blob_cell(area, static_cast<int>(i + 1),
                                   area.fieldIsNull(static_cast<int>(i + 1)),
                                   is_json_format(format), row.back(), blobTally, refusal)) {
                        refusal_row = recno;
                        refusal_field = fields[i].name;
                        break;
                    }
                    continue;
                }
                if (memo_text && !memo_text_cell(area, static_cast<int>(i + 1), row.back(), refusal)) {
                    refusal_row = recno;
                    refusal_field = fields[i].name;
                    break;
                }
                row.back() = exported_text(area, static_cast<int>(i + 1), memo_text, std::move(row.back()));
                if (is_json_format(format) &&
                    !(static_cast<int>(i) == geo.geometry
                          ? geometry_json_text(row.back(), area.fieldIsNull(static_cast<int>(i + 1)),
                                               row.back(), refusal)
                          : json_value_text(fields[i], row.back(),
                                            area.fieldIsNull(static_cast<int>(i + 1)),
                                            row.back(), refusal))) {
                    refusal_row = recno;
                    refusal_field = fields[i].name;
                    break;
                }
            }
            if (!refusal.empty()) break;
            if (is_geojson_format(format)) write_geo_row(out, fields, row, exported == 0, format, geo);
            else if (is_json_format(format)) write_json_row(out, fields, row, exported == 0, format);
            else write_delimited_row(out, row, export_delimiter(format));
        }
        ++exported;
    }
    }

    if (format == ExportFormat::Json && refusal.empty())
        out << (exported ? "\n]\n" : "]\n");
    if (format == ExportFormat::Geojson && refusal.empty())
        out << (exported ? "\n]}\n" : "]}\n");

    if (side_file) {
        out.close();
        std::error_code ec;
        if (!refusal.empty() || !out) {
            fs::remove(dest, ec);
            if (restore_guard) {
                std::string restore_error;
                (void)restore_guard->restore(restore_error);
            }
            const std::string detail = !refusal.empty()
                ? std::string(memo_text ? json_format_label(format) : format == ExportFormat::Sdf ? "SDF" : "BLOB") +
                  " refused at row " + std::to_string(refusal_row) +
                  ", field " + textio::trim(refusal_field) + ": " + refusal +
                  ". Nothing was exported."
                : "could not write " + dest + ". Nothing was exported.";
            cli::cmdout::print_prefixed_message(
                "EXPORT", dottalk::helpdata::MessageId::ExportErrorDetailText,
                {{"detail", detail}});
            return false;
        }
        fs::rename(dest, final_dest, ec);
        if (ec) {
            fs::remove(final_dest, ec);
            ec.clear();
            fs::rename(dest, final_dest, ec);
        }
        if (ec) {
            fs::remove(dest, ec);
            cli::cmdout::print_prefixed_message(
                "EXPORT", dottalk::helpdata::MessageId::ExportErrorDetailText,
                {{"detail", "could not move the export into place at " + final_dest + ". Nothing was exported."}});
            return false;
        }
        dest = final_dest;
    }

    if (!out) {
        cli::cmdout::print_prefixed_message(
            "ERROR", dottalk::helpdata::MessageId::ExportWriteFailedText, {{"dest", dest}});
    }

    if (restore_guard) {
        std::string restore_error;
        if (!restore_guard->restore(restore_error)) {
            cli::cmdout::print_prefixed_message(
                "WARNING", dottalk::helpdata::MessageId::ExportCursorRestoreWarningText,
                {{"detail", restore_error}});
        }
    }

    cli::cmdout::print_message(
        dottalk::helpdata::MessageId::ExportedCountText,
        {{"count", std::to_string(exported)}, {"dest", dest}});
    {
        std::ostringstream lines;
        blobTally.print("EXPORT", [&](std::size_t k) { return textio::trim(fields[k].name); }, lines);
        std::istringstream in(lines.str());
        for (std::string ln; std::getline(in, ln);) cli::cmdout::print_line(ln);
    }
    return true;
}

// EXPORT MAP <mapfile> TO <file> [SELECT ...]. The question goes to SQLSEL; the
// map turns each row and proves it; this lays out the lines.
static void export_by_map(xbase::DbArea& area, const std::string& mapfile, const std::string& dest, std::string select)
{
    using cli::import_map::Map;
    auto refuse = [](const std::string& why) {
        cli::cmdout::print_prefixed_message("EXPORT", dottalk::helpdata::MessageId::ExportErrorDetailText,
                                            {{"detail", "MAP refused: " + why + ". Nothing was exported."}});
    };
    const bool whole = select.empty();
    if (whole) {
        if (!area.isOpen()) {
            cli::cmdout::print_message(dottalk::helpdata::MessageId::ExportNoFileOpenText);
            return;
        }
        // A SELECT does not look at SET FILTER, and dropping it in silence would write rows the person hid.
        if (filter::has_active_filter(&area)) { refuse("SET FILTER is on. Write what it says as SELECT ... WHERE"); return; }
        select = "SELECT * FROM " + safe_logical_name(area);
    }
    sqlsel::QueryResult rows;
    if (!sqlsel::select_rows(select, rows)) { refuse("the SELECT gave no answer"); return; }

    std::vector<cli::import_map::Field> fields;
    std::vector<std::string> names;
    std::vector<char> types;
    for (const auto& c : rows.columns) {
        const char t = static_cast<char>(std::toupper(static_cast<unsigned char>(c.ftype)));
        names.push_back(export_upper(textio::trim(c.name)));
        types.push_back(t);
        if (t == 'W') { refuse(names.back() + " is a BLOB, which has no place in such a file"); return; }
        // B: a number of any length, for the comparison after reading it back.
        const bool number = t == 'N' || t == 'F' || t == 'I' || t == 'B' || t == 'Y';
        fields.push_back({names.back(), number ? 'B' : t == ' ' ? 'C' : t, 38, true});
    }
    Map map;
    map.subject = whole ? "the table" : "the answer";
    std::string why, unused;
    std::vector<Map::Place> places;
    if (!map.load(mapfile, std::move(fields), why)) { refuse(why); return; }
    if (map.delim == 'Q') { refuse("a map file writes no SQLite. EXPORT ... SQLITE TABLE does"); return; }
    if (!map.bind_out(names, places, unused, why)) { refuse(why); return; }

    const bool json = map.delim == 'J' || map.delim == 'N';
    const bool quoted = map.delim == ',' || map.delim == ';';
    std::string made;
    auto line_out = [&](const std::vector<std::string>& cells) -> bool {
        std::ostringstream line;
        std::string sdf(map.delim == 'D' ? places.back().last : 0, ' ');
        for (std::size_t i = 0; i < cells.size(); ++i) {
            const Map::Place& p = places[i];
            std::string cell;
            if (map.page() == xbase::codepage::kUtf8) cell = cells[i];
            else if (!xbase::codepage::encode(map.page(), cells[i], cell)) {
                why = p.name + ": " + xbase::codepage::label(map.page()) + " has no letter for something in '" + cells[i].substr(0, 60) + "'";
                return false;
            }
            if (map.delim == 'D') {
                const std::size_t wide = p.last - p.first;
                if (cell.size() > wide) { why = p.name + " has " + std::to_string(wide) + " places, and '" + cells[i].substr(0, 60) + "' needs " + std::to_string(cell.size()); return false; }
                if (cell.find_first_of("\r\n") != std::string::npos) { why = p.name + " holds a line break"; return false; }
                if (p.zeros && !cell.empty() && cell.find_first_not_of("0123456789-") == std::string::npos)
                    cell.insert(cell[0] == '-' ? 1 : 0, wide - cell.size(), '0');
                sdf.replace(p.right ? p.last - cell.size() : p.first, cell.size(), cell);
                continue;
            }
            if (i) line << map.delim;
            if (quoted) {
                if (cells.size() == 1 && cell.empty()) line << "\"\"";   // an empty line would be no row
                else write_delimited_cell(line, cell, map.delim);
            }
            else if (cell.find_first_of(std::string("\r\n") + map.delim) != std::string::npos) {
                why = p.name + ": '" + cells[i].substr(0, 60) + "' holds a line break or the separator, and such a file has no quotes. SEMICOLON and CSV do";
                return false;
            }
            else line << cell;
        }
        made += (map.delim == 'D' ? sdf : line.str()) + "\r\n";
        return true;
    };
    if (!json && map.delim != 'D' && map.header) {
        std::vector<std::string> heads;
        for (const auto& p : places) heads.push_back(p.name);
        if (!line_out(heads)) { refuse("the line of names, " + why); return; }
    }
    if (map.delim == 'J') made += "[\n";
    for (std::size_t r = 0; r < rows.rows.size(); ++r) {
        const auto& row = rows.rows[r];
        std::vector<Map::Ours> ours;
        for (std::size_t i = 0; i < names.size(); ++i)
            ours.push_back({row.values[i], types[i], row.cell_kind(i) != dottalk::TupleCellKind::Present});
        std::vector<std::string> cells;
        if (!map.theirs(ours, r + 1, cells, why)) { refuse(why); return; }
        if (!json) {
            if (!line_out(cells)) { refuse("row " + std::to_string(r + 1) + ", " + why); return; }
            continue;
        }
        if (map.delim == 'J' && r) made += ",\n";
        made += "{";
        for (std::size_t i = 0; i < cells.size(); ++i) {
            std::string v;
            if (cells[i].empty()) v = "null";
            else if (!(places[i].right && json_number_text(cells[i], v))) {
                try { v = nlohmann::json(cells[i]).dump(-1, ' ', false, nlohmann::json::error_handler_t::strict); }
                catch (const std::exception&) { refuse("row " + std::to_string(r + 1) + ", " + places[i].name + ": the text is not valid UTF-8"); return; }
            }
            made += (i ? "," : "") + nlohmann::json(places[i].name).dump() + ":" + v;
        }
        made += map.delim == 'N' ? "}\n" : "}";
    }
    if (map.delim == 'J') made += rows.rows.empty() ? "]\n" : "\n]\n";

    if (std::string why; !xbase::protect::may_overwrite(dest, why)) { refuse(why); return; }
    const std::string side = dest + ".exporting";
    std::error_code ec;
    {
        std::ofstream out(side, std::ios::binary);
        out << made;
        out.close();
        if (!out) { fs::remove(side, ec); refuse("could not write " + dest); return; }
    }
    fs::rename(side, dest, ec);
    if (ec) { fs::remove(side, ec); refuse("could not move the file into place at " + dest); return; }
    for (const std::string& l : map.report(std::string(1, '\x01'), " -> ")) cli::cmdout::print_line("  " + l);
    if (!unused.empty()) cli::cmdout::print_line("  Not written, the map file does not name: " + unused);
    if (map.asks_totals()) cli::cmdout::print_line("  ROWS and TOTALS in the map file are for a file that comes in. They were not asked here.");
    cli::cmdout::print_message(dottalk::helpdata::MessageId::ExportedCountText, {{"count", std::to_string(rows.rows.size())}, {"dest", dest}});
}

} // namespace

void cmd_EXPORT(DbArea& a, std::istringstream& iss) {
    const std::string raw_args = iss.str();
    if (is_export_usage_request(raw_args)) {
        print_export_usage();
        return;
    }

    // EXPORT MAP <mapfile> TO <file> [SELECT ...]. EXPORT MAP TO <file> is still an area called MAP.
    {
        std::istringstream words(raw_args);
        std::string first, mapfile, to, dest, rest;
        words >> first >> std::quoted(mapfile, '"', '\0') >> to >> std::quoted(dest, '"', '\0');
        if (export_upper(first) == "EXPORT") {       // the line may still hold the command
            words.clear();
            words.str(raw_args.substr(raw_args.find(first) + first.size()));
            words >> first >> std::quoted(mapfile, '"', '\0') >> to >> std::quoted(dest, '"', '\0');
        }
        if (export_upper(first) == "MAP" && !ieq_to(mapfile)) {
            std::getline(words, rest);
            rest = textio::trim(rest);
            while (!rest.empty() && (rest.back() == ';' || rest.back() == ' ')) rest.pop_back();
            const std::string verb = export_upper(rest.substr(0, rest.find_first_of(" \t(")));
            if (!ieq_to(to) || dest.empty() || (!rest.empty() && verb != "SELECT" && verb != "WITH")) {
                cli::cmdout::print_prefixed_message("EXPORT", dottalk::helpdata::MessageId::ExportErrorDetailText,
                    {{"detail", "expected EXPORT MAP <mapfile> TO <file> [SELECT ...]. Nothing was exported."}});
                return;
            }
            export_by_map(a, mapfile, dest, rest);
            return;
        }
    }

    // Accepted forms:
    //   EXPORT <file> [CSV|PIPE|SDF]
    //   EXPORT TO <file> [CSV|PIPE|SDF]
    //   EXPORT <open-area-token> TO <file> [CSV|PIPE|SDF]
    //
    // Canary fix: "EXPORT TO tmp\\x PIPE" must not treat literal TO as
    // the filename. Parse optional TO and format keywords before selecting dest.
    std::vector<std::string> toks;
    for (std::string t; iss >> t; ) toks.push_back(t);

    // SQLITE TABLE <t> [REPLACE] (AIF-206 M3 step S4): the file is a SQLite
    // database and <t> the table to write. TYPE before SQLITE is accepted
    // (the plan's spelling). Memo fields always export their text.
    bool sqlite_out = false;
    bool sqlite_replace = false;
    std::string sqlite_table;
    {
        std::vector<std::string> t2 = toks;
        bool rep = false;
        if (!t2.empty() && export_upper(t2.back()) == "REPLACE") { rep = true; t2.pop_back(); }
        if (t2.size() >= 3 && export_upper(t2[t2.size() - 2]) == "TABLE" &&
            export_upper(t2[t2.size() - 3]) == "SQLITE") {
            sqlite_table = t2.back();
            if (sqlite_table.size() >= 2 &&
                (sqlite_table.front() == '"' || sqlite_table.front() == '\'') &&
                sqlite_table.back() == sqlite_table.front())
                sqlite_table = sqlite_table.substr(1, sqlite_table.size() - 2);
            t2.resize(t2.size() - 3);
            if (!t2.empty() && export_upper(t2.back()) == "TYPE") t2.pop_back();
            toks = std::move(t2);
            sqlite_out = true;
            sqlite_replace = rep;
        } else if (!t2.empty() && export_upper(t2.back()) == "SQLITE") {
            cli::cmdout::print_prefixed_message(
                "EXPORT", dottalk::helpdata::MessageId::ExportErrorDetailText,
                {{"detail", "SQLITE needs a table: EXPORT [TO] <db> SQLITE TABLE <name> [REPLACE]. Nothing was exported."}});
            return;
        }
    }
    // GEOJSON|GEOJSONSEQ GEOMETRY <field> [ID <field>] (AIF-206 M4 G2): the
    // format word, then the geometry field (required) and the id field
    // (optional), in either order. Field names are checked against the area
    // being exported, before any file is opened.
    bool geo_out = false;
    ExportFormat geo_format = ExportFormat::Geojson;
    std::string geo_geometry_name, geo_id_name;
    for (std::size_t k = 0; k < toks.size(); ++k) {
        const std::string u = export_upper(toks[k]);
        if (u != "GEOJSON" && u != "GEOJSONSEQ" && u != "GEOJSONL") continue;
        geo_out = true;
        geo_format = (u == "GEOJSON") ? ExportFormat::Geojson : ExportFormat::GeojsonSeq;
        std::size_t j = k + 1;
        bool bad = false;
        while (j < toks.size()) {
            const std::string kw = export_upper(toks[j]);
            if ((kw == "GEOMETRY" || kw == "ID") && j + 1 < toks.size()) {
                (kw == "GEOMETRY" ? geo_geometry_name : geo_id_name) = toks[j + 1];
                j += 2;
            } else {
                bad = true;
                break;
            }
        }
        if (bad || geo_geometry_name.empty()) {
            cli::cmdout::print_prefixed_message(
                "EXPORT", dottalk::helpdata::MessageId::ExportErrorDetailText,
                {{"detail", "GeoJSON needs the geometry field: EXPORT [TO] <file> GEOJSON|GEOJSONSEQ GEOMETRY <field> [ID <field>]. Nothing was exported."}});
            return;
        }
        toks.resize(k);
        break;
    }
    // VCARD [VERSION 3.0|4.0] (AIF-206 M5 V2): a CARDPROP-shaped table out as
    // vCards (src/cli/export_vcard.cpp). VERSION defaults to 4.0 (ruling V-b).
    bool vcard_out = false;
    std::string vcard_version = "4.0";
    for (std::size_t k = 0; k < toks.size(); ++k) {
        const std::string u = export_upper(toks[k]);
        if (u != "VCARD" && u != "VCF") continue;
        vcard_out = true;
        if (k + 1 < toks.size()) {
            if (k + 3 == toks.size() && export_upper(toks[k + 1]) == "VERSION") {
                vcard_version = toks[k + 2];
            } else {
                cli::cmdout::print_prefixed_message(
                    "EXPORT", dottalk::helpdata::MessageId::ExportErrorDetailText,
                    {{"detail", "expected EXPORT [TO] <file> VCARD [VERSION 3.0|4.0]. Nothing was exported."}});
                return;
            }
        }
        toks.resize(k);
        break;
    }
    auto resolve_geo = [&](xbase::DbArea& area, GeoExport& geo) -> bool {
        const auto& fields = area.fields();
        auto find = [&](const std::string& name) -> int {
            const std::string u = export_upper(name);
            for (std::size_t i = 0; i < fields.size(); ++i)
                if (export_upper(textio::trim(fields[i].name)) == u) return static_cast<int>(i);
            return -1;
        };
        std::string why;
        geo.geometry = find(geo_geometry_name);
        if (geo.geometry < 0) {
            why = "GEOMETRY field '" + geo_geometry_name + "' is not a field of this table";
        } else {
            const char t = static_cast<char>(std::toupper(static_cast<unsigned char>(fields[static_cast<std::size_t>(geo.geometry)].type)));
            if (t != 'M' && t != 'C' && t != 'V')
                why = "GEOMETRY field '" + geo_geometry_name + "' must be a memo or text field holding GeoJSON text";
        }
        if (why.empty() && !geo_id_name.empty()) {
            geo.id = find(geo_id_name);
            if (geo.id < 0) {
                why = "ID field '" + geo_id_name + "' is not a field of this table";
            } else if (geo.id == geo.geometry) {
                why = "the ID field and the GEOMETRY field are the same field";
            } else {
                const char t = static_cast<char>(std::toupper(static_cast<unsigned char>(fields[static_cast<std::size_t>(geo.id)].type)));
                if (std::string("CVNFIBY").find(t) == std::string::npos)
                    why = "ID field '" + geo_id_name + "' must be a text or number field (a GeoJSON id is a string or a number)";
            }
        }
        if (!why.empty()) {
            cli::cmdout::print_prefixed_message(
                "EXPORT", dottalk::helpdata::MessageId::ExportErrorDetailText,
                {{"detail", why + ". Nothing was exported."}});
            return false;
        }
        return true;
    };
    auto run_export = [&](xbase::DbArea& area, const std::string& dest, ExportFormat format,
                          bool restore, bool memo) {
        if (sqlite_out) (void)cli_export::export_area_to_sqlite(area, dest, sqlite_table, sqlite_replace, restore);
        else if (vcard_out) (void)cli_export::export_area_to_vcard(area, dest, vcard_version, restore);
        else if (geo_out) {
            GeoExport geo;
            if (!resolve_geo(area, geo)) return;
            (void)export_area_to_file(area, dest, geo_format, restore, true, geo);
        }
        else (void)export_area_to_file(area, dest, format, restore, memo);
    };

    // MEMO TEXT (opt-in) may come before or after the format keyword.
    bool memo_text = false;
    auto take_memo_text = [&]() {
        if (toks.size() >= 2 && export_upper(toks[toks.size() - 2]) == "MEMO" &&
            export_upper(toks.back()) == "TEXT") {
            toks.pop_back();
            toks.pop_back();
            memo_text = true;
        }
    };
    take_memo_text();

    ExportFormat format = ExportFormat::Csv;
    if (!toks.empty()) {
        const std::string last = export_upper(toks.back());
        if (last == "CSV") {
            format = ExportFormat::Csv;
            toks.pop_back();
        } else if (last == "PIPE") {
            format = ExportFormat::Pipe;
            toks.pop_back();
        } else if (last == "SDF") {
            format = ExportFormat::Sdf;
            toks.pop_back();
        } else if (last == "JSON") {
            format = ExportFormat::Json;
            toks.pop_back();
        } else if (last == "NDJSON" || last == "JSONL") {
            format = ExportFormat::Ndjson;
            toks.pop_back();
        }
    }

    if (!memo_text) take_memo_text();

    std::string dest;
    if (toks.empty()) {
        print_export_usage();
        return;
    }

    if (ieq_to(toks[0])) {
        // EXPORT TO <file>
        if (toks.size() != 2 || toks[1].empty()) {
            print_export_usage();
            return;
        }
        if (!a.isOpen()) {
            cli::cmdout::print_message(dottalk::helpdata::MessageId::ExportNoFileOpenText);
            return;
        }
        dest = toks[1];
        run_export(a, dest, format, false, memo_text);
        return;
    }

    if (toks.size() >= 3 && ieq_to(toks[1])) {
        // EXPORT <open-area-token> TO <file>
        if (toks.size() != 3 || toks[0].empty() || toks[2].empty()) {
            print_export_usage();
            return;
        }

        const std::string token = toks[0];
        dest = toks[2];

        NamedAreaResolveResult resolved = resolve_open_area_token(token);
        if (!resolved.ok) {
            if (resolved.ambiguous) print_ambiguous_export_token(token, resolved);
            else cli::cmdout::print_prefixed_message(
                "EXPORT", dottalk::helpdata::MessageId::ExportErrorDetailText,
                {{"detail", resolved.error}});
            return;
        }
        if (resolved.matches.empty() || !resolved.matches[0].area) {
            cli::cmdout::print_prefixed_message(
                "EXPORT", dottalk::helpdata::MessageId::ExportNoOpenAreaMatchText,
                {{"token", token}});
            return;
        }

        run_export(*resolved.matches[0].area, dest, format, true, memo_text);
        return;
    }

    if (toks.size() == 1) {
        // EXPORT <file>
        if (!a.isOpen()) {
            cli::cmdout::print_message(dottalk::helpdata::MessageId::ExportNoFileOpenText);
            return;
        }
        dest = toks[0];
        run_export(a, dest, format, false, memo_text);
        return;
    }

    print_export_usage();
}
