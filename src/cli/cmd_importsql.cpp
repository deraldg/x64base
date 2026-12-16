// @dottalk.file v1
// subsystem: cli
// layer: command
// owns: 
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

// @dottalk.usage v1
// owner: DOT|IMPORTSQL
// command: IMPORTSQL
// category: import
// status: supported-stub-mixed
// noargs: usage
// effect: import-export-preview-create
// mutates: filesystem-or-table depending-on-subcommand
// usage-access: IMPORTSQL USAGE
// summary:
//   Preview, validate, infer schema, create/import table data from delimited
//   files.
//
// usage:
//   IMPORTSQL USAGE
//   IMPORTSQL PREVIEW <file> [DELIM PIPE|TAB|COMMA]
//   IMPORTSQL VALIDATE <file> [DELIM PIPE|TAB|COMMA]
//   IMPORTSQL SCHEMA <file> [DELIM PIPE|TAB|COMMA]
//   IMPORTSQL CREATE <file> TO <table> [DELIM PIPE|TAB|COMMA]
//   IMPORTSQL FILE <file> TO <table> [DELIM PIPE|TAB|COMMA | FORMAT JSON|NDJSON] [NULL AS <token>]
//   IMPORTSQL FILE <db> TO <table> FORMAT SQLITE TABLE <sqlite-table>
//   IMPORTSQL FILE <file> TO <table> FORMAT GEOJSON|GEOJSONSEQ
//   IMPORTSQL MAP <subcommand> <mapfile>
// notes:
//   IMPORTSQL FILE TAKES THE TABLE FENCE ONCE, BEFORE THE FIRST ROW (OI-043,
//   2026-09-19), and refuses with "IMPORTSQL: table locked (<reason>)" when
//   another process holds the target. It did not until that date: measured
//   against a planted foreign lock it reported "IMPORT: OK / Rows imported: 1"
//   while APPEND BLANK, SQLSEL INSERT and REPLACE were all refused by name.
//   The target may be the table this session already has open --
//   current_area_matches_target() exists for exactly that -- so the table it
//   grows can be the one another engine is holding.
//
//   IMPORTSQL FILE ENFORCES PRIMARY-KEY POLICY (AIF-156, 2026-09-23, owner
//   ruling: identity is house-owned, meaning is data). On a table whose key
//   is declared PRIMARY: an import whose positional columns would land on
//   the key column is REFUSED BEFORE THE FIRST ROW ("IMPORT: REFUSED",
//   naming the key and instructing demotion to a data column); every row's
//   columns are asked of xbase::cli::gateFieldWrites() BEFORE the append;
//   and rows imported past the key come out MINTED by the same generator
//   APPEND uses, never blank. A source key with embedded meaning (a VIN)
//   is imported as an ordinary data column, never as the house key.
//   PKPOLICY arms PKP_G8/G9/T9/T10 are the runtime proof.
//
//   IMPORTSQL FILE IS ALL-OR-NOTHING AND TYPES EACH VALUE FOR ITS FIELD
//   (2026-12-08, Chinook). Every row is checked before the first append:
//   column count, the null token, a D value as an ISO or compact date, a T
//   value as an ISO datetime (stored as UTC; a Z or numeric offset is
//   converted, a bare time is taken as UTC -- the SQL INSERT rules) or a
//   compact stamp, then the field store gate and the per-row write gate. One
//   bad value refuses the whole file, naming line, column and field, and
//   nothing is appended. Before that date ISO dates and datetimes landed
//   blank and a refused row left the rows before it in the table. Each
//   appended row is also placed in the attached index. Graded by REGRESSION
//   IMPORTSQL_ISO and IMPORT_INDEX.
//
//   DELIM COMMA IS QUOTED CSV; MEMO CELLS ARE STORED AS MEMO TEXT
//   (2026-12-15 PT, AIF-206). COMMA reads RFC 4180 records through the
//   reader IMPORT uses: quotes, doubled quotes, embedded commas, and line
//   breaks inside quotes (joined with LF). PIPE and TAB are not quoted: a
//   quote there is data. A memo cell goes to the memo store (it used to land
//   in the x64 id slot and read back empty). SCHEMA proposes M for a column
//   whose values hold a line break. Graded by REGRESSION IMPORTSQL_CSV.
//   A TEXT FIELD STORES THE FEED'S TEXT AS WRITTEN (2026-12-10, PR 33). A
//   value is converted by the type of the field it lands in, not by the type
//   the column profile guessed: Y/N into a C(1) stays Y/N (it used to become
//   T/F), and an ISO date into a C field stays ISO (it used to become
//   YYYYMMDD). Found by the TPC-DS-derived bundle (Q7, Q26).
//
// examples:
//   IMPORTSQL PREVIEW data\students.psv
//   IMPORTSQL VALIDATE data\students.csv DELIM COMMA
//   IMPORTSQL CREATE data\students.psv TO students
//   IMPORTSQL FILE data\students.psv TO students
//
// notes:
//   IMPORTSQL USAGE returns before file/table work.
//   IMPORTSQL PREVIEW/VALIDATE/SCHEMA read input files.
//   IMPORTSQL CREATE/FILE may create tables and import records.
//   IMPORTSQL FILE refuses to feed a declared PRIMARY key and mints it
//   instead (2026-09-23; see the enforcement note above).
//
// risk:
//   reads_filesystem: IMPORTSQL PREVIEW/VALIDATE/SCHEMA/CREATE/FILE
//   writes_filesystem: IMPORTSQL CREATE
//   mutates_table_data: IMPORTSQL FILE/CREATE where implemented
//   refuses: IMPORTSQL FILE when source columns would cover a PRIMARY key
//
// related:
//   USE
//   COPY
//   SQL
//

#include "cmd_importsql.hpp"

#include <algorithm>
#include "csv.hpp"
#include <memory>
#include <nlohmann/json.hpp>

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <initializer_list>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

#include "import/import_normalize.hpp"
#include "import/import_profile.hpp"
#include "xbase.hpp"
#include "xbase_cli.hpp"
#include "cli/append_fence.hpp"
#include "cli/rule_catalog.hpp"
#include "cli/append_support.hpp"
#include "cli/field_store_validation.hpp"
#include "cli/bulk_rows.hpp"
#include "cli/memo_field_store.hpp"
#include "cli/import_index.hpp"
#include "cli/iso_datetime.hpp"
#include "cli/table_state.hpp"
#include "cli/unique_registry.hpp"
#include "textio.hpp"
#include "workarea_util.hpp"
#include "sqlite/sqlite_adapter.hpp"   // FORMAT SQLITE (AIF-206 M3 S3)
#include <algorithm>
#include <cctype>

using dottalkpp::import::ColumnProfile;
using dottalkpp::import::classify_profile;
using dottalkpp::import::normalize_field_name;
using dottalkpp::import::proposed_target_decimals;
using dottalkpp::import::proposed_target_type;
using dottalkpp::import::proposed_target_width;
using dottalkpp::import::update_profile;

namespace
{
    // Whether the last IMPORTSQL FILE ended in "IMPORT: OK" (AIF-206). DDL
    // CREATE ... SEED CSV runs IMPORTSQL FILE and needs to know whether it
    // worked; before this it judged only by a non-zero row count, so a load
    // that failed after one row reported DDL CREATE DBF: OK.
    bool g_importsql_last_file_ok = false;

    // FORMAT SQLITE TABLE <name> (AIF-206 M3 S3): the SQLite table to read,
    // set by parse_common_options for the command being parsed.
    std::string g_sqlite_table;

    struct JsonTable;   // FORMAT JSON / NDJSON rows (defined with the reader below)

    struct HeaderIssue
    {
        bool hasEmptyHeaders = false;
        bool hasDuplicateNormalizedHeaders = false;
        std::vector<std::size_t> emptyHeaderIndexes;
        std::vector<std::string> duplicateNormalizedNames;
    };

    struct ValidateResult
    {
        bool ok = true;
        std::size_t headerColumnCount = 0;
        std::size_t rowsChecked = 0;
        std::size_t firstBadLine = 0;
        std::size_t expectedColumns = 0;
        std::size_t actualColumns = 0;

        std::vector<std::string> headers;
        std::vector<std::string> normalizedHeaders;
        std::vector<ColumnProfile> profiles;

        // AIF-169 P2: with NULL AS <token>, cells equal to the token per
        // column. They are NULL, not data, so they never shape a profile.
        std::vector<std::uint64_t> nullTokenCells;

        HeaderIssue headerIssue;

        // FORMAT JSON / NDJSON (AIF-206): the parsed rows, kept for pass one,
        // or why the source was refused.
        std::shared_ptr<JsonTable> json;
        std::string jsonError;
    };

    std::vector<std::string> split_simple(const std::string& line, char delim)
    {
        std::vector<std::string> parts;
        std::string current;

        for (char ch : line)
        {
            if (ch == delim)
            {
                parts.push_back(current);
                current.clear();
            }
            else
            {
                current += ch;
            }
        }

        parts.push_back(current);
        return parts;
    }

    char detect_delimiter_from_name(const std::string& name)
    {
        const std::string upper = normalize_field_name(name);

        if (upper == "TAB")
            return '\t';
        if (upper == "COMMA")
            return ',';

        return '|';
    }

    std::string delimiter_label(char delim)
    {
        switch (delim)
        {
        case '|':  return "PIPE";
        case '\t': return "TAB";
        case ',':  return "COMMA";
        case 'J':  return "JSON";
        case 'N':  return "NDJSON";
        case 'Q':  return "SQLITE";
        case 'G':  return "GEOJSON";
        case 'S':  return "GEOJSONSEQ";
        default:   return std::string(1, delim);
        }
    }

    bool open_text_file(const std::string& filePath, std::ifstream& in)
    {
        in.open(filePath, std::ios::in | std::ios::binary);
        return static_cast<bool>(in);
    }

    void strip_trailing_cr(std::string& line)
    {
        if (!line.empty() && line.back() == '\r')
            line.pop_back();
    }

    // DELIM COMMA READS RFC 4180 CSV THROUGH THE READER IMPORT USES (AIF-206,
    // 2026-12-15 PT). Before this IMPORTSQL split every physical line on every
    // comma: a quoted "a, b" or a quoted cell holding a line break failed with
    // "expected N column(s), found M", so no engine command could profile or
    // load an ordinary quoted CSV (measured on Linux, data-formats lane, Phase
    // 0). COMMA now takes one logical record at a time (csv::read_record joins
    // the physical lines of a quoted line break with LF, so CRLF inside a cell
    // arrives as LF, the IMPORT rule) and splits it with csv::split_line
    // (quotes, doubled quotes, embedded commas). A UTF-8 BOM before the first
    // header is dropped, as IMPORT does. PIPE and TAB feeds are NOT quoted
    // formats in this house (the TPC-derived and Chinook bundles write raw
    // text), so they keep the plain split, unchanged. Line numbers in messages
    // are the PHYSICAL line a record starts on.
    struct DelimitedReader
    {
        std::istream& in;
        char delim;
        std::size_t physicalLines = 0;

        bool next(std::string& record, std::size_t& startLine)
        {
            if (delim == ',')
            {
                if (!csv::read_record(in, record))
                    return false;
                startLine = physicalLines + 1;
                physicalLines += 1 + static_cast<std::size_t>(
                    std::count(record.begin(), record.end(), '\n'));
                return true;
            }
            if (!std::getline(in, record))
                return false;
            strip_trailing_cr(record);
            startLine = ++physicalLines;
            return true;
        }

        std::vector<std::string> split(const std::string& record, bool header = false) const
        {
            if (delim != ',')
                return split_simple(record, delim);
            std::vector<std::string> cols = csv::split_line(record);
            if (header && !cols.empty() && cols[0].size() >= 3 &&
                static_cast<unsigned char>(cols[0][0]) == 0xEF &&
                static_cast<unsigned char>(cols[0][1]) == 0xBB &&
                static_cast<unsigned char>(cols[0][2]) == 0xBF)
            {
                cols[0].erase(0, 3);
            }
            return cols;
        }
    };


    // FORMAT JSON / NDJSON: A SECOND ROW READER, NOT A SECOND LOADER (AIF-206
    // M2, 2026-12-16 PT; owner card "Engine EXPORT/IMPORT JSON"). JSON rows go
    // through everything a delimited file goes through: the column profile,
    // pass one (every cell decided against its field, all or nothing) and the
    // one row writer. This reader only turns flat JSON objects into the same
    // text cells, following RFC 8259 (JSON) and JSON Lines (jsonlines.org,
    // one object per line) for NDJSON.
    //
    //   * FORMAT JSON is one array of objects; FORMAT NDJSON is one object per
    //     line (blank lines skipped). A nested object or array is refused.
    //   * Into a table (IMPORTSQL FILE, DDL SEED), a key matches the field
    //     whose name equals the key normalized the way a CSV header is
    //     (upper case, other characters to _). A key that matches no field
    //     is REFUSED -- IMPORT skips an unknown CSV column silently; a JSON
    //     load does not. Columns then map by position over the table's
    //     fields, as for CSV; a missing key is a blank cell.
    //   * Each value's JSON type must suit its field: a string for C M D T,
    //     a number for N F I B Y, true/false for L. A mismatch is refused,
    //     not converted. Numbers keep their source text (the parser's lexeme),
    //     so 12.50 is not rounded through a double.
    //   * null is NULL: stored where the field is declared NULL, refused
    //     elsewhere (the NULL AS <token> rule, with JSON's own null).
    //   * Without a table (PREVIEW, VALIDATE, SCHEMA) the columns are the
    //     keys in first-seen order.
    //   * NDJSON is read line by line; a JSON array is read whole by the SAX
    //     parser into text cells (no DOM). The whole plan is in memory either
    //     way, as for CSV (pass one keeps every row).
    // Line numbers in messages: NDJSON = the physical line; JSON = the record
    // number within the array (1 = first object).
    const std::string kJsonNull("\x01" "JSON_NULL" "\x01");

    struct JsonCell
    {
        char kind = 's';          // s string, n number, b boolean, z null
        std::string text;
    };

    struct JsonTable
    {
        std::vector<std::string> header;
        std::vector<std::vector<std::string>> rows;
        std::vector<std::size_t> lines;
    };

    class FlatRecordSax
    {
    public:
        using json = nlohmann::json;
        std::vector<std::vector<std::pair<std::string, JsonCell>>> records;
        std::string error;
        bool top_is_array = false;   // FORMAT JSON: records live in one array

        bool null() { return value({'z', std::string()}); }
        bool boolean(bool v) { return value({'b', v ? "T" : "F"}); }
        bool number_integer(json::number_integer_t v) { return value({'n', std::to_string(v)}); }
        bool number_unsigned(json::number_unsigned_t v) { return value({'n', std::to_string(v)}); }
        bool number_float(json::number_float_t, const std::string& s) { return value({'n', s}); }
        bool string(std::string& v) { return value({'s', v}); }
        bool binary(json::binary_t&) { return fail("binary values are not JSON text"); }
        bool start_object(std::size_t)
        {
            if (depth_ == record_depth())
            {
                ++depth_;
                records.emplace_back();
                return true;
            }
            return fail(depth_ < record_depth() ? "expected an array of objects"
                                                : "a nested object is not supported (flat records only)");
        }
        bool key(std::string& k)
        {
            for (const auto& kv : records.back())
                if (kv.first == k)
                    return fail("key '" + k + "' appears twice in one record");
            key_ = k;
            return true;
        }
        bool end_object() { --depth_; return true; }
        bool start_array(std::size_t)
        {
            if (top_is_array && depth_ == 0) { ++depth_; return true; }
            return fail(depth_ == 0 ? "expected one object per line"
                                    : "an array value is not supported (flat records only)");
        }
        bool end_array() { --depth_; return true; }
        bool parse_error(std::size_t pos, const std::string&, const nlohmann::detail::exception& ex)
        {
            if (error.empty())
                error = "not valid JSON at byte " + std::to_string(pos) + " (" + ex.what() + ")";
            return false;
        }

    private:
        int depth_ = 0;
        std::string key_;
        int record_depth() const { return top_is_array ? 1 : 0; }
        bool fail(const std::string& why) { if (error.empty()) error = why; return false; }
        bool value(JsonCell c)
        {
            if (depth_ != record_depth() + 1)
                return fail(depth_ <= record_depth() ? "expected an object, found a bare value"
                                                     : "a nested value is not supported");
            records.back().emplace_back(key_, std::move(c));
            return true;
        }
    };

    bool json_kind_suits(char kind, char fieldType)
    {
        const char t = static_cast<char>(std::toupper(static_cast<unsigned char>(fieldType)));
        switch (kind)
        {
        case 'z': return true;
        case 's': return t == 'C' || t == 'V' || t == 'M' || t == 'D' || t == 'T';
        case 'n': return t == 'N' || t == 'F' || t == 'I' || t == 'B' || t == 'Y';
        case 'b': return t == 'L';
        default:  return false;
        }
    }

    const char* json_kind_name(char kind)
    {
        switch (kind)
        {
        case 's': return "a string";
        case 'n': return "a number";
        case 'b': return "true/false";
        default:  return "null";
        }
    }

    bool map_json_records(std::vector<std::vector<std::pair<std::string, JsonCell>>>& records,
                          std::vector<std::size_t>& lines, const std::string& where,
                          const std::vector<xbase::FieldDef>* target,
                          JsonTable& out, std::string& error);

    // Reads the whole source into text cells. `target` (the open table's
    // fields) is null for PREVIEW / VALIDATE / SCHEMA.
    bool load_json_rows(const std::string& filePath, bool ndjson,
                        const std::vector<xbase::FieldDef>* target,
                        JsonTable& out, std::string& error)
    {
        std::ifstream in(filePath, std::ios::in | std::ios::binary);
        if (!in)
        {
            error = "unable to open " + filePath;
            return false;
        }
        std::vector<std::vector<std::pair<std::string, JsonCell>>> records;
        std::vector<std::size_t> lines;
        if (ndjson)
        {
            std::string line;
            std::size_t physical = 0;
            while (std::getline(in, line))
            {
                ++physical;
                strip_trailing_cr(line);
                if (physical == 1 && line.size() >= 3 &&
                    static_cast<unsigned char>(line[0]) == 0xEF &&
                    static_cast<unsigned char>(line[1]) == 0xBB &&
                    static_cast<unsigned char>(line[2]) == 0xBF)
                    line.erase(0, 3);
                if (line.find_first_not_of(" \t") == std::string::npos)
                    continue;
                FlatRecordSax sax;
                const bool ok = nlohmann::json::sax_parse(line, &sax);
                if (!ok || sax.records.size() != 1)
                {
                    error = "line " + std::to_string(physical) + ": " +
                            (sax.error.empty() ? std::string("expected one object") : sax.error);
                    return false;
                }
                records.push_back(std::move(sax.records.front()));
                lines.push_back(physical);
            }
        }
        else
        {
            FlatRecordSax sax;
            sax.top_is_array = true;
            const bool ok = nlohmann::json::sax_parse(in, &sax);
            if (!ok)
            {
                error = "record " + std::to_string(sax.records.size()) + ": " +
                        (sax.error.empty() ? std::string("expected an array of objects") : sax.error);
                return false;
            }
            records = std::move(sax.records);
            for (std::size_t r = 0; r < records.size(); ++r)
                lines.push_back(r + 1);
        }

        return map_json_records(records, lines, ndjson ? "line " : "record ", target, out, error);
    }

    // Flat records (key, cell) -> the text cells pass one reads. Shared by
    // FORMAT JSON / NDJSON and FORMAT GEOJSON / GEOJSONSEQ. `where` names a
    // record in messages ("line ", "record ", "feature ").
    bool map_json_records(std::vector<std::vector<std::pair<std::string, JsonCell>>>& records,
                          std::vector<std::size_t>& lines, const std::string& where,
                          const std::vector<xbase::FieldDef>* target,
                          JsonTable& out, std::string& error)
    {
        // Columns: the table's fields in order (into a table), or the keys in
        // first-seen order (no table).
        std::vector<std::string> columns;
        std::unordered_map<std::string, std::size_t> colOf;   // normalized key -> column
        if (target != nullptr)
        {
            std::unordered_map<std::string, std::size_t> fieldOf;
            for (std::size_t i = 0; i < target->size(); ++i)
                fieldOf.emplace(normalize_field_name((*target)[i].name), i);
            std::size_t width = 0;
            for (std::size_t r = 0; r < records.size(); ++r)
            {
                for (const auto& kv : records[r])
                {
                    const std::string norm = normalize_field_name(kv.first);
                    auto it = fieldOf.find(norm);
                    if (it == fieldOf.end())
                    {
                        error = where + std::to_string(lines[r]) +
                                ": key '" + kv.first + "' matches no field of the table";
                        return false;
                    }
                    const xbase::FieldDef& fd = (*target)[it->second];
                    if (!json_kind_suits(kv.second.kind, fd.type))
                    {
                        error = where + std::to_string(lines[r]) +
                                ": key '" + kv.first + "' holds " + json_kind_name(kv.second.kind) +
                                ", which a " + std::string(1, fd.type) + " field (" + fd.name +
                                ") does not take";
                        return false;
                    }
                    width = std::max(width, it->second + 1);
                }
            }
            for (std::size_t i = 0; i < width; ++i)
            {
                columns.push_back((*target)[i].name);
                colOf.emplace(normalize_field_name((*target)[i].name), i);
            }
        }
        else
        {
            for (const auto& rec : records)
                for (const auto& kv : rec)
                {
                    const std::string norm = normalize_field_name(kv.first);
                    if (colOf.emplace(norm, columns.size()).second)
                        columns.push_back(kv.first);
                }
        }

        out.header = columns;
        out.rows.clear();
        out.rows.reserve(records.size());
        for (const auto& rec : records)
        {
            std::vector<std::string> cells(columns.size());
            for (const auto& kv : rec)
            {
                const std::size_t c = colOf.at(normalize_field_name(kv.first));
                cells[c] = kv.second.kind == 'z' ? kJsonNull : kv.second.text;
            }
            out.rows.push_back(std::move(cells));
        }
        out.lines = std::move(lines);
        return true;
    }

    // FORMAT SQLITE: A THIRD ROW READER (AIF-206 M3 S3, 2026-12-16 PT; owner-
    // approved plan, rulings S-a..S-f). One SQLite table, read through a
    // READ-ONLY connection (a path typo fails, it never creates a file), into
    // the same text cells the JSON reader makes, so pass one, the gates and
    // the one row writer are unchanged.
    //   * Columns map to fields like JSON keys: the column name normalized as
    //     a CSV header (Person ID -> PERSON_ID). A column that matches no
    //     field is REFUSED; a field with no column is blank.
    //   * INTEGER and REAL go in as their text (SQLite's own rendering of a
    //     REAL), TEXT as its bytes; pass one then types each cell for its
    //     field exactly as it types a CSV cell (an ISO date for D, 1/0 for L).
    //   * A BLOB is refused (ruling S-b).
    //   * NULL is NULL. Ruling S-c: into a field declared NULL it is stored
    //     NULL; into any other field it is stored blank -- what an empty CSV
    //     cell does -- and IMPORTSQL FILE prints the count.
    //   * The rows are read in rowid order (SELECT * stepped one row at a
    //     time; SQLite pages the file itself). The whole plan is held in
    //     memory, as for JSON and CSV (pass one keeps every row).
    bool load_sqlite_rows(const std::string& filePath, const std::string& table,
                          const std::vector<xbase::FieldDef>* target,
                          JsonTable& out, std::string& error)
    {
        namespace sq = dottalk::sqlite;
        if (table.empty())
        {
            error = "FORMAT SQLITE needs TABLE <name>";
            return false;
        }
        sq::SqliteDb db;
        if (!sq::sqlite_open_mode(db, filePath, sq::OpenMode::ReadOnly, error))
            return false;
        struct Closer { sq::SqliteDb& d; ~Closer() { sq::sqlite_close(d); } } closer{db};

        std::unordered_map<std::string, std::size_t> fieldOf;
        if (target != nullptr)
            for (std::size_t i = 0; i < target->size(); ++i)
                fieldOf.emplace(normalize_field_name((*target)[i].name), i);

        std::vector<std::size_t> colToCell;   // source column -> output cell
        std::size_t width = 0;
        bool headerDone = false;
        std::size_t rowNo = 0;
        out.header.clear();
        out.rows.clear();
        out.lines.clear();
        std::string bad;
        // Rowid order for a rowid table; a view or a WITHOUT ROWID table has
        // no rowid, and is read in SQLite's own scan order.
        std::string sql = "SELECT * FROM " + sq::sqlite_quote_ident(table);
        {
            std::string probe_err;
            bool has_rowid = false;
            sq::sqlite_query_typed(db, "SELECT 1 FROM sqlite_schema WHERE type = 'table' AND name = ?1 "
                                       "AND sql NOT LIKE '%WITHOUT ROWID%'",
                {sq::Cell::text_value(table)},
                [&](const sq::TypedCols&, const sq::TypedRow&) { has_rowid = true; return false; },
                probe_err);
            if (has_rowid) sql += " ORDER BY rowid";
        }
        const bool ok = sq::sqlite_query_typed(db, sql, {},
            [&](const sq::TypedCols& cols, const sq::TypedRow& row) -> bool {
                if (!headerDone)
                {
                    headerDone = true;
                    for (const auto& c : cols)
                    {
                        if (target == nullptr)
                        {
                            colToCell.push_back(out.header.size());
                            out.header.push_back(c.name);
                            continue;
                        }
                        auto it = fieldOf.find(normalize_field_name(c.name));
                        if (it == fieldOf.end())
                        {
                            bad = "column '" + c.name + "' matches no field of the table";
                            return false;
                        }
                        colToCell.push_back(it->second);
                        width = std::max(width, it->second + 1);
                    }
                    if (target != nullptr)
                        for (std::size_t i = 0; i < width; ++i)
                            out.header.push_back((*target)[i].name);
                }
                ++rowNo;
                std::vector<std::string> cells(out.header.size());
                for (std::size_t c = 0; c < row.size(); ++c)
                {
                    const sq::Cell& v = row[c];
                    if (v.kind == sq::CellKind::Blob)
                    {
                        bad = "row " + std::to_string(rowNo) + ", column '" + cols[c].name +
                              "': BLOB values are refused (ruling S-b)";
                        return false;
                    }
                    cells[colToCell[c]] = v.kind == sq::CellKind::Null ? kJsonNull : v.text;
                }
                out.rows.push_back(std::move(cells));
                out.lines.push_back(rowNo);
                return true;
            }, error);
        if (!bad.empty())
        {
            error = bad;
            return false;
        }
        if (!ok)
        {
            if (error.find("no such table") != std::string::npos)
                error = "no table named '" + table + "' in " + filePath;
            return false;
        }
        if (!headerDone)
        {
            // An empty table still has columns: read them for the header.
            std::vector<std::string> names;
            sq::sqlite_query_typed(db, "SELECT name FROM pragma_table_info(?1) ORDER BY cid",
                {sq::Cell::text_value(table)},
                [&](const sq::TypedCols&, const sq::TypedRow& r) { names.push_back(r[0].text); return true; },
                error);
            if (names.empty())
            {
                error = "no table named '" + table + "' in " + filePath;
                return false;
            }
            if (target == nullptr) out.header = names;
            else
                for (const auto& n : names)
                {
                    auto it = fieldOf.find(normalize_field_name(n));
                    if (it == fieldOf.end())
                    {
                        error = "column '" + n + "' matches no field of the table";
                        return false;
                    }
                    width = std::max(width, it->second + 1);
                }
            if (target != nullptr)
                for (std::size_t i = 0; i < width; ++i)
                    out.header.push_back((*target)[i].name);
        }
        error.clear();
        return true;
    }

    // FORMAT GEOJSON / GEOJSONSEQ: A FOURTH ROW READER (AIF-206 M4 G1,
    // 2026-12-16 PT; owner-approved plan, rulings G-a..G-g). GeoJSON is RFC
    // 7946; GeoJSONSeq is RFC 8142 (one Feature per line, an RS byte before
    // each record optional). Each Feature becomes one row of flat records
    // for map_json_records, so pass one, the gates and the one row writer
    // are the JSON path's, unchanged:
    //   * properties -> one key each, flat values only (G-c: a nested object
    //     or array is refused, naming the feature and the property);
    //   * id -> key "id" (G-f), a string or a number;
    //   * geometry -> key "GEOMETRY" holding the geometry's own GeoJSON text,
    //     compact, numbers in their source spelling (G-a); "geometry": null
    //     is NULL. A property that maps to ID or GEOMETRY beside them is
    //     refused, never merged.
    //   * G-d: WGS84 longitude/latitude only. A "crs" member is taken only
    //     when it names CRS84 or EPSG:4326 (and is not stored); no reprojection.
    //   * G-e: Feature / FeatureCollection shape, the seven geometry types,
    //     2 or 3 numbers per position, LineString >= 2 positions, polygon
    //     rings >= 4 positions and closed. Winding order is kept as written.
    //   * G-f: "bbox" is accepted and not stored (it can be recomputed); any
    //     other member not in RFC 7946 is refused, never silently dropped.
    //   * G-g: FORMAT GEOJSON reads one FeatureCollection (or one Feature)
    //     whole; FORMAT GEOJSONSEQ reads one Feature per line.
    struct JNode
    {
        char kind = 'z';   // o object, a array, s string, n number, b boolean, z null
        std::string text;  // string bytes, a number's source spelling, "T"/"F"
        std::vector<std::pair<std::string, JNode>> members;
        std::vector<JNode> items;

        const JNode* member(const std::string& k) const
        {
            for (const auto& m : members)
                if (m.first == k)
                    return &m.second;
            return nullptr;
        }
    };

    // A DOM that keeps each number's source text (nlohmann's own DOM keeps a
    // double), so 12.50 and -122.4194 are stored as written.
    class LexemeTreeSax
    {
    public:
        using json = nlohmann::json;
        JNode root;
        std::string error;

        bool null() { return value(JNode{}); }
        bool boolean(bool v) { JNode n; n.kind = 'b'; n.text = v ? "T" : "F"; return value(std::move(n)); }
        bool number_integer(json::number_integer_t v) { return number(std::to_string(v)); }
        bool number_unsigned(json::number_unsigned_t v) { return number(std::to_string(v)); }
        bool number_float(json::number_float_t, const std::string& s) { return number(s); }
        bool string(std::string& v) { JNode n; n.kind = 's'; n.text = v; return value(std::move(n)); }
        bool binary(json::binary_t&) { return fail("binary values are not JSON text"); }
        bool start_object(std::size_t) { JNode n; n.kind = 'o'; return open(std::move(n)); }
        bool key(std::string& k)
        {
            for (const auto& m : stack_.back()->members)
                if (m.first == k)
                    return fail("key '" + k + "' appears twice in one object");
            key_ = k;
            return true;
        }
        bool end_object() { stack_.pop_back(); return true; }
        bool start_array(std::size_t) { JNode n; n.kind = 'a'; return open(std::move(n)); }
        bool end_array() { stack_.pop_back(); return true; }
        bool parse_error(std::size_t pos, const std::string&, const nlohmann::detail::exception& ex)
        {
            if (error.empty())
                error = "not valid JSON at byte " + std::to_string(pos) + " (" + ex.what() + ")";
            return false;
        }

    private:
        std::vector<JNode*> stack_;
        std::string key_;
        bool started_ = false;
        bool fail(const std::string& why) { if (error.empty()) error = why; return false; }
        bool number(const std::string& s) { JNode n; n.kind = 'n'; n.text = s; return value(std::move(n)); }
        JNode* place(JNode&& n)
        {
            if (stack_.empty())
            {
                if (started_)
                    return nullptr;
                started_ = true;
                root = std::move(n);
                return &root;
            }
            JNode* parent = stack_.back();
            if (parent->kind == 'o')
            {
                parent->members.emplace_back(key_, std::move(n));
                return &parent->members.back().second;
            }
            parent->items.push_back(std::move(n));
            return &parent->items.back();
        }
        bool value(JNode&& n) { if (!place(std::move(n))) return fail("more than one JSON value"); return true; }
        bool open(JNode&& n)
        {
            JNode* at = place(std::move(n));
            if (!at)
                return fail("more than one JSON value");
            stack_.push_back(at);
            return true;
        }
    };

    void geo_dump(const JNode& n, std::string& out)
    {
        switch (n.kind)
        {
        case 'o':
            out += '{';
            for (std::size_t i = 0; i < n.members.size(); ++i)
            {
                if (i) out += ',';
                out += nlohmann::json(n.members[i].first).dump();
                out += ':';
                geo_dump(n.members[i].second, out);
            }
            out += '}';
            return;
        case 'a':
            out += '[';
            for (std::size_t i = 0; i < n.items.size(); ++i)
            {
                if (i) out += ',';
                geo_dump(n.items[i], out);
            }
            out += ']';
            return;
        case 's': out += nlohmann::json(n.text).dump(); return;
        case 'n': out += n.text; return;
        case 'b': out += n.text == "T" ? "true" : "false"; return;
        default:  out += "null"; return;
        }
    }

    // G-d: a legacy "crs" member, taken only for WGS84 longitude/latitude.
    bool geo_crs_ok(const JNode& crs, std::string& why)
    {
        const JNode* props = crs.kind == 'o' ? crs.member("properties") : nullptr;
        const JNode* name = props && props->kind == 'o' ? props->member("name") : nullptr;
        if (name && name->kind == 's')
        {
            std::string u = name->text;
            for (char& c : u) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
            if (u == "URN:OGC:DEF:CRS:OGC:1.3:CRS84" || u == "URN:OGC:DEF:CRS:OGC::CRS84" ||
                u == "CRS84" || u == "EPSG:4326" || u == "URN:OGC:DEF:CRS:EPSG::4326")
                return true;
            why = "the crs names '" + name->text + "'; only WGS84 longitude/latitude (CRS84, "
                  "EPSG:4326) is taken, and nothing is reprojected (ruling G-d)";
            return false;
        }
        why = "a crs member that does not name CRS84 or EPSG:4326 (ruling G-d)";
        return false;
    }

    // G-f: every member of `obj` must be one of `allowed`, "bbox", or a WGS84 "crs".
    bool geo_members_ok(const JNode& obj, std::initializer_list<const char*> allowed,
                        const char* what, std::string& why)
    {
        for (const auto& m : obj.members)
        {
            bool ok = m.first == "bbox";
            for (const char* a : allowed)
                if (m.first == a) ok = true;
            if (!ok && m.first == "crs")
            {
                if (!geo_crs_ok(m.second, why))
                    return false;
                ok = true;
            }
            if (!ok)
            {
                why = std::string(what) + " member '" + m.first +
                      "' is not part of GeoJSON (RFC 7946); extra members are refused (ruling G-f)";
                return false;
            }
        }
        return true;
    }

    bool geo_position(const JNode& p, std::string& why)
    {
        if (p.kind != 'a' || p.items.size() < 2 || p.items.size() > 3)
        {
            why = "a position must be 2 or 3 numbers (longitude, latitude[, height]) (ruling G-e)";
            return false;
        }
        for (const auto& c : p.items)
            if (c.kind != 'n')
            {
                why = "a position holds a value that is not a number (ruling G-e)";
                return false;
            }
        return true;
    }

    bool geo_positions(const JNode& a, std::size_t min_count, const char* what, std::string& why)
    {
        if (a.kind != 'a')
        {
            why = std::string(what) + " coordinates must be an array";
            return false;
        }
        for (const auto& p : a.items)
            if (!geo_position(p, why))
                return false;
        if (!a.items.empty() && a.items.size() < min_count)
        {
            why = std::string(what) + " needs at least " + std::to_string(min_count) + " positions";
            return false;
        }
        return true;
    }

    bool geo_ring(const JNode& r, std::string& why)
    {
        if (!geo_positions(r, 4, "a polygon ring", why))
            return false;
        if (r.items.empty())
            return true;
        const JNode& a = r.items.front();
        const JNode& b = r.items.back();
        bool same = a.items.size() == b.items.size();
        for (std::size_t i = 0; same && i < a.items.size(); ++i)
            same = std::strtod(a.items[i].text.c_str(), nullptr) ==
                   std::strtod(b.items[i].text.c_str(), nullptr);
        if (!same)
        {
            why = "a polygon ring is not closed (its first and last positions differ) (ruling G-e)";
            return false;
        }
        return true;
    }

    bool geo_geometry(const JNode& g, std::string& why, int depth = 0)
    {
        if (g.kind != 'o')
        {
            why = "a geometry must be an object or null";
            return false;
        }
        const JNode* type = g.member("type");
        if (!type || type->kind != 's')
        {
            why = "a geometry has no \"type\"";
            return false;
        }
        const std::string& t = type->text;
        if (t == "GeometryCollection")
        {
            if (!geo_members_ok(g, {"type", "geometries"}, "a GeometryCollection", why))
                return false;
            const JNode* gs = g.member("geometries");
            if (!gs || gs->kind != 'a')
            {
                why = "a GeometryCollection has no \"geometries\" array";
                return false;
            }
            if (depth > 16)
            {
                why = "GeometryCollections nested too deep";
                return false;
            }
            for (const auto& child : gs->items)
                if (!geo_geometry(child, why, depth + 1))
                    return false;
            return true;
        }
        if (!geo_members_ok(g, {"type", "coordinates"}, ("a " + t).c_str(), why))
            return false;
        const JNode* c = g.member("coordinates");
        if (!c || c->kind != 'a')
        {
            why = "a " + t + " has no \"coordinates\" array";
            return false;
        }
        if (t == "Point")
            return geo_position(*c, why);
        if (t == "MultiPoint")
            return geo_positions(*c, 1, "a MultiPoint", why);
        if (t == "LineString")
            return geo_positions(*c, 2, "a LineString", why);
        if (t == "MultiLineString" || t == "Polygon")
        {
            for (const auto& part : c->items)
                if (t == "Polygon" ? !geo_ring(part, why) : !geo_positions(part, 2, "a LineString", why))
                    return false;
            return true;
        }
        if (t == "MultiPolygon")
        {
            for (const auto& poly : c->items)
            {
                if (poly.kind != 'a')
                {
                    why = "a MultiPolygon part must be an array of rings";
                    return false;
                }
                for (const auto& ring : poly.items)
                    if (!geo_ring(ring, why))
                        return false;
            }
            return true;
        }
        why = "'" + t + "' is not a GeoJSON geometry type (RFC 7946)";
        return false;
    }

    // One Feature -> one flat record: properties, then id, then GEOMETRY.
    bool geo_feature(const JNode& f, std::vector<std::pair<std::string, JsonCell>>& rec, std::string& why)
    {
        const JNode* type = f.kind == 'o' ? f.member("type") : nullptr;
        if (!type || type->kind != 's' || type->text != "Feature")
        {
            why = "expected a Feature (an object with \"type\": \"Feature\")";
            return false;
        }
        if (!geo_members_ok(f, {"type", "id", "geometry", "properties"}, "a Feature", why))
            return false;
        const JNode* geom = f.member("geometry");
        if (!geom)
        {
            why = "a Feature has no \"geometry\" member (RFC 7946 requires it; null is allowed)";
            return false;
        }
        const JNode* props = f.member("properties");
        const JNode* id = f.member("id");
        if (props && props->kind != 'o' && props->kind != 'z')
        {
            why = "\"properties\" must be an object or null";
            return false;
        }
        if (props && props->kind == 'o')
        {
            for (const auto& m : props->members)
            {
                const std::string norm = normalize_field_name(m.first);
                if (norm == "GEOMETRY" || (id && norm == "ID"))
                {
                    why = "property '" + m.first + "' maps to " + norm +
                          ", which this feature's " + (norm == "ID" ? "id" : "geometry") + " uses";
                    return false;
                }
                const JNode& v = m.second;
                if (v.kind == 'o' || v.kind == 'a')
                {
                    why = "property '" + m.first + "' is a nested " +
                          std::string(v.kind == 'o' ? "object" : "array") +
                          ", which is not supported (flat properties only, ruling G-c)";
                    return false;
                }
                rec.emplace_back(m.first, JsonCell{v.kind, v.text});
            }
        }
        if (id)
        {
            if (id->kind != 's' && id->kind != 'n')
            {
                why = "a Feature id must be a string or a number";
                return false;
            }
            rec.emplace_back("id", JsonCell{id->kind, id->text});
        }
        if (geom->kind == 'z')
        {
            rec.emplace_back("GEOMETRY", JsonCell{'z', std::string()});
            return true;
        }
        if (!geo_geometry(*geom, why))
            return false;
        JsonCell g{'s', std::string()};
        geo_dump(*geom, g.text);
        rec.emplace_back("GEOMETRY", std::move(g));
        return true;
    }

    bool load_geojson_rows(const std::string& filePath, bool seq,
                           const std::vector<xbase::FieldDef>* target,
                           JsonTable& out, std::string& error)
    {
        std::ifstream in(filePath, std::ios::in | std::ios::binary);
        if (!in)
        {
            error = "unable to open " + filePath;
            return false;
        }
        std::vector<std::vector<std::pair<std::string, JsonCell>>> records;
        std::vector<std::size_t> lines;
        std::string why;
        if (seq)
        {
            std::string line;
            std::size_t physical = 0;
            while (std::getline(in, line))
            {
                ++physical;
                strip_trailing_cr(line);
                if (physical == 1 && line.size() >= 3 &&
                    static_cast<unsigned char>(line[0]) == 0xEF &&
                    static_cast<unsigned char>(line[1]) == 0xBB &&
                    static_cast<unsigned char>(line[2]) == 0xBF)
                    line.erase(0, 3);
                std::size_t at = 0;
                while (at < line.size() && line[at] == '\x1e')   // RFC 8142 record separator
                    ++at;
                if (line.find_first_not_of(" \t", at) == std::string::npos)
                    continue;
                LexemeTreeSax sax;
                if (!nlohmann::json::sax_parse(line.substr(at), &sax))
                {
                    error = "line " + std::to_string(physical) + ": " +
                            (sax.error.empty() ? std::string("not valid JSON") : sax.error);
                    return false;
                }
                records.emplace_back();
                if (!geo_feature(sax.root, records.back(), why))
                {
                    error = "line " + std::to_string(physical) + ": " + why;
                    return false;
                }
                lines.push_back(physical);
            }
            return map_json_records(records, lines, "line ", target, out, error);
        }

        LexemeTreeSax sax;
        if (!nlohmann::json::sax_parse(in, &sax))
        {
            error = sax.error.empty() ? std::string("not valid JSON") : sax.error;
            return false;
        }
        const JNode& root = sax.root;
        const JNode* type = root.kind == 'o' ? root.member("type") : nullptr;
        if (type && type->kind == 's' && type->text == "Feature")
        {
            records.emplace_back();
            if (!geo_feature(root, records.back(), why))
            {
                error = "feature 1: " + why;
                return false;
            }
            lines.push_back(1);
            return map_json_records(records, lines, "feature ", target, out, error);
        }
        if (!type || type->kind != 's' || type->text != "FeatureCollection")
        {
            error = type && type->kind == 's'
                ? "the file is a bare " + type->text + "; GeoJSON rows come from a Feature or a FeatureCollection"
                : std::string("expected a GeoJSON FeatureCollection or Feature");
            return false;
        }
        if (!geo_members_ok(root, {"type", "features"}, "the FeatureCollection", why))
        {
            error = why;
            return false;
        }
        const JNode* features = root.member("features");
        if (!features || features->kind != 'a')
        {
            error = "the FeatureCollection has no \"features\" array";
            return false;
        }
        for (std::size_t i = 0; i < features->items.size(); ++i)
        {
            records.emplace_back();
            if (!geo_feature(features->items[i], records.back(), why))
            {
                error = "feature " + std::to_string(i + 1) + ": " + why;
                return false;
            }
            lines.push_back(i + 1);
        }
        return map_json_records(records, lines, "feature ", target, out, error);
    }

    bool is_json_format(char delim)
    {
        return delim == 'J' || delim == 'N' || delim == 'Q' || delim == 'G' || delim == 'S';
    }

    // One feed over either reader: the header, then data rows as cells.
    struct RowFeed
    {
        DelimitedReader* delimited = nullptr;
        const JsonTable* json = nullptr;
        std::size_t next_row = 0;

        bool header(std::vector<std::string>& cells, std::size_t& line)
        {
            if (json != nullptr)
            {
                if (json->rows.empty() && json->header.empty())
                    return false;
                cells = json->header;
                line = 0;
                return true;
            }
            std::string record;
            if (!delimited->next(record, line))
                return false;
            cells = delimited->split(record, true);
            return true;
        }

        bool next(std::vector<std::string>& cells, std::size_t& line)
        {
            if (json != nullptr)
            {
                if (next_row >= json->rows.size())
                    return false;
                cells = json->rows[next_row];
                line = json->lines[next_row];
                ++next_row;
                return true;
            }
            std::string record;
            while (delimited->next(record, line))
            {
                if (record.empty())
                    continue;
                cells = delimited->split(record);
                return true;
            }
            return false;
        }
    };

    HeaderIssue analyze_header(const std::vector<std::string>& headers)
    {
        HeaderIssue issue;
        std::unordered_map<std::string, int> seenNormalized;

        for (std::size_t i = 0; i < headers.size(); ++i)
        {
            const std::string& raw = headers[i];
            const std::string normalized = normalize_field_name(raw);

            if (raw.empty())
            {
                issue.hasEmptyHeaders = true;
                issue.emptyHeaderIndexes.push_back(i + 1);
            }

            auto it = seenNormalized.find(normalized);
            if (it == seenNormalized.end())
            {
                seenNormalized.emplace(normalized, 1);
            }
            else
            {
                ++(it->second);
                issue.hasDuplicateNormalizedHeaders = true;

                bool alreadyListed = false;
                for (const std::string& dup : issue.duplicateNormalizedNames)
                {
                    if (dup == normalized)
                    {
                        alreadyListed = true;
                        break;
                    }
                }

                if (!alreadyListed)
                    issue.duplicateNormalizedNames.push_back(normalized);
            }
        }

        return issue;
    }

    void print_header_warnings(const HeaderIssue& issue)
    {
        if (!issue.hasEmptyHeaders && !issue.hasDuplicateNormalizedHeaders)
            return;

        std::cout << "\n";
        std::cout << "Warnings\n";

        if (issue.hasEmptyHeaders)
        {
            std::cout << "  Empty header field(s) at column(s): ";
            for (std::size_t i = 0; i < issue.emptyHeaderIndexes.size(); ++i)
            {
                if (i > 0)
                    std::cout << ", ";
                std::cout << issue.emptyHeaderIndexes[i];
            }
            std::cout << "\n";
        }

        if (issue.hasDuplicateNormalizedHeaders)
        {
            std::cout << "  Duplicate normalized header name(s): ";
            for (std::size_t i = 0; i < issue.duplicateNormalizedNames.size(); ++i)
            {
                if (i > 0)
                    std::cout << ", ";
                std::cout << issue.duplicateNormalizedNames[i];
            }
            std::cout << "\n";
        }
    }

    void print_columns_report(const std::vector<std::string>& headers,
                              const std::vector<std::string>& normalizedHeaders,
                              const std::vector<ColumnProfile>* profiles)
    {
        std::cout << "\n";
        std::cout << "Columns\n";

        for (std::size_t i = 0; i < headers.size(); ++i)
        {
            std::cout << "  "
                      << (i + 1)
                      << "  "
                      << headers[i]
                      << " -> "
                      << normalizedHeaders[i];

            if (profiles != nullptr && i < profiles->size())
            {
                const ColumnProfile& p = (*profiles)[i];
                const std::string klass = classify_profile(p);
                const char targetType = proposed_target_type(p);
                const int targetWidth = proposed_target_width(p);
                const int targetDec = proposed_target_decimals(p);

                std::cout << "  "
                          << klass
                          << "  "
                          << "max=" << p.maxLen
                          << "  "
                          << "target=" << targetType;

                if (targetType == 'N')
                {
                    std::cout << "(" << targetWidth << "," << targetDec << ")";
                }
                else if (targetType == 'C')
                {
                    std::cout << "(" << targetWidth << ")";
                }
            }

            std::cout << "\n";
        }
    }

    void print_schema_report(const ValidateResult& result)
    {
        std::cout << "\n";
        std::cout << "Proposed DBF Schema\n";

        for (std::size_t i = 0; i < result.normalizedHeaders.size(); ++i)
        {
            const std::string& name = result.normalizedHeaders[i];
            const ColumnProfile& p = result.profiles[i];
            const char targetType = proposed_target_type(p);
            const int targetWidth = proposed_target_width(p);
            const int targetDec = proposed_target_decimals(p);

            std::cout << "  " << name << "  " << targetType;

            if (targetType == 'N')
            {
                std::cout << "(" << targetWidth << "," << targetDec << ")";
            }
            else if (targetType == 'C')
            {
                std::cout << "(" << targetWidth << ")";
            }

            std::cout << "\n";
        }
    }

    void print_create_report(const ValidateResult& result, const std::string& tableName)
    {
        std::cout << "\n";
        std::cout << "Proposed CREATE command\n\n";
        std::cout << "CREATE " << tableName << " (\n";

        for (std::size_t i = 0; i < result.normalizedHeaders.size(); ++i)
        {
            const std::string& name = result.normalizedHeaders[i];
            const ColumnProfile& p = result.profiles[i];
            const char targetType = proposed_target_type(p);
            const int targetWidth = proposed_target_width(p);
            const int targetDec = proposed_target_decimals(p);

            std::cout << "  " << name << " " << targetType;

            if (targetType == 'N')
            {
                std::cout << "(" << targetWidth << "," << targetDec << ")";
            }
            else if (targetType == 'C')
            {
                std::cout << "(" << targetWidth << ")";
            }

            if (i + 1 < result.normalizedHeaders.size())
                std::cout << ",";

            std::cout << "\n";
        }

        std::cout << ")\n";
    }

    ValidateResult run_profile_scan(const std::string& filePath, char delim,
                                    const std::string* nullToken = nullptr,
                                    const std::vector<xbase::FieldDef>* target = nullptr)
    {
        ValidateResult result;

        if (filePath.empty())
        {
            std::cout << "IMPORTSQL requires a file path\n";
            result.ok = false;
            return result;
        }

        std::ifstream in;
        if (!open_text_file(filePath, in))
        {
            std::cout << "Unable to open file: " << filePath << "\n";
            result.ok = false;
            return result;
        }

        DelimitedReader reader{in, delim};
        RowFeed feed;
        if (is_json_format(delim))
        {
            // JSON null is the null token (AIF-206): it never shapes a profile.
            if (nullToken == nullptr)
                nullToken = &kJsonNull;
            result.json = std::make_shared<JsonTable>();
            const bool loaded = delim == 'Q'
                ? load_sqlite_rows(filePath, g_sqlite_table, target, *result.json, result.jsonError)
                : (delim == 'G' || delim == 'S')
                ? load_geojson_rows(filePath, delim == 'S', target, *result.json, result.jsonError)
                : load_json_rows(filePath, delim == 'N', target, *result.json, result.jsonError);
            if (!loaded)
            {
                if (target == nullptr)   // IMPORTSQL FILE prints its own IMPORT: REFUSED
                    std::cout << delimiter_label(delim) << ": REFUSED -- " << result.jsonError << "\n";
                result.ok = false;
                return result;
            }
            feed.json = result.json.get();
        }
        else
        {
            feed.delimited = &reader;
        }

        std::size_t headerLineNumber = 0;
        if (!feed.header(result.headers, headerLineNumber))
        {
            std::cout << "File is empty: " << filePath << "\n";
            result.ok = false;
            return result;
        }

        result.headerColumnCount = result.headers.size();
        result.expectedColumns = result.headers.size();

        result.normalizedHeaders.reserve(result.headers.size());
        for (const std::string& h : result.headers)
            result.normalizedHeaders.push_back(normalize_field_name(h));

        result.profiles.resize(result.headers.size());
        result.nullTokenCells.assign(result.headers.size(), 0);

        result.headerIssue = analyze_header(result.headers);

        if (result.headerIssue.hasEmptyHeaders ||
            result.headerIssue.hasDuplicateNormalizedHeaders)
        {
            result.ok = false;
        }

        std::vector<std::string> fields;
        std::size_t lineNumber = 1;

        while (feed.next(fields, lineNumber))
        {
            ++result.rowsChecked;

            if (fields.size() != result.expectedColumns)
            {
                result.ok = false;
                result.firstBadLine = lineNumber;
                result.actualColumns = fields.size();
                break;
            }

            for (std::size_t i = 0; i < fields.size(); ++i)
            {
                if (nullToken != nullptr && fields[i] == *nullToken)
                {
                    ++result.nullTokenCells[i];
                    continue;
                }
                update_profile(result.profiles[i], fields[i]);
            }
        }

        // GeoJSON (ruling G-a): the geometry is a memo however short it is
        // (a Point is ~40 bytes), so the profile proposes M for GEOMETRY.
        if ((delim == 'G' || delim == 'S') && target == nullptr)
            for (std::size_t i = 0; i < result.headers.size() && i < result.profiles.size(); ++i)
                if (result.headers[i] == "GEOMETRY")
                {
                    result.profiles[i].sawLineBreak = true;
                    result.profiles[i].seenText = true;
                    result.profiles[i].sawAnyNonEmpty = true;
                }

        return result;
    }

    void run_preview_file_profile(const std::string& filePath, char delim)
    {
        const ValidateResult result = run_profile_scan(filePath, delim);
        if (result.headers.empty())
            return;

        std::cout << "Delimiter: " << delimiter_label(delim) << "\n";
        print_columns_report(result.headers, result.normalizedHeaders, &result.profiles);
        print_header_warnings(result.headerIssue);

        std::cout << "\n";
        std::cout << "IMPORTSQL preview profiling hook installed successfully\n";
    }

    void print_validate_report(const ValidateResult& result, char delim)
    {
        std::cout << "Delimiter: " << delimiter_label(delim) << "\n";
        std::cout << "\n";
        std::cout << "Validation Report\n";
        std::cout << "  Header columns: " << result.headerColumnCount << "\n";
        std::cout << "  Data rows checked: " << result.rowsChecked << "\n";

        print_columns_report(result.headers, result.normalizedHeaders, &result.profiles);
        print_header_warnings(result.headerIssue);

        if (result.firstBadLine != 0)
        {
            std::cout << "\n";
            std::cout << "Errors\n";
            std::cout << "  Line " << result.firstBadLine
                      << ": expected " << result.expectedColumns
                      << " column(s), found " << result.actualColumns << "\n";
        }

        std::cout << "\n";
        if (result.ok)
            std::cout << "VALIDATION: OK\n";
        else
            std::cout << "VALIDATION: FAILED\n";
    }

    // nullToken (AIF-169 P2): set when the tail carries NULL AS <token>. A
    // quoted token ('\\N', "NA", '' for an empty cell) loses its quotes.
    char parse_common_options(std::istringstream& iss,
                              std::optional<std::string>* nullToken = nullptr)
    {
        char delim = '|';
        g_sqlite_table.clear();

        std::string kw;
        while (iss >> kw)
        {
            const std::string upperKw = normalize_field_name(kw);
            if (upperKw == "DELIM")
            {
                std::string delimName;
                iss >> delimName;
                if (!delimName.empty())
                    delim = detect_delimiter_from_name(delimName);
            }
            else if (upperKw == "FORMAT")
            {
                // AIF-206 M2: FORMAT JSON | NDJSON (and CSV / PIPE / TAB, the
                // DELIM spellings). An unknown name keeps the default.
                std::string fmt;
                iss >> fmt;
                const std::string f = normalize_field_name(fmt);
                if (f == "JSON") delim = 'J';
                else if (f == "NDJSON" || f == "JSONL") delim = 'N';
                else if (f == "GEOJSON") delim = 'G';                     // AIF-206 M4
                else if (f == "GEOJSONSEQ" || f == "GEOJSONL") delim = 'S';
                else if (f == "CSV") delim = ',';
                else if (f == "PIPE") delim = '|';
                else if (f == "TAB" || f == "TSV") delim = '\t';
                else if (f == "SQLITE")
                {
                    // AIF-206 M3 S3: FORMAT SQLITE TABLE <name>.
                    delim = 'Q';
                    std::string tableKw;
                    if (iss >> tableKw && normalize_field_name(tableKw) == "TABLE")
                    {
                        std::string name;
                        iss >> name;
                        if (name.size() >= 2 && (name.front() == '"' || name.front() == '\'') &&
                            name.back() == name.front())
                            name = name.substr(1, name.size() - 2);
                        g_sqlite_table = name;
                    }
                }
            }
            else if (upperKw == "NULL" && nullToken != nullptr)
            {
                std::string asKw;
                std::string tok;
                iss >> asKw >> tok;
                if (normalize_field_name(asKw) == "AS")
                {
                    if (tok.size() >= 2 &&
                        (tok.front() == '\'' || tok.front() == '"') &&
                        tok.back() == tok.front())
                        tok = tok.substr(1, tok.size() - 2);
                    *nullToken = tok;
                }
            }
        }

        return delim;
    }

    bool normalize_date_for_dbf(const std::string& input, std::string& output)
    {
        if (input.empty())
        {
            output.clear();
            return true;
        }

        if (!dottalkpp::import::is_date_text(input))
            return false;

        output = input.substr(0, 4) + input.substr(5, 2) + input.substr(8, 2);
        return true;
    }

    bool normalize_logical_for_dbf(const std::string& input, std::string& output)
    {
        if (input.empty())
        {
            output.clear();
            return true;
        }

        const std::string u = normalize_field_name(input);

        if (u == "T" || u == "TRUE" || u == "Y" || u == "YES" || u == "1")
        {
            output = "T";
            return true;
        }

        if (u == "F" || u == "FALSE" || u == "N" || u == "NO" || u == "0")
        {
            output = "F";
            return true;
        }

        return false;
    }

    bool convert_field_value(const std::string& input,
                             const ColumnProfile& profile,
                             std::string& output,
                             std::string& error)
    {
        const char targetType = proposed_target_type(profile);
        const int targetWidth = proposed_target_width(profile);
        const int targetDec = proposed_target_decimals(profile);

        (void)targetDec;

        if (targetType == 'C')
        {
            if (static_cast<int>(input.size()) > targetWidth)
            {
                error = "character width overflow";
                return false;
            }

            output = input;
            return true;
        }

        if (targetType == 'N')
        {
            if (input.empty())
            {
                output.clear();
                return true;
            }

            if (!(dottalkpp::import::is_integer_text(input) ||
                  dottalkpp::import::is_decimal_text(input)))
            {
                error = "invalid numeric value";
                return false;
            }

            if (static_cast<int>(input.size()) > targetWidth)
            {
                error = "numeric width overflow";
                return false;
            }

            output = input;
            return true;
        }

        if (targetType == 'D')
        {
            if (!normalize_date_for_dbf(input, output))
            {
                error = "invalid date value";
                return false;
            }
            return true;
        }

        if (targetType == 'L')
        {
            if (!normalize_logical_for_dbf(input, output))
            {
                error = "invalid logical value";
                return false;
            }
            return true;
        }

        if (targetType == 'M')
        {
            output = input;
            return true;
        }

        error = "unsupported target type";
        return false;
    }

    bool current_area_matches_target(xbase::DbArea& area, const std::string& table)
    {
        if (!area.isOpen())
            return false;

        const std::string openStem =
            normalize_field_name(std::filesystem::path(area.filename()).stem().string());

        const std::string targetStem = normalize_field_name(table);

        return openStem == targetStem;
    }

    void run_file_import(xbase::DbArea& area,
                         const std::string& filePath,
                         const std::string& tableName,
                         char delim,
                         const std::string* nullToken = nullptr)
    {
        if (filePath.empty())
        {
            std::cout << "IMPORTSQL FILE requires a source file\n";
            return;
        }

        if (tableName.empty())
        {
            std::cout << "IMPORTSQL FILE requires a target table name\n";
            return;
        }

        if (!current_area_matches_target(area, tableName))
        {
            std::cout << "IMPORTSQL FILE requires target table " << tableName
                      << " to be open in the current area\n";
            std::cout << "Open it first with USE " << tableName << "\n";
            return;
        }

        // FORMAT JSON / NDJSON (AIF-206): JSON has its own null, so the NULL AS
        // option is for delimited text only; keys map to the open table.
        if (is_json_format(delim))
        {
            if (nullToken != nullptr)
            {
                std::cout << "IMPORT: REFUSED\n";
                std::cout << "  NULL AS is for delimited text; " << delimiter_label(delim)
                          << " writes null itself. Nothing was imported.\n";
                return;
            }
            nullToken = &kJsonNull;
        }

        ValidateResult scan = run_profile_scan(filePath, delim, nullToken,
                                               is_json_format(delim) ? &area.fields() : nullptr);

        if (!scan.jsonError.empty())
        {
            std::cout << "IMPORT: REFUSED\n";
            std::cout << "  " << scan.jsonError << ". Nothing was imported.\n";
            return;
        }

        // FORMAT SQLITE, ruling S-c (AIF-206 M3): a SQLite NULL aimed at a
        // field not declared NULL is stored blank, as an empty CSV cell is,
        // and counted -- not refused as a JSON null is. SQLite has NULL in
        // every column by default; refusing would make most real databases
        // unloadable into a classic table.
        if (delim == 'Q' && scan.json)
        {
            std::uint64_t blanked = 0;
            const std::size_t nf = area.fields().size();
            for (auto& row : scan.json->rows)
                for (std::size_t c = 0; c < row.size() && c < nf; ++c)
                    if (row[c] == kJsonNull && !area.fieldIsNullable(static_cast<int>(c + 1)))
                    {
                        row[c].clear();
                        ++blanked;
                    }
            for (std::size_t c = 0; c < scan.nullTokenCells.size() && c < nf; ++c)
                if (!area.fieldIsNullable(static_cast<int>(c + 1)))
                    scan.nullTokenCells[c] = 0;
            if (blanked > 0)
                std::cout << "  NULL stored as blank: " << blanked
                          << " (fields not declared NULL; ruling S-c)\n";
        }

        if (scan.headers.empty())
            return;

        print_header_warnings(scan.headerIssue);

        if (scan.firstBadLine != 0)
        {
            std::cout << "\nErrors\n";
            std::cout << "  Line " << scan.firstBadLine
                      << ": expected " << scan.expectedColumns
                      << " column(s), found " << scan.actualColumns << "\n";
            std::cout << "\nIMPORT: FAILED\n";
            return;
        }

        if (!scan.ok)
        {
            std::cout << "\nIMPORT: FAILED\n";
            return;
        }

        std::ifstream in;
        if (!open_text_file(filePath, in))
        {
            std::cout << "Unable to open file: " << filePath << "\n";
            return;
        }

        DelimitedReader reader{in, delim};
        RowFeed feed;
        if (scan.json)
            feed.json = scan.json.get();     // parsed once, by the scan
        else
            feed.delimited = &reader;
        std::vector<std::string> headerCells;
        std::size_t headerLineNumber = 0;
        if (!feed.header(headerCells, headerLineNumber))
        {
            std::cout << "File is empty: " << filePath << "\n";
            return;
        }

        // PKPOLICY (AIF-156, 2026-09-23, owner ruling): IDENTITY IS HOUSE-OWNED;
        // MEANING IS DATA. A primary key is minted at append and never imported.
        // A source database's key may embed meaning (a VIN does); that meaning is
        // preserved by DEMOTING the source key to an ordinary data column, never
        // by letting it feed the house key. Columns map BY POSITION here (source
        // column i feeds table field i+1), so whether this import would feed the
        // stamped key column is knowable from the column count alone, before any
        // row lands -- and a refusal before the first row costs nothing, the
        // same argument the whole-import fence below stands on.
        int import_pk1 = 0;
        try { import_pk1 = area.primaryFieldIndex(); } catch (...) { import_pk1 = 0; }
        if (import_pk1 >= 1 &&
            scan.expectedColumns >= static_cast<std::size_t>(import_pk1))
        {
            const std::string key_name =
                area.fields()[static_cast<std::size_t>(import_pk1) - 1].name;
            std::cout << "IMPORT: REFUSED\n";
            std::cout << "  " << key_name
                      << " is this table's primary key; keys are minted at append, never imported.\n";
            std::cout << "  Source column " << import_pk1
                      << " would land on it (columns map by position).\n";
            std::cout << "  Demote the source key to a data column (a field named for its meaning,"
                         " e.g. SRC_" << key_name << ") or import into a table whose key"
                         " field sits beyond the imported columns.\n";
            return;
        }

        // AIF-169 P2 (owner card 2026-11-29): NULL AS <token> stores a NULL
        // where the target field is declared NULL. A token cell aimed at a
        // field that cannot hold NULL REFUSES the import, naming field and
        // count, before the first row -- the rule COPY and SQLSEL DML follow.
        // Delimited text has no NULL of its own; without the option every
        // cell is data, exactly as before.
        if (nullToken != nullptr)
        {
            std::string named;
            const std::size_t nf = area.fields().size();
            for (std::size_t i = 0; i < scan.nullTokenCells.size(); ++i)
            {
                const std::uint64_t n = scan.nullTokenCells[i];
                if (n == 0) continue;
                const int f1 = static_cast<int>(i + 1);
                if (i < nf && area.fieldIsNullable(f1))
                    continue;
                if (!named.empty()) named += ", ";
                named += (i < nf ? area.fields()[i].name : scan.normalizedHeaders[i]) +
                         " (" + std::to_string(n) +
                         (n == 1 ? " NULL cell)" : " NULL cells)");
            }
            if (!named.empty())
            {
                std::cout << "IMPORT: REFUSED\n";
                std::cout << "  " << named
                          << ": NULL cannot be stored in a field not declared NULL."
                             " Nothing was imported.\n";
                return;
            }
        }

        // OI-043: ONE FENCE FOR THE WHOLE IMPORT, before the first row.
        //
        // MEASURED 2026-09-19 as the THIRD command-surface door. With a foreign
        // LIVE table lock planted beside the table, APPEND BLANK, SQLSEL INSERT
        // and REPLACE were refused by name -- and this path reported
        // "IMPORT: OK / Rows imported: 1" and left L6A on disk. current_area_
        // matches_target() exists precisely so this can append into the table
        // the session already has open, which is the table another engine may
        // be holding.
        //
        // Taken here rather than per row for the reason cmd_import.cpp records:
        // a refusal costs nothing instead of leaving a partial import, and the
        // per-row append_fenced() calls below BORROW this fence rather than
        // taking N locks.
        cli::fence::TableFence importsql_fence(area);
        if (!importsql_fence.ready)
        {
            std::cout << "IMPORTSQL: table locked (" << importsql_fence.error << ")\n";
            return;
        }

        // OI-077: one field-rule snapshot for the whole import (rule_catalog.hpp).
        // Every row is gated against the rule set as it stood when the fence was
        // taken, instead of re-resolving the rule chain from disk per cell.
        dottalk::constraints::rules::SnapshotScope rule_snapshot;

        // TWO PASSES, ALL OR NOTHING (2026-12-08, Chinook findings F2 and F4;
        // the IMPORT ruling of the same day). PASS ONE reads every line and
        // decides every cell against its TARGET FIELD before anything is
        // appended: the source-profile conversion, then SQL's ISO literal
        // rule for a D or T target (cli/iso_datetime.hpp, the rule SQLSEL
        // INSERT uses), then the same store gate REPLACE and IMPORT use, then
        // the row's constraint gate. One bad cell refuses the whole file, names
        // the line, column and field, and appends nothing. Before this a T
        // target took '1962-02-18 00:00:00' unconverted and stored it BLANK
        // while reporting the row imported, and a constraint refusal on data
        // line 46 left the 45 rows before it in the table.
        struct PlannedRow
        {
            std::size_t lineNumber = 0;
            std::vector<std::string> values;
            std::vector<bool> is_null;
        };
        std::vector<PlannedRow> plan;

        const std::size_t nf = area.fields().size();
        if (scan.expectedColumns > nf)
        {
            std::cout << "IMPORT: REFUSED\n";
            std::cout << "  The file has " << scan.expectedColumns
                      << " column(s) and the table has " << nf
                      << " field(s); columns map by position. Nothing was imported.\n";
            return;
        }

        std::size_t lineNumber = 1;
        std::vector<std::string> fields;
        while (feed.next(fields, lineNumber))
        {
            if (fields.size() != scan.expectedColumns)
            {
                std::cout << "IMPORT: FAILED\n";
                std::cout << "  Line " << lineNumber
                          << ": expected " << scan.expectedColumns
                          << " column(s), found " << fields.size()
                          << ". Nothing was imported.\n";
                return;
            }

            PlannedRow row;
            row.lineNumber = lineNumber;
            row.values.assign(fields.size(), std::string());
            row.is_null.assign(fields.size(), false);

            for (std::size_t i = 0; i < fields.size(); ++i)
            {
                if (nullToken != nullptr && fields[i] == *nullToken)
                {
                    row.is_null[i] = true;   // AIF-169 P2: nullability checked above
                    continue;
                }
                const int f1 = static_cast<int>(i + 1);
                const xbase::FieldDef& fd = area.fields()[i];
                const char t = static_cast<char>(
                    std::toupper(static_cast<unsigned char>(fd.type)));
                auto refuse = [&](const std::string& why) {
                    std::cout << "IMPORT: REFUSED\n";
                    std::cout << "  Line " << lineNumber
                              << ", column " << (i + 1)
                              << " (" << scan.normalizedHeaders[i] << " -> field "
                              << fd.name << "): " << why << ": \"" << fields[i]
                              << "\". Nothing was imported.\n";
                };

                std::string value;
                std::string error;
                if (t == 'C' || t == 'V' || t == 'M')
                {
                    // A text field stores the feed's text as written (2026-12-11, found by the
                    // TPC-DS-derived bundle). The column profile guesses a type from the values
                    // alone, and a column holding only Y and N profiles as logical: converting by
                    // that guess stored 'T'/'F' in a C(1) field, so WHERE x = 'N' matched nothing.
                    // Width and the other field rules are still checked by the store gate below.
                    value = fields[i];
                }
                else if (!convert_field_value(fields[i], scan.profiles[i], value, error))
                {
                    refuse(error);
                    return;
                }
                if (textio::trim(value).empty())
                {
                    row.values[i].clear();   // an empty cell stores a blank, as IMPORT does
                    continue;
                }
                if (t == 'T')
                {
                    std::string why;
                    if (sqlsel::iso_datetime_to_stamp(value, why) == sqlsel::IsoDatetime::Refused)
                    {
                        refuse("invalid datetime for field (" + why + ")");
                        return;
                    }
                }
                else if (t == 'D')
                {
                    value = sqlsel::iso_date_to_dtos(value);
                }
                std::string gate_err;
                dottalk::fieldstore::StoreRefusal refusal;
                if (!dottalk::fieldstore::validate_and_normalize(area, f1, value, gate_err, &refusal))
                {
                    refuse(gate_err.empty() ? std::string("value refused by the field") : gate_err);
                    return;
                }
                row.values[i] = std::move(value);
            }

            // The constraint gate (AIF-156): every column of the row before any
            // append. A NULL passes every value constraint.
            std::vector<std::pair<int, std::string>> row_writes;
            row_writes.reserve(row.values.size());
            for (std::size_t i = 0; i < row.values.size(); ++i)
                if (!row.is_null[i])
                    row_writes.emplace_back(static_cast<int>(i + 1), row.values[i]);

            std::string gate_err;
            int refused_field1 = 0;
            if (!xbase::cli::gateFieldWrites(area, row_writes, &gate_err, &refused_field1))
            {
                std::cout << "IMPORT: REFUSED\n";
                std::cout << "  Line " << lineNumber << ": "
                          << (gate_err.empty() ? std::string("write refused") : gate_err);
                if (refused_field1 >= 1 &&
                    refused_field1 <= static_cast<int>(area.fields().size()))
                    std::cout << " (field "
                              << area.fields()[static_cast<std::size_t>(refused_field1) - 1].name
                              << ")";
                std::cout << ". Nothing was imported.\n";
                return;
            }
            plan.push_back(std::move(row));
        }

        // A MEMO COLUMN NEEDS AN ATTACHED MEMO STORE (AIF-206, 2026-12-16).
        // Measured: DDL CREATE ... SEED CSV opened its new table without the
        // memo attach USE does, so the first memo cell failed in pass two
        // ("memo backend not attached after 0 row(s) were written") and left
        // a blank row behind. Refuse here, before the first append.
        {
            bool memo_column = false;
            for (std::size_t i = 0; i < scan.expectedColumns && i < area.fields().size(); ++i)
            {
                const char ft = static_cast<char>(std::toupper(
                    static_cast<unsigned char>(area.fields()[i].type)));
                if (ft == 'M') { memo_column = true; break; }
            }
            if (memo_column && !plan.empty() &&
                dottalk::cli::memo_field_store::memo_store_for_area(area) == nullptr)
            {
                std::cout << "IMPORT: REFUSED\n";
                std::cout << "  The table has a memo column but no memo store is attached"
                             " (open it with USE). Nothing was imported.\n";
                return;
            }
        }

        // PASS TWO: append. Every cell already passed every gate, so what can
        // still fail here is the disk or the index, and both are reported.
        std::size_t importedRows = 0;
        std::size_t indexMisses = 0;

        // PASS TWO goes through the one row writer (cli/bulk_rows.hpp,
        // bulk-write lane PR 2, 2026-12-14 PT). OI-088 (2026-12-12) measured
        // the per-row loop at about eight seeks, writes and flushes a row (0.8 ms
        // a row on Windows, 201 of 212 s of a TPC-E-derived build); the sink's
        // bulk path writes 4 MiB chunks of byte-identical rows instead
        // (dottalkpp_bulk_append_identical_test). The sink stays per-row when
        // DOTTALK_BULK=0 (DOTTALK_IMPORTSQL_BULK=0 still works), when an index
        // is attached, when the table has a memo field (IMPORTSQL may write
        // memo text), and -- the IMPORTSQL-specific case below -- when a key
        // field the generator would mint lies beyond the imported columns.
        //
        // MINT AT THE LAST NANOSECOND (per-row path). The per-row append is
        // dottalk_append_blank_raw_locked(): it appends under the fence this
        // command already holds (borrowed, not retaken) and runs the key
        // generator APPEND uses, so a stamped key field beyond the imported
        // columns comes out minted rather than blank -- a stamped blank can
        // never be filled. The generator scans the table per append; ruling
        // B-d replaces that scan with a counter in a later PR.
        cli::bulk::Options sink_opts;
        sink_opts.legacy_switch = "DOTTALK_IMPORTSQL_BULK";
        sink_opts.writes_memo_payloads = true;
        {
            std::vector<std::string> minters;
            bool minters_known = true;
            try { minters = unique_reg::list_unique_fields(area); }
            catch (...) { minters_known = false; }
            minters.push_back("SID");
            std::string uncovered;
            for (const std::string& name : minters)
            {
                for (std::size_t i = scan.expectedColumns; uncovered.empty() && i < nf; ++i)
                {
                    std::string a = area.fields()[i].name, b = name;
                    for (char& c : a) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
                    for (char& c : b) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
                    if (a == b) uncovered = a;
                }
                if (!uncovered.empty()) break;
            }
            if (!minters_known)
            {
                sink_opts.force_per_row = true;
                sink_opts.force_reason = "the key-field registry could not be read";
            }
            else if (!uncovered.empty())
            {
                sink_opts.force_per_row = true;
                sink_opts.force_reason = "key field " + uncovered +
                                         " is not imported and must be minted per row";
            }
        }
        sink_opts.per_row_append = [](xbase::DbArea& a) {
            std::uint32_t rn = 0;
            return dottalk_append_blank_raw_locked(a, rn);
        };
        // The raw append and writeCurrent() run no index hooks; put each row's
        // keys into every attached tag (cli/import_index.hpp).
        sink_opts.per_row_after_write = [](xbase::DbArea& a) {
            return cli::importidx::index_appended_row(a);
        };

        if (!plan.empty())
        {
            const std::uint64_t before = area.recCount64();
            cli::bulk::RowSink sink(area, std::move(sink_opts));
            const bool bulk = sink.path() == cli::bulk::Path::Bulk;
            if (!sink.ok())
            {
                std::cout << "IMPORT: FAILED\n";
                std::cout << "  Could not start the " << sink.path_name()
                          << " write; nothing was written\n";
                return;
            }
            auto written = [&]() -> std::uint64_t {
                return bulk ? area.recCount64() - before : sink.rows();
            };
            for (const PlannedRow& row : plan)
            {
                if (!sink.stage())
                {
                    (void)sink.finish();
                    std::cout << "IMPORT: FAILED\n";
                    std::cout << "  Line " << row.lineNumber
                              << (bulk ? ": bulk write failed" : ": appendBlank() failed")
                              << " after " << written() << " row(s) were written\n";
                    return;
                }
                for (std::size_t i = 0; i < row.values.size(); ++i)
                {
                    // MEMO TEXT GOES TO THE MEMO STORE (AIF-206, 2026-12-15 PT).
                    // sink.set() put the cell's TEXT into an x64 memo's 8-byte
                    // object-id slot, so every memo came back empty while the
                    // command reported "Rows imported" and "writes memo text"
                    // (measured on Linux at b92440a, also on the build before
                    // the quoted-CSV change). store_user_value() is the call
                    // IMPORT makes: it writes the text into the .dtx and the
                    // object id into the slot, and passes every other field
                    // straight to set(), which is all sink.set() did. A memo
                    // forces the per-row path (bulk_rows.hpp), so the bulk
                    // chunk never sees it.
                    std::string store_err;
                    const bool ok = row.is_null[i]
                        ? sink.set_null(static_cast<int>(i + 1))
                        : dottalk::cli::memo_field_store::store_user_value(
                              area, static_cast<int>(i + 1), row.values[i], store_err);
                    if (!ok)
                    {
                        (void)sink.finish();
                        std::cout << "IMPORT: FAILED\n";
                        std::cout << "  Line " << row.lineNumber << ", column " << (i + 1)
                                  << " (" << scan.normalizedHeaders[i] << "): "
                                  << (row.is_null[i] ? "NULL not stored"
                                      : (store_err.empty() ? std::string("set() failed") : store_err))
                                  << " after " << written() << " row(s) were written\n";
                        return;
                    }
                }
                if (!sink.commit())
                {
                    (void)sink.finish();
                    std::cout << "IMPORT: FAILED\n";
                    std::cout << "  Line " << row.lineNumber
                              << (bulk ? ": bulk write failed" : ": writeCurrent() failed")
                              << " after " << written() << " row(s) were written\n";
                    return;
                }
            }
            if (!sink.finish())
            {
                std::cout << "IMPORT: FAILED\n";
                std::cout << "  Final bulk write failed after " << written()
                          << " row(s) were written\n";
                return;
            }
            importedRows = static_cast<std::size_t>(written());
            indexMisses = static_cast<std::size_t>(sink.index_misses());
            // Which path wrote the rows, and why when it was not the bulk one.
            std::cout << "IMPORT: write path " << sink.path_name();
            if (!bulk) std::cout << " (" << sink.why_per_row() << ")";
            std::cout << "\n";
        }

        if (indexMisses > 0)
        {
            const int area0 = cli::slot_of_area(&area);
            if (area0 >= 0) dottalk::table::set_stale(area0, true);
            std::cout << "IMPORT: WARNING -- " << indexMisses
                      << " imported row(s) are not in the attached index; the order is"
                         " marked stale. Rebuild it (BUILDLMDB YES for a CDX, REINDEX"
                         " otherwise) before relying on it.\n";
        }

        std::cout << "\n";
        std::cout << "IMPORT: OK\n";
        std::cout << "  Rows imported: " << importedRows << "\n";
        g_importsql_last_file_ok = true;
    }
}

static void print_importsql_usage_contract()
{
    std::cout
        << "Usage:\n"
        << "  IMPORTSQL USAGE\n"
        << "  IMPORTSQL PREVIEW <file> [DELIM PIPE|TAB|COMMA]\n"
        << "  IMPORTSQL VALIDATE <file> [DELIM PIPE|TAB|COMMA]\n"
        << "  IMPORTSQL SCHEMA <file> [DELIM PIPE|TAB|COMMA]\n"
        << "  IMPORTSQL CREATE <file> TO <table> [DELIM PIPE|TAB|COMMA]\n"
        << "  IMPORTSQL FILE <file> TO <table> [DELIM PIPE|TAB|COMMA | FORMAT JSON|NDJSON] [NULL AS <token>]\n"
        << "  IMPORTSQL FILE <db> TO <table> FORMAT SQLITE TABLE <sqlite-table>\n"
        << "  IMPORTSQL FILE <file> TO <table> FORMAT GEOJSON|GEOJSONSEQ\n"
        << "  IMPORTSQL SCHEMA <file> FORMAT JSON|NDJSON|GEOJSON|GEOJSONSEQ\n"
        << "  IMPORTSQL MAP <subcommand> <mapfile>\n"
        << "Examples:\n"
        << "  IMPORTSQL PREVIEW data\\students.psv\n"
        << "  IMPORTSQL VALIDATE data\\students.csv DELIM COMMA\n"
        << "  IMPORTSQL CREATE data\\students.psv TO students\n"
        << "  IMPORTSQL FILE data\\students.psv TO students\n"
        << "Notes:\n"
        << "  - IMPORTSQL USAGE returns before file or table work.\n"
        << "  - PREVIEW/VALIDATE/SCHEMA read input files.\n"
        << "  - CREATE/FILE may create tables and import records.\n"
        << "  - FORMAT SQLITE TABLE <t> reads one SQLite table read-only; columns map to\n"
        << "    fields by name as JSON keys do; BLOB refused; NULL into a field not\n"
        << "    declared NULL is stored blank and counted.\n"
        << "  - FORMAT JSON (one array of flat objects) or NDJSON (one object per line)\n"
        << "    maps keys to fields by name; an unknown key, a nested value, a value of\n"
        << "    the wrong JSON type and null into a non-NULL field are refused.\n"
        << "  - FORMAT GEOJSON (a FeatureCollection or one Feature, RFC 7946) or\n"
        << "    GEOJSONSEQ (one Feature per line, RFC 8142): one feature is one row;\n"
        << "    flat properties by key, the feature id into ID, the geometry as its\n"
        << "    own GeoJSON text in memo GEOMETRY (null geometry is NULL). WGS84 only;\n"
        << "    nested properties, other crs, open rings, bad positions and extra\n"
        << "    members are refused; bbox is not stored.\n"
        << "  - FILE never imports into a declared PRIMARY key: an import whose\n"
        << "    columns would land on it is refused before the first row, and a\n"
        << "    key field beyond the imported columns is minted at append.\n"
        << "    Import a source key as an ordinary data column instead.\n";
}

static void print_exportsql_usage_contract()
{
    std::cout
        << "Usage:\n"
        << "  EXPORTSQL USAGE\n"
        << "  EXPORTSQL PREVIEW <table>\n"
        << "  EXPORTSQL FILE <table> TO <file>\n"
        << "Examples:\n"
        << "  EXPORTSQL PREVIEW students\n"
        << "  EXPORTSQL FILE students TO tmp\\students.sql\n"
        << "Notes:\n"
        << "  - EXPORTSQL USAGE returns before file or table work.\n";
}

static bool import_export_sql_usage_token_contract(std::string tok)
{
    std::transform(tok.begin(), tok.end(), tok.begin(),
        [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    return tok == "USAGE" || tok == "HELP" || tok == "?";
}
bool importsql_last_file_ok()
{
    return g_importsql_last_file_ok;
}

void cmd_IMPORTSQL(xbase::DbArea& area, std::istringstream& iss)
{
    g_importsql_last_file_ok = false;
    // IMPORTSQL_USAGE_CONTRACT_BRANCH
    {
        const std::streampos usage_pos = iss.tellg();
        std::string usage_tok;
        if (iss >> usage_tok) {
            iss.clear();
            if (usage_pos != std::streampos(-1)) {
                iss.seekg(usage_pos);
            }

            if (import_export_sql_usage_token_contract(usage_tok)) {
                print_importsql_usage_contract();
                return;
            }
        } else {
            iss.clear();
            if (usage_pos != std::streampos(-1)) {
                iss.seekg(usage_pos);
            }
        }
    }

    (void)area;

    std::cout << "IMPORTSQL command invoked\n";

    std::string subcmd;
    iss >> subcmd;

    if (subcmd.empty())
    {
        std::cout << "Usage:\n";
        std::cout << "  IMPORTSQL PREVIEW <file> [DELIM PIPE|TAB|COMMA]\n";
        std::cout << "  IMPORTSQL VALIDATE <file> [DELIM PIPE|TAB|COMMA]\n";
        std::cout << "  IMPORTSQL SCHEMA <file> [DELIM PIPE|TAB|COMMA]\n";
        std::cout << "  IMPORTSQL CREATE <file> TO <table> [DELIM PIPE|TAB|COMMA]\n";
        std::cout << "  IMPORTSQL FILE <file> TO <table> [DELIM PIPE|TAB|COMMA | FORMAT JSON|NDJSON] [NULL AS <token>]\n";
        std::cout << "  IMPORTSQL MAP <subcommand> <mapfile>\n";
        return;
    }

    std::string mode = normalize_field_name(subcmd);

    if (mode == "IMPORTSQL")
    {
        iss >> subcmd;
        if (subcmd.empty())
        {
            std::cout << "Usage:\n";
            std::cout << "  IMPORTSQL PREVIEW <file> [DELIM PIPE|TAB|COMMA]\n";
            std::cout << "  IMPORTSQL VALIDATE <file> [DELIM PIPE|TAB|COMMA]\n";
            std::cout << "  IMPORTSQL SCHEMA <file> [DELIM PIPE|TAB|COMMA]\n";
            std::cout << "  IMPORTSQL CREATE <file> TO <table> [DELIM PIPE|TAB|COMMA]\n";
            std::cout << "  IMPORTSQL FILE <file> TO <table> [DELIM PIPE|TAB|COMMA | FORMAT JSON|NDJSON] [NULL AS <token>]\n";
            std::cout << "  IMPORTSQL MAP <subcommand> <mapfile>\n";
            return;
        }
        mode = normalize_field_name(subcmd);
    }

    if (mode == "PREVIEW")
    {
        std::string file;
        iss >> file;
        const char delim = parse_common_options(iss);

        std::cout << "Mode: PREVIEW\n";
        if (!file.empty())
            std::cout << "File: " << file << "\n";

        run_preview_file_profile(file, delim);
    }
    else if (mode == "VALIDATE")
    {
        std::string file;
        iss >> file;
        const char delim = parse_common_options(iss);

        std::cout << "Mode: VALIDATE\n";
        if (!file.empty())
            std::cout << "File: " << file << "\n";

        const ValidateResult result = run_profile_scan(file, delim);
        print_validate_report(result, delim);
    }
    else if (mode == "SCHEMA")
    {
        std::string file;
        iss >> file;
        const char delim = parse_common_options(iss);

        std::cout << "Mode: SCHEMA\n";
        if (!file.empty())
            std::cout << "File: " << file << "\n";

        const ValidateResult result = run_profile_scan(file, delim);
        std::cout << "Delimiter: " << delimiter_label(delim) << "\n";
        print_header_warnings(result.headerIssue);

        if (result.firstBadLine != 0)
        {
            std::cout << "\nErrors\n";
            std::cout << "  Line " << result.firstBadLine
                      << ": expected " << result.expectedColumns
                      << " column(s), found " << result.actualColumns << "\n";
            std::cout << "\nSCHEMA: FAILED\n";
            return;
        }

        if (!result.ok)
        {
            std::cout << "\nSCHEMA: FAILED\n";
            return;
        }

        print_schema_report(result);

        std::cout << "\nSCHEMA: OK\n";
    }
    else if (mode == "CREATE")
    {
        std::string file;
        std::string toKw;
        std::string table;
        iss >> file >> toKw >> table;

        const char delim = parse_common_options(iss);

        std::cout << "Mode: CREATE\n";
        if (!file.empty())
            std::cout << "File: " << file << "\n";
        if (!table.empty())
            std::cout << "Target: " << table << "\n";
        std::cout << "Delimiter: " << delimiter_label(delim) << "\n";

        if (normalize_field_name(toKw) != "TO")
        {
            std::cout << "\nCREATE: FAILED\n";
            std::cout << "  Expected syntax: IMPORTSQL CREATE <file> TO <table>\n";
            return;
        }

        const ValidateResult result = run_profile_scan(file, delim);

        print_header_warnings(result.headerIssue);

        if (result.firstBadLine != 0)
        {
            std::cout << "\nErrors\n";
            std::cout << "  Line " << result.firstBadLine
                      << ": expected " << result.expectedColumns
                      << " column(s), found " << result.actualColumns << "\n";
            std::cout << "\nCREATE: FAILED\n";
            return;
        }

        if (!result.ok)
        {
            std::cout << "\nCREATE: FAILED\n";
            return;
        }

        print_create_report(result, table);

        std::cout << "\nCREATE: OK\n";
    }
    else if (mode == "FILE")
    {
        std::string file;
        std::string toKw;
        std::string table;
        iss >> file >> toKw >> table;

        std::optional<std::string> nullToken;
        const char delim = parse_common_options(iss, &nullToken);

        std::cout << "Mode: FILE\n";
        if (!file.empty())
            std::cout << "File: " << file << "\n";
        if (!table.empty())
            std::cout << "Target: " << table << "\n";
        std::cout << "Delimiter: " << delimiter_label(delim) << "\n";

        if (normalize_field_name(toKw) != "TO")
        {
            std::cout << "\nIMPORT: FAILED\n";
            std::cout << "  Expected syntax: IMPORTSQL FILE <file> TO <table>\n";
            return;
        }

        if (nullToken)
            std::cout << "NULL token: '" << *nullToken << "'\n";
        run_file_import(area, file, table, delim, nullToken ? &*nullToken : nullptr);
    }
    else if (mode == "MAP")
    {
        std::string sub;
        std::string mapfile;

        iss >> sub >> mapfile;

        std::cout << "Mode: MAP\n";
        if (!sub.empty())
            std::cout << "Map subcommand: " << sub << "\n";
        if (!mapfile.empty())
            std::cout << "Map file: " << mapfile << "\n";

        std::cout << "MAP hook installed successfully (implementation pending)\n";
    }
    else
    {
        std::cout << "Unknown IMPORTSQL subcommand: " << subcmd << "\n";
    }
}

// @dottalk.usage v1
// owner: DOT|EXPORTSQL
// command: EXPORTSQL
// category: export
// status: supported-stub-mixed
// noargs: usage
// effect: export-preview-file
// mutates: filesystem depending-on-subcommand
// usage-access: EXPORTSQL USAGE
// summary:
//   Preview SQL export output and expose the file-export command surface.
//
// usage:
//   EXPORTSQL USAGE
//   EXPORTSQL PREVIEW <table>
//   EXPORTSQL FILE <table> TO <file>
//
// examples:
//   EXPORTSQL PREVIEW students
//   EXPORTSQL FILE students TO tmp\students.sql
//
// notes:
//   EXPORTSQL USAGE returns before file or table work.
//   EXPORTSQL hooks are currently preview/file command surfaces.
//
// risk:
//   writes_filesystem: EXPORTSQL FILE
//   mutates_table_data: no
//
// related:
//   IMPORTSQL
//   COPY
//   SQL
//
void cmd_EXPORTSQL(xbase::DbArea& area, std::istringstream& iss)
{
    // EXPORTSQL_USAGE_CONTRACT_BRANCH
    {
        const std::streampos usage_pos = iss.tellg();
        std::string usage_tok;
        if (iss >> usage_tok) {
            iss.clear();
            if (usage_pos != std::streampos(-1)) {
                iss.seekg(usage_pos);
            }

            if (import_export_sql_usage_token_contract(usage_tok)) {
                print_exportsql_usage_contract();
                return;
            }
        } else {
            iss.clear();
            if (usage_pos != std::streampos(-1)) {
                iss.seekg(usage_pos);
            }
        }
    }

    (void)area;

    std::cout << "EXPORTSQL command invoked\n";

    std::string subcmd;
    iss >> subcmd;

    if (subcmd.empty())
    {
        std::cout << "Usage:\n";
        std::cout << "  EXPORTSQL PREVIEW <table>\n";
        std::cout << "  EXPORTSQL FILE <table> TO <file>\n";
        return;
    }

    std::string mode = normalize_field_name(subcmd);

    if (mode == "EXPORTSQL")
    {
        iss >> subcmd;
        if (subcmd.empty())
        {
            std::cout << "Usage:\n";
            std::cout << "  EXPORTSQL PREVIEW <table>\n";
            std::cout << "  EXPORTSQL FILE <table> TO <file>\n";
            return;
        }
        mode = normalize_field_name(subcmd);
    }

    if (mode == "PREVIEW")
    {
        std::string table;
        iss >> table;

        std::cout << "Mode: PREVIEW\n";
        if (!table.empty())
            std::cout << "Table: " << table << "\n";

        std::cout << "EXPORTSQL PREVIEW hook installed successfully (implementation pending)\n";
    }
    else if (mode == "FILE")
    {
        std::string table;
        std::string to_kw;
        std::string file;

        iss >> table >> to_kw >> file;

        std::cout << "Mode: FILE\n";
        if (!table.empty())
            std::cout << "Table: " << table << "\n";
        if (!to_kw.empty())
            std::cout << "Keyword: " << to_kw << "\n";
        if (!file.empty())
            std::cout << "File: " << file << "\n";

        std::cout << "EXPORTSQL FILE hook installed successfully (implementation pending)\n";
    }
    else
    {
        std::cout << "Unknown EXPORTSQL subcommand: " << subcmd << "\n";
    }
}
