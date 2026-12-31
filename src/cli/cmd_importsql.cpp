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
//   IMPORTSQL FILE <file> TO <table> FORMAT SDF [(<field> <first>-<last>, ...)] [NULL AS <token>]
//   IMPORTSQL FILE <db> TO <table> FORMAT SQLITE TABLE <sqlite-table>
//   IMPORTSQL FILE <file> TO <table> FORMAT GEOJSON|GEOJSONSEQ
//   IMPORTSQL FILE <file.vcf> TO <table> FORMAT VCARD|VCARDPROP
//   IMPORTSQL FILE <file.ged> TO <table> FORMAT GEDLINE|GEDINDI|GEDFAM|GEDCHILD
//   IMPORTSQL FILE <alias> TO <table> FORMAT ODBC TABLE <source-table>
//   IMPORTSQL FILE <alias> TO <table> FORMAT ODBC QUERY <select ...>
//   IMPORTSQL MAP CHECK <mapfile> <file> TO <table>
//   IMPORTSQL MAP LOAD <mapfile> <file> TO <table>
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
//   DEFAULT AND REQUIRED RULES APPLY (AIF-184 RD2, 2026-12-23 PT), also to
//   DDL CREATE ... SEED. A field with no column in the file gets its DEFAULT;
//   a column that is there but empty keeps the blank. A REQUIRED field left
//   blank refuses the whole file before the first row, naming line and field.
//
//   BLOB FIELDS (W, DQ-0084 B3, 2026-12-18 PT). The target field type
//   decides. A W field takes a SQLite BLOB cell's bytes, or base64 text
//   (RFC 4648, strict: a bad cell refuses the whole load, naming line,
//   column and field) from CSV/PIPE/TAB, or {"base64": "..."} from JSON and
//   NDJSON; SET BLOBMAX applies. A SQLite BLOB into any other field, and
//   SQLite text into a W field, are refused by name. After the write path
//   line one check line per BLOB field, the same line EXPORT prints:
//   IMPORT: BLOB <f>: <n> value(s), <bytes> byte(s), <k> NULL, sha256 <hex>.
//   FORMAT ODBC binary columns: phase B3b. Graded by REGRESSION BLOB_B3.
//
//   FORMAT ODBC READS AN OPEN ODBC CONNECTION (AIF-205 C1, 2026-12-16 PT).
//   <alias> names a connection the ODBC command opened; TABLE <t> or QUERY
//   <select> is the rest of the line, so FORMAT is the last option. The rows
//   come from a reader the ODBC command plugs in (importsql_ext, see
//   cmd_importsql.hpp) and go through this same writer: columns map to fields
//   by name as FORMAT SQLITE, NULL into a field not declared NULL is stored
//   blank and counted, all-or-nothing. A build without the ODBC client
//   refuses FORMAT ODBC by name. Graded by REGRESSION ODBC_CLIENT.
//
//   THE HEADER NAMES DECIDE WHICH FIELD A COLUMN FEEDS (2026-12-23 PT), for
//   COMMA, PIPE and TAB as for every other FORMAT. When every name is a field,
//   columns go by name in any order, and a field without a column stays blank.
//   A name that is no field loads by position with a NOTE, as long as the known
//   names sit at their own place; otherwise the file is refused. The first line
//   is always the header. Graded by REGRESSION IMPORTSQL_HEADER.
//
//   FORMAT SDF READS LINES OF FIXED WIDTH (2026-12-31 PT, AIF-206). SDF is what
//   EXPORT ... SDF writes: no header, no separators, each column at its own
//   places. Alone it takes the places EXPORT gives the open table, so a file
//   goes out and comes back. For somebody else's file, name them, counted from
//   1 and both ends included: FORMAT SDF (BOOK 1-6, TITLE 7-36, - 37-40). A
//   name must be a field; - reads past places nobody needs. Text at a place
//   nobody named refuses the file, naming the line and the place, because that
//   is how a wrong layout shows itself. Places count bytes, as EXPORT does. A
//   text field keeps its leading spaces and loses the padding after it; other
//   values lose both. A short line is short of blanks; an empty line and a
//   DOS end mark (^Z) are passed over; blanks up to the last place are a row. NULL AS '' makes a blank cell NULL. Then
//   every rule of IMPORTSQL FILE holds: all or nothing, the key, the fence.
//   PREVIEW, VALIDATE and SCHEMA take SDF too, and there the places are needed.
//   Graded by REGRESSION SDF_IMPORT.
//
//   MAP READS SOMEBODY ELSE'S FILE BY A MAP FILE (2026-12-31 PT, DQ-0413; OI-075:
//   until then MAP printed its words and reported success). The map file names
//   the format, which of their columns feeds which field, how days and amounts
//   are written, codes to change, columns left out, and the rows and totals the
//   file must have; include/cli/import_map.hpp lists it all. Nothing is guessed
//   or dropped in silence: a column, value, count or total the map does not
//   account for refuses the file, and the first eight lines that are wrong are
//   named at once. A file name with a space goes in double quotes. An empty cell is NULL in a field declared NULL
//   and blank elsewhere. CHECK goes through every step of LOAD but the writing,
//   and shows each field with its column and first value. LOAD then keeps every
//   rule of IMPORTSQL FILE: all or nothing, the key, the fence.
//   Graded by REGRESSION IMPORT_MAP.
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
//   IMPORTSQL FILE old\BOOKS.DAT TO BOOKS FORMAT SDF (BOOK 1-6, TITLE 7-36)
//   IMPORTSQL MAP CHECK old\books.map old\BOOKS.DAT TO BOOKS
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

#include "cli/key_index.hpp"
#include "cli/row_key_plan.hpp"
#include <set>
#include "cmd_importsql.hpp"

#include <algorithm>
#include <iomanip>
#include "csv.hpp"
#include <memory>
#include <nlohmann/json.hpp>

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <initializer_list>
#include "cli/new_row.hpp"
#include "cli/geojson_tree.hpp"
#include "cli/vcard_parse.hpp"
#include "cli/gedcom_parse.hpp"
#include <optional>
#include <string>
#include <map>
#include <unordered_map>
#include <vector>

#include "import/import_normalize.hpp"
#include "import/import_profile.hpp"
#include "xbase.hpp"
#include "xbase_cli.hpp"
#include "cli/append_fence.hpp"
#include "cli/import_map.hpp"        // MAP CHECK|LOAD: the map file
#include "cli/fixed_width_row.hpp"   // FORMAT SDF: the places EXPORT ... SDF uses
#include "cli/rule_catalog.hpp"
#include "cli/append_support.hpp"
#include "cli/field_store_validation.hpp"
#include "cli/bulk_rows.hpp"
#include "cli/memo_field_store.hpp"
#include "cli/base64.hpp"            // DQ-0084 B3: BLOB bytes as base64 in text cells
#include "cli/blob_tally.hpp"
#include "cli/cmd_copy_memo.hpp"      // DQ-0084 B3: cli::blob_object_for_bytes
#include "security/sha256.hpp"
#include "xbase/x64_memo_slot.hpp"
#include "xbase/x64_blob_limits.hpp"
#include "cli/import_index.hpp"
#include "cli/import_rounding.hpp"   // T values rounded to milliseconds, reported
#include "cli/iso_datetime.hpp"
#include "cli/table_state.hpp"
#include "cli/unique_registry.hpp"
#include "textio.hpp"
#include "workarea_util.hpp"
#include "cli/command_output.hpp"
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
    using dottalk::helpdata::MessageId;
    using cli::cmdout::message_text;

    // Preserve the stream representation of field type codes, paths and counts.
    template<class T>
    std::string display_value(const T& value)
    {
        std::ostringstream out;
        out << value;
        return out.str();
    }

    // Whether the last IMPORTSQL FILE ended in "IMPORT: OK" (AIF-206). DDL
    // CREATE ... SEED CSV runs IMPORTSQL FILE and needs to know whether it
    // worked; before this it judged only by a non-zero row count, so a load
    // that failed after one row reported DDL CREATE DBF: OK.
    bool g_importsql_last_file_ok = false;

    // FORMAT SQLITE TABLE <name> (AIF-206 M3 S3): the SQLite table to read,
    // set by parse_common_options for the command being parsed.
    std::string g_sqlite_table;
    std::size_t g_gedcom_dangling = 0;   // FORMAT GED*: pointers to ids not in the file

    // External row sources (AIF-205 C1): FORMAT <NAME> <spec> plugged in by a
    // component (ODBC). g_ext_name/g_ext_spec are set by parse_common_options.
    std::map<std::string, importsql_ext::Reader>& ext_registry()
    {
        static std::map<std::string, importsql_ext::Reader> r;
        return r;
    }
    std::map<std::string, importsql_ext::Describer>& ext_describers()
    {
        static std::map<std::string, importsql_ext::Describer> d;
        return d;
    }
    std::string g_ext_name;
    std::string g_ext_spec;

    // FORMAT SDF: the places as typed, and the columns made of them.
    std::string g_sdf_spec;
    struct SdfColumn
    {
        std::string name;        // "-" is read past
        std::size_t first = 0;   // from 0
        std::size_t last = 0;    // one past the end
        bool text = false;       // keeps its leading spaces
    };
    std::vector<SdfColumn> g_sdf_columns;

    cli::import_map::Map* g_map = nullptr;   // MAP: set while its file is read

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
        case ';':  return "SEMICOLON";
        case 'J':  return "JSON";
        case 'N':  return "NDJSON";
        case 'Q':  return "SQLITE";
        case 'G':  return "GEOJSON";
        case 'S':  return "GEOJSONSEQ";
        case 'V':  return "VCARD";
        case 'W':  return "VCARDPROP";
        case 'L':  return "GEDLINE";
        case 'I':  return "GEDINDI";
        case 'F':  return "GEDFAM";
        case 'C':  return "GEDCHILD";
        case 'D':  return "SDF";
        case 'X':  return g_ext_name.empty() ? std::string("EXTERNAL") : g_ext_name;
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
        std::string sdfError = {};   // why an SDF line was refused; next() is false then

        // One SDF line. Text at a place no column covers refuses the file.
        bool next_sdf(std::string& record, std::size_t& startLine)
        {
            while (std::getline(in, record))
            {
                strip_trailing_cr(record);
                startLine = ++physicalLines;
                if (startLine == 1 && record.compare(0, 3, "\xEF\xBB\xBF") == 0)
                    record.erase(0, 3);
                if (!record.empty() && record.back() == '\x1A')
                    record.pop_back();
                // A line of blanks as long as the places is a row of blanks, as
                // EXPORT writes one; a shorter one is an empty line.
                if (record.find_first_not_of(' ') == std::string::npos
                    && (record.empty() || record.size() < g_sdf_columns.back().last))
                    continue;
                std::size_t at = 0;
                auto stray = [&](std::size_t end) {
                    at = record.find_first_not_of(' ', at);
                    return at != std::string::npos && at < end;
                };
                bool bad = false;
                for (const SdfColumn& c : g_sdf_columns)   // sorted, no overlap
                {
                    if (at < record.size() && stray(c.first)) { bad = true; break; }
                    at = std::max(c.last, std::min(at, record.size()));
                }
                if (bad || (at < record.size() && stray(record.size())))
                {
                    sdfError = message_text(MessageId::ImportSqlSdfStray,
                        {{"arg1", display_value(startLine)},
                         {"arg2", display_value(at + 1)},
                         {"arg3", display_value(textio::trim(record.substr(at, 30)))}});
                    return false;
                }
                return true;
            }
            return false;
        }

        bool next(std::string& record, std::size_t& startLine)
        {
            if (delim == 'D')
                return next_sdf(record, startLine);
            if (delim == ',' || delim == ';')   // a quoted cell may hold a line break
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
            if (delim == 'D')
            {
                std::vector<std::string> cells;
                for (const SdfColumn& c : g_sdf_columns)
                {
                    if (c.name == "-") continue;
                    std::string cell = c.first < record.size()
                        ? record.substr(c.first, c.last - c.first) : std::string();
                    if (c.text) cell.erase(cell.find_last_not_of(' ') + 1);
                    else cell = textio::trim(cell);
                    cells.push_back(std::move(cell));
                }
                return cells;
            }
            if (delim == ';')
                return cli::import_map::split_quoted(record, delim);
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
        bool binary(json::binary_t&) { return fail(message_text(MessageId::ImportSqlBinaryJson)); }
        bool start_object(std::size_t)
        {
            if (depth_ == record_depth())
            {
                ++depth_;
                records.emplace_back();
                return true;
            }
            // DQ-0084 B3 (ruling B-m): a BLOB value is the one nested object
            // allowed, {"base64": "<RFC 4648 text>"}, as EXPORT JSON writes it.
            if (depth_ == record_depth() + 1 && !in_b64_)
            {
                ++depth_;
                in_b64_ = true;
                b64_key_ = key_;
                b64_has_ = false;
                b64_text_.clear();
                return true;
            }
            return fail(depth_ < record_depth() ? message_text(MessageId::ImportSqlExpectedArray)
                                                : message_text(MessageId::ImportSqlNestedObject));
        }
        bool key(std::string& k)
        {
            if (in_b64_)
            {
                if (k != "base64" || b64_has_)
                    return fail(message_text(MessageId::ImportSqlNestedObject));   // a BLOB is {"base64": "..."}
                return true;
            }
            for (const auto& kv : records.back())
                if (kv.first == k)
                    return fail(message_text(MessageId::ImportSqlDuplicateKey, {{"arg1", display_value(k)}}));
            key_ = k;
            return true;
        }
        bool end_object()
        {
            --depth_;
            if (in_b64_)
            {
                in_b64_ = false;
                if (!b64_has_)
                    return fail(message_text(MessageId::ImportSqlEmptyBlob, {{"arg1", display_value(b64_key_)}}));
                records.back().emplace_back(b64_key_, JsonCell{'x', std::move(b64_text_)});
            }
            return true;
        }
        bool start_array(std::size_t)
        {
            if (top_is_array && depth_ == 0) { ++depth_; return true; }
            return fail(depth_ == 0 ? message_text(MessageId::ImportSqlExpectedObjectLine)
                                    : message_text(MessageId::ImportSqlArrayValue));
        }
        bool end_array() { --depth_; return true; }
        bool parse_error(std::size_t pos, const std::string&, const nlohmann::detail::exception& ex)
        {
            if (error.empty())
                error = message_text(MessageId::ImportSqlInvalidJson,
                    {{"arg1", std::to_string(pos)},
                     {"arg2", display_value(ex.what())}});
            return false;
        }

    private:
        int depth_ = 0;
        std::string key_;
        bool in_b64_ = false;     // inside {"base64": ...} (DQ-0084 B3)
        bool b64_has_ = false;
        std::string b64_key_, b64_text_;
        int record_depth() const { return top_is_array ? 1 : 0; }
        bool fail(const std::string& why) { if (error.empty()) error = why; return false; }
        bool value(JsonCell c)
        {
            if (in_b64_)
            {
                if (c.kind != 's')
                    return fail(message_text(MessageId::ImportSqlBase64String,
                        {{"arg1", display_value(b64_key_)}}));
                b64_has_ = true;
                b64_text_ = std::move(c.text);
                return true;
            }
            if (depth_ != record_depth() + 1)
                return fail(depth_ <= record_depth() ? message_text(MessageId::ImportSqlBareValue)
                                                     : message_text(MessageId::ImportSqlNestedValue));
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
        case 'x': return t == 'W';   // DQ-0084 B3: {"base64": "..."} is a BLOB value
        case 'n': return t == 'N' || t == 'F' || t == 'I' || t == 'B' || t == 'Y';
        case 'b': return t == 'L';
        default:  return false;
        }
    }

    std::string json_kind_name(char kind)
    {
        switch (kind)
        {
        case 's': return message_text(MessageId::ImportSqlStringValue);
        case 'n': return message_text(MessageId::ImportSqlNumberValue);
        case 'b': return "true/false";
        case 'x': return message_text(MessageId::ImportSqlBlobValue);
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
            error = message_text(MessageId::ImportSqlCannotOpen, {{"arg1", display_value(filePath)}});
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
                    error = message_text(MessageId::ImportSqlLine) + std::to_string(physical) + ": " +
                            (sax.error.empty() ? message_text(MessageId::ImportSqlExpectedObject) : sax.error);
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
                error = message_text(MessageId::ImportSqlRecord) + std::to_string(sax.records.size()) + ": " +
                        (sax.error.empty() ? message_text(MessageId::ImportSqlExpectedArray) : sax.error);
                return false;
            }
            records = std::move(sax.records);
            for (std::size_t r = 0; r < records.size(); ++r)
                lines.push_back(r + 1);
        }

        return map_json_records(records, lines, ndjson ? message_text(MessageId::ImportSqlLine) : message_text(MessageId::ImportSqlRecord), target, out, error);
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
                                message_text(MessageId::ImportSqlUnknownKey, {{"arg1", display_value(kv.first)}});
                        return false;
                    }
                    const xbase::FieldDef& fd = (*target)[it->second];
                    if (!json_kind_suits(kv.second.kind, fd.type))
                    {
                        error = where + std::to_string(lines[r]) +
                                message_text(MessageId::ImportSqlTypeMismatch,
                                    {{"arg1", display_value(kv.first)},
                                     {"arg2", display_value(json_kind_name(kv.second.kind))},
                                     {"arg3", std::string(1, fd.type)},
                                     {"arg4", display_value(fd.name)}});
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
    //   * A BLOB goes into a BLOB field (x64 W, DQ-0084 B3, ruling B-m): the
    //     reader hands the row writer its bytes as base64, the one way a W
    //     cell travels in every format, and the writer stores them as a
    //     Binary object. A BLOB into any other field, and a non-BLOB value
    //     into a W field, are refused by name (text is not bytes).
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
            error = message_text(MessageId::ImportSqlSqliteTable);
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
                            bad = message_text(MessageId::ImportSqlUnknownColumn,
                                {{"arg1", display_value(c.name)}});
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
                    const bool to_blob = target != nullptr &&
                        std::toupper(static_cast<unsigned char>((*target)[colToCell[c]].type)) == 'W';
                    if (v.kind == sq::CellKind::Blob && !to_blob)
                    {
                        bad = message_text(MessageId::ImportSqlBlobTarget,
                            {{"arg1", display_value(rowNo)},
                             {"arg2", display_value(cols[c].name)},
                             {"arg3", target ? message_text(MessageId::ImportSqlNotBlobField, {{"arg1", (*target)[colToCell[c]].name}}) : std::string()}});
                        return false;
                    }
                    if (to_blob && v.kind != sq::CellKind::Blob && v.kind != sq::CellKind::Null)
                    {
                        bad = message_text(MessageId::ImportSqlExpectedBlob,
                            {{"arg1", std::to_string(rowNo)},
                             {"arg2", display_value(cols[c].name)},
                             {"arg3", display_value((*target)[colToCell[c]].name)}});
                        return false;
                    }
                    if (v.kind == sq::CellKind::Blob)
                        cells[colToCell[c]] = cli_base64::encode(v.text);
                    else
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
                error = message_text(MessageId::ImportSqlMissingTable,
                    {{"arg1", display_value(table)},
                     {"arg2", display_value(filePath)}});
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
                error = message_text(MessageId::ImportSqlMissingTable,
                    {{"arg1", display_value(table)},
                     {"arg2", display_value(filePath)}});
                return false;
            }
            if (target == nullptr) out.header = names;
            else
                for (const auto& n : names)
                {
                    auto it = fieldOf.find(normalize_field_name(n));
                    if (it == fieldOf.end())
                    {
                        error = message_text(MessageId::ImportSqlUnknownColumn, {{"arg1", display_value(n)}});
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
    // The number-keeping JSON tree and the geometry checks (rulings G-a,
    // G-d, G-e, G-f) live in cli/geojson_tree.hpp, shared with EXPORT ...
    // GEOJSON so a file EXPORT writes always re-seeds here.
    using cli_geojson::JNode;
    using cli_geojson::LexemeTreeSax;
    using cli_geojson::geo_dump;
    using cli_geojson::geo_crs_ok;
    using cli_geojson::geo_members_ok;
    using cli_geojson::geo_geometry;

    // One Feature -> one flat record: properties, then id, then GEOMETRY.
    bool geo_feature(const JNode& f, std::vector<std::pair<std::string, JsonCell>>& rec, std::string& why)
    {
        const JNode* type = f.kind == 'o' ? f.member("type") : nullptr;
        if (!type || type->kind != 's' || type->text != "Feature")
        {
            why = message_text(MessageId::ImportSqlExpectedFeature);
            return false;
        }
        if (!geo_members_ok(f, {"type", "id", "geometry", "properties"}, message_text(MessageId::ImportSqlFeatureLabel).c_str(), why))
            return false;
        const JNode* geom = f.member("geometry");
        if (!geom)
        {
            why = message_text(MessageId::ImportSqlMissingGeometry);
            return false;
        }
        const JNode* props = f.member("properties");
        const JNode* id = f.member("id");
        if (props && props->kind != 'o' && props->kind != 'z')
        {
            why = message_text(MessageId::ImportSqlInvalidProperties);
            return false;
        }
        if (props && props->kind == 'o')
        {
            for (const auto& m : props->members)
            {
                const std::string norm = normalize_field_name(m.first);
                if (norm == "GEOMETRY" || (id && norm == "ID"))
                {
                    why = message_text(MessageId::ImportSqlPropertyConflict,
                        {{"arg1", display_value(m.first)},
                         {"arg2", display_value(norm)},
                         {"arg3", display_value((norm == "ID" ? "id" : "geometry"))}});
                    return false;
                }
                const JNode& v = m.second;
                if (v.kind == 'o' || v.kind == 'a')
                {
                    why = message_text(MessageId::ImportSqlNestedProperty,
                        {{"arg1", display_value(m.first)},
                         {"arg2", message_text(v.kind == 'o' ? MessageId::ImportSqlObjectValue : MessageId::ImportSqlArrayKind)}});
                    return false;
                }
                rec.emplace_back(m.first, JsonCell{v.kind, v.text});
            }
        }
        if (id)
        {
            if (id->kind != 's' && id->kind != 'n')
            {
                why = message_text(MessageId::ImportSqlInvalidFeatureId);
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
            error = message_text(MessageId::ImportSqlCannotOpen, {{"arg1", display_value(filePath)}});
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
                    error = message_text(MessageId::ImportSqlLine) + std::to_string(physical) + ": " +
                            (sax.error.empty() ? message_text(MessageId::ImportSqlJsonSyntax) : sax.error);
                    return false;
                }
                records.emplace_back();
                if (!geo_feature(sax.root, records.back(), why))
                {
                    error = message_text(MessageId::ImportSqlLineError,
                        {{"arg1", std::to_string(physical)},
                         {"arg2", display_value(why)}});
                    return false;
                }
                lines.push_back(physical);
            }
            return map_json_records(records, lines, message_text(MessageId::ImportSqlLine), target, out, error);
        }

        LexemeTreeSax sax;
        if (!nlohmann::json::sax_parse(in, &sax))
        {
            error = sax.error.empty() ? message_text(MessageId::ImportSqlJsonSyntax) : sax.error;
            return false;
        }
        const JNode& root = sax.root;
        const JNode* type = root.kind == 'o' ? root.member("type") : nullptr;
        if (type && type->kind == 's' && type->text == "Feature")
        {
            records.emplace_back();
            if (!geo_feature(root, records.back(), why))
            {
                error = message_text(MessageId::ImportSqlFirstFeature, {{"arg1", display_value(why)}});
                return false;
            }
            lines.push_back(1);
            return map_json_records(records, lines, message_text(MessageId::ImportSqlFeature), target, out, error);
        }
        if (!type || type->kind != 's' || type->text != "FeatureCollection")
        {
            error = type && type->kind == 's'
                ? message_text(MessageId::ImportSqlBareGeometry, {{"arg1", display_value(type->text)}})
                : message_text(MessageId::ImportSqlExpectedCollection);
            return false;
        }
        if (!geo_members_ok(root, {"type", "features"}, message_text(MessageId::ImportSqlCollectionLabel).c_str(), why))
        {
            error = why;
            return false;
        }
        const JNode* features = root.member("features");
        if (!features || features->kind != 'a')
        {
            error = message_text(MessageId::ImportSqlMissingFeatures);
            return false;
        }
        for (std::size_t i = 0; i < features->items.size(); ++i)
        {
            records.emplace_back();
            if (!geo_feature(features->items[i], records.back(), why))
            {
                error = message_text(MessageId::ImportSqlFeatureError,
                    {{"arg1", std::to_string(i + 1)},
                     {"arg2", display_value(why)}});
                return false;
            }
            lines.push_back(i + 1);
        }
        return map_json_records(records, lines, message_text(MessageId::ImportSqlFeature), target, out, error);
    }

    // FORMAT VCARD | VCARDPROP: A FIFTH ROW READER (AIF-206 M5 V1, 2026-12-16
    // PT; owner-approved plan, rulings V-a..V-h). One parser
    // (cli/vcard_parse.hpp) feeds two table shapes:
    //   VCARD      one row per card: CARD_ID (the card's ordinal in the file,
    //              V-e), VERSION, UID, FN, N_FAMILY, N_GIVEN, N_ADDITIONAL,
    //              N_PREFIX, N_SUFFIX, ORG (components joined by "; "),
    //              TITLE, BDAY. The first occurrence of a property wins.
    //   VCARDPROP  one row per property, lossless, in file order: CARD_ID,
    //              SEQ, GRP, NAME, PARAMS (canonical text), VALUE (V-c).
    // Both go through map_json_records, so pass one, the field gates and the
    // bulk row writer are the ones JSON uses. A refusal names the card and
    // the line.
    bool load_vcard_rows(const std::string& filePath, bool props,
                         const std::vector<xbase::FieldDef>* target,
                         JsonTable& out, std::string& error)
    {
        std::ifstream in(filePath, std::ios::in | std::ios::binary);
        if (!in)
        {
            error = message_text(MessageId::ImportSqlCannotOpen, {{"arg1", display_value(filePath)}});
            return false;
        }
        std::vector<cli_vcard::Card> cards;
        if (!cli_vcard::parse_vcards(in, cards, error))
            return false;

        std::vector<std::vector<std::pair<std::string, JsonCell>>> records;
        std::vector<std::size_t> lines;
        for (std::size_t c = 0; c < cards.size(); ++c)
        {
            const cli_vcard::Card& card = cards[c];
            const std::string id = std::to_string(c + 1);
            if (props)
            {
                for (std::size_t k = 0; k < card.props.size(); ++k)
                {
                    const cli_vcard::Prop& p = card.props[k];
                    records.emplace_back();
                    auto& rec = records.back();
                    rec.emplace_back("CARD_ID", JsonCell{'n', id});
                    rec.emplace_back("SEQ", JsonCell{'n', std::to_string(k + 1)});
                    rec.emplace_back("GRP", JsonCell{'s', p.group});
                    rec.emplace_back("NAME", JsonCell{'s', p.name});
                    rec.emplace_back("PARAMS", JsonCell{'s', cli_vcard::params_text(p.params)});
                    rec.emplace_back("VALUE", JsonCell{'s', p.value});
                    lines.push_back(p.line);
                }
                continue;
            }
            auto first = [&](const char* name) -> const cli_vcard::Prop* {
                for (const auto& p : card.props)
                    if (p.name == name)
                        return &p;
                return nullptr;
            };
            auto text = [&](const char* name) {
                const cli_vcard::Prop* p = first(name);
                return p ? p->value : std::string();
            };
            std::vector<std::string> n(5);
            if (const cli_vcard::Prop* p = first("N"))
            {
                std::vector<std::string> parts = cli_vcard::split_struct(p->value);
                for (std::size_t i = 0; i < parts.size() && i < 5; ++i)
                    n[i] = parts[i];
            }
            std::string org;
            if (const cli_vcard::Prop* p = first("ORG"))
            {
                for (const std::string& part : cli_vcard::split_struct(p->value))
                {
                    if (part.empty())
                        continue;
                    if (!org.empty())
                        org += "; ";
                    org += part;
                }
            }
            records.emplace_back();
            auto& rec = records.back();
            rec.emplace_back("CARD_ID", JsonCell{'n', id});
            rec.emplace_back("VERSION", JsonCell{'s', card.version});
            rec.emplace_back("UID", JsonCell{'s', text("UID")});
            rec.emplace_back("FN", JsonCell{'s', text("FN")});
            rec.emplace_back("N_FAMILY", JsonCell{'s', n[0]});
            rec.emplace_back("N_GIVEN", JsonCell{'s', n[1]});
            rec.emplace_back("N_ADDITIONAL", JsonCell{'s', n[2]});
            rec.emplace_back("N_PREFIX", JsonCell{'s', n[3]});
            rec.emplace_back("N_SUFFIX", JsonCell{'s', n[4]});
            rec.emplace_back("ORG", JsonCell{'s', org});
            rec.emplace_back("TITLE", JsonCell{'s', text("TITLE")});
            rec.emplace_back("BDAY", JsonCell{'s', text("BDAY")});
            lines.push_back(card.line);
        }
        return map_json_records(records, lines, message_text(MessageId::ImportSqlLine), target, out, error);
    }

    // FORMAT GEDLINE | GEDINDI | GEDFAM | GEDCHILD: A SIXTH ROW READER
    // (AIF-206 M6 D1, 2026-12-16 PT; owner-approved plan, rulings D-a..D-i).
    // One parser (cli/gedcom_parse.hpp) feeds four table shapes:
    //   GEDLINE   lossless, one row per logical line in file order (TRLR is
    //             not stored): REC_ID (the record's ordinal), SEQ (the line's
    //             ordinal in its record), LEVEL, XREF (the line's own id
    //             without @), TAG (as written), PATH (INDI.BIRT.DATE), VALUE
    //             (CONT/CONC joined, @@ decoded; a pointer keeps its @I1@).
    //   GEDINDI   one row per INDI record: XREF, NAME (the first NAME as
    //             written), GIVEN and SURNAME (NAME.GIVN / NAME.SURN when
    //             present, else the text before and between the slashes),
    //             SEX, BIRT_DATE, BIRT_PLAC, DEAT_DATE, DEAT_PLAC (the first
    //             BIRT / DEAT event; dates stay GEDCOM text, ruling D-f).
    //   GEDFAM    one row per FAM record: XREF, HUSB, WIFE (ids without @;
    //             @VOID@ is blank), MARR_DATE, MARR_PLAC.
    //   GEDCHILD  one row per FAM.CHIL line: FAM_XREF, CHIL_XREF (blank for
    //             @VOID@), ORD (the child's order in the family, from 1).
    // All four go through map_json_records, so pass one, the field gates
    // and the bulk row writer are the ones JSON uses. A pointer to an id
    // not in the file is kept and counted (ruling D-e). A shape with no rows
    // (a file with no FAM) loads zero rows; it is not "empty".
    bool load_gedcom_rows(const std::string& filePath, char shape,
                          const std::vector<xbase::FieldDef>* target,
                          JsonTable& out, std::string& error)
    {
        g_gedcom_dangling = 0;
        std::ifstream in(filePath, std::ios::in | std::ios::binary);
        if (!in)
        {
            error = message_text(MessageId::ImportSqlCannotOpen, {{"arg1", display_value(filePath)}});
            return false;
        }
        cli_gedcom::Document doc;
        if (!cli_gedcom::parse_gedcom(in, doc, error))
            return false;
        g_gedcom_dangling = doc.dangling;

        using Rec = std::vector<std::pair<std::string, JsonCell>>;
        std::vector<Rec> records;
        std::vector<std::size_t> lines;
        auto s = [](const std::string& v) { return JsonCell{'s', v}; };
        auto n = [](std::size_t v) { return JsonCell{'n', std::to_string(v)}; };
        auto ptr = [](const std::string& v) {
            return v == "@VOID@" ? std::string() : cli_gedcom::pointer_id(v).empty() ? v
                                                  : cli_gedcom::pointer_id(v);
        };
        auto trim = [](std::string v) {
            const auto b = v.find_first_not_of(" \t");
            if (b == std::string::npos) return std::string();
            const auto e = v.find_last_not_of(" \t");
            return v.substr(b, e - b + 1);
        };
        // The value of the first line at `path` under the first `parent`
        // line, both within one record ("" when there is none).
        auto first_under = [](const cli_gedcom::Record& r, const std::string& parent,
                              const std::string& child) {
            for (std::size_t i = 1; i < r.lines.size(); ++i)
            {
                if (r.lines[i].level != 1 || r.lines[i].tag != parent)
                    continue;
                for (std::size_t k = i + 1; k < r.lines.size() && r.lines[k].level > 1; ++k)
                    if (r.lines[k].level == 2 && r.lines[k].tag == child)
                        return r.lines[k].value;
                return std::string();
            }
            return std::string();
        };
        auto first_top = [](const cli_gedcom::Record& r, const std::string& tag) -> const cli_gedcom::Line* {
            for (std::size_t i = 1; i < r.lines.size(); ++i)
                if (r.lines[i].level == 1 && r.lines[i].tag == tag)
                    return &r.lines[i];
            return nullptr;
        };

        std::vector<std::string> shapeCols;
        if (shape == 'L')
            shapeCols = {"REC_ID", "SEQ", "LEVEL", "XREF", "TAG", "PATH", "VALUE"};
        else if (shape == 'I')
            shapeCols = {"XREF", "NAME", "GIVEN", "SURNAME", "SEX",
                         "BIRT_DATE", "BIRT_PLAC", "DEAT_DATE", "DEAT_PLAC"};
        else if (shape == 'F')
            shapeCols = {"XREF", "HUSB", "WIFE", "MARR_DATE", "MARR_PLAC"};
        else
            shapeCols = {"FAM_XREF", "CHIL_XREF", "ORD"};

        for (std::size_t ri = 0; ri < doc.records.size(); ++ri)
        {
            const cli_gedcom::Record& r = doc.records[ri];
            const cli_gedcom::Line& top = r.lines.front();
            if (shape == 'L')
            {
                for (std::size_t k = 0; k < r.lines.size(); ++k)
                {
                    const cli_gedcom::Line& l = r.lines[k];
                    records.emplace_back();
                    Rec& rec = records.back();
                    rec.emplace_back("REC_ID", n(ri + 1));
                    rec.emplace_back("SEQ", n(k + 1));
                    rec.emplace_back("LEVEL", n(static_cast<std::size_t>(l.level)));
                    rec.emplace_back("XREF", s(l.xref));
                    rec.emplace_back("TAG", s(l.tag));
                    rec.emplace_back("PATH", s(l.path));
                    rec.emplace_back("VALUE", s(l.value));
                    lines.push_back(l.line);
                }
            }
            else if (shape == 'I' && top.tag == "INDI")
            {
                std::string name, given, surname;
                if (const cli_gedcom::Line* nm = first_top(r, "NAME"))
                {
                    name = nm->value;
                    const auto a = name.find('/');
                    if (a == std::string::npos)
                        given = trim(name);
                    else
                    {
                        given = trim(name.substr(0, a));
                        const auto b = name.find('/', a + 1);
                        surname = trim(name.substr(a + 1, b == std::string::npos ? std::string::npos
                                                                                 : b - a - 1));
                    }
                    const std::string givn = first_under(r, "NAME", "GIVN");
                    const std::string surn = first_under(r, "NAME", "SURN");
                    if (!givn.empty()) given = givn;
                    if (!surn.empty()) surname = surn;
                }
                const cli_gedcom::Line* sex = first_top(r, "SEX");
                records.emplace_back();
                Rec& rec = records.back();
                rec.emplace_back("XREF", s(top.xref));
                rec.emplace_back("NAME", s(name));
                rec.emplace_back("GIVEN", s(given));
                rec.emplace_back("SURNAME", s(surname));
                rec.emplace_back("SEX", s(sex ? sex->value : std::string()));
                rec.emplace_back("BIRT_DATE", s(first_under(r, "BIRT", "DATE")));
                rec.emplace_back("BIRT_PLAC", s(first_under(r, "BIRT", "PLAC")));
                rec.emplace_back("DEAT_DATE", s(first_under(r, "DEAT", "DATE")));
                rec.emplace_back("DEAT_PLAC", s(first_under(r, "DEAT", "PLAC")));
                lines.push_back(top.line);
            }
            else if (shape == 'F' && top.tag == "FAM")
            {
                const cli_gedcom::Line* h = first_top(r, "HUSB");
                const cli_gedcom::Line* w = first_top(r, "WIFE");
                records.emplace_back();
                Rec& rec = records.back();
                rec.emplace_back("XREF", s(top.xref));
                rec.emplace_back("HUSB", s(h ? ptr(h->value) : std::string()));
                rec.emplace_back("WIFE", s(w ? ptr(w->value) : std::string()));
                rec.emplace_back("MARR_DATE", s(first_under(r, "MARR", "DATE")));
                rec.emplace_back("MARR_PLAC", s(first_under(r, "MARR", "PLAC")));
                lines.push_back(top.line);
            }
            else if (shape == 'C' && top.tag == "FAM")
            {
                std::size_t ord = 0;
                for (const cli_gedcom::Line& l : r.lines)
                    if (l.level == 1 && l.tag == "CHIL")
                    {
                        records.emplace_back();
                        Rec& rec = records.back();
                        rec.emplace_back("FAM_XREF", s(top.xref));
                        rec.emplace_back("CHIL_XREF", s(ptr(l.value)));
                        rec.emplace_back("ORD", n(++ord));
                        lines.push_back(l.line);
                    }
            }
        }
        if (!map_json_records(records, lines, message_text(MessageId::ImportSqlLine), target, out, error))
            return false;
        if (records.empty())
        {
            // No rows of this shape: the header is still the shape's columns
            // (those the table has, in its order), so the load is zero rows.
            out.header.clear();
            if (target != nullptr)
            {
                for (const auto& fd : *target)
                    for (const auto& c : shapeCols)
                        if (normalize_field_name(fd.name) == c)
                            out.header.push_back(fd.name);
            }
            else
                out.header = shapeCols;
        }
        return true;
    }

    // FORMAT <NAME> FROM A PLUGGED-IN SOURCE (AIF-205 C1, 2026-12-16 PT): the
    // ODBC client's rows, read by the component that owns the connection, into
    // the same text cells the SQLite reader makes. Column -> field by the
    // normalized name, as FORMAT SQLITE; a column that matches no field is
    // refused; a field with no column is blank; NULL is NULL (ruling S-c then
    // decides blank-or-NULL by the field). The rows are held in memory, as
    // for every other reader (pass one keeps them all).
    bool load_external_rows(const std::string& source,
                            const std::vector<xbase::FieldDef>* target,
                            JsonTable& out, std::string& error)
    {
        auto it = ext_registry().find(g_ext_name);
        if (it == ext_registry().end() || it->second == nullptr)
        {
            error = message_text(MessageId::ImportSqlFormatUnavailable,
                {{"arg1", display_value(g_ext_name)},
                 {"arg2", g_ext_name == "ODBC" ? message_text(MessageId::ImportSqlNoOdbc) : std::string()}});
            return false;
        }
        importsql_ext::Rows got;
        if (!it->second(source, g_ext_spec, got, error))
        {
            if (error.empty()) error = message_text(MessageId::ImportSqlSourceRefused,
                {{"arg1", display_value(g_ext_name)}});
            return false;
        }
        out.header.clear();
        out.rows.clear();
        out.lines.clear();
        std::vector<std::size_t> colToCell;
        if (target == nullptr)
        {
            for (std::size_t c = 0; c < got.columns.size(); ++c)
            {
                colToCell.push_back(c);
                out.header.push_back(got.columns[c]);
            }
        }
        else
        {
            std::unordered_map<std::string, std::size_t> fieldOf;
            for (std::size_t i = 0; i < target->size(); ++i)
                fieldOf.emplace(normalize_field_name((*target)[i].name), i);
            std::size_t width = 0;
            for (const auto& name : got.columns)
            {
                auto f = fieldOf.find(normalize_field_name(name));
                if (f == fieldOf.end())
                {
                    error = message_text(MessageId::ImportSqlUnknownColumn, {{"arg1", display_value(name)}});
                    return false;
                }
                colToCell.push_back(f->second);
                width = std::max(width, f->second + 1);
            }
            for (std::size_t i = 0; i < width; ++i)
                out.header.push_back((*target)[i].name);
        }
        out.rows.reserve(got.rows.size());
        std::size_t rowNo = 0;
        for (auto& r : got.rows)
        {
            ++rowNo;
            std::vector<std::string> cells(out.header.size());
            for (std::size_t c = 0; c < r.size() && c < colToCell.size(); ++c)
            {
                // DQ-0084 B3b: the target field type decides, as for FORMAT SQLITE.
                const bool binary = c < got.binary.size() && got.binary[c];
                const bool to_blob = target != nullptr &&
                    std::toupper(static_cast<unsigned char>((*target)[colToCell[c]].type)) == 'W';
                if (binary && !to_blob)
                {
                    error = message_text(MessageId::ImportSqlBinaryTarget,
                        {{"arg1", display_value(rowNo)},
                         {"arg2", display_value(got.columns[c])},
                         {"arg3", target ? message_text(MessageId::ImportSqlNotBlobField, {{"arg1", (*target)[colToCell[c]].name}}) : std::string()}});
                    return false;
                }
                if (to_blob && !binary && r[c])
                {
                    error = message_text(MessageId::ImportSqlExpectedBinary,
                        {{"arg1", std::to_string(rowNo)},
                         {"arg2", display_value(got.columns[c])},
                         {"arg3", display_value((*target)[colToCell[c]].name)}});
                    return false;
                }
                if (!r[c]) cells[colToCell[c]] = kJsonNull;
                else if (binary) cells[colToCell[c]] = cli_base64::encode(*r[c]);
                else cells[colToCell[c]] = std::move(*r[c]);
            }
            out.rows.push_back(std::move(cells));
            out.lines.push_back(rowNo);
        }
        return true;
    }

    bool is_gedcom_format(char delim)
    {
        return delim == 'L' || delim == 'I' || delim == 'F' || delim == 'C';
    }

    bool is_json_format(char delim)
    {
        return delim == 'J' || delim == 'N' || delim == 'Q' || delim == 'G' || delim == 'S' ||
               delim == 'V' || delim == 'W' || delim == 'X' || is_gedcom_format(delim);
    }

    // One feed over either reader: the header, then data rows as cells.
    struct RowFeed
    {
        DelimitedReader* delimited = nullptr;
        const JsonTable* json = nullptr;
        std::size_t next_row = 0;
        std::string mapError;               // why the map refused; next() is false then
        std::vector<std::string> held;      // a first line that is a row (HEADER=NO)
        std::size_t heldLine = 0;

        // With a map the columns are our fields, and each row is turned here.
        bool header(std::vector<std::string>& cells, std::size_t& line)
        {
            const bool there = source_header(cells, line);
            if (g_map == nullptr || !there)
                return there;
            if (!cells.empty() && cells[0].compare(0, 3, "\xEF\xBB\xBF") == 0)
                cells[0].erase(0, 3);
            if (!g_map->header)
            {
                held = cells;
                heldLine = line;
                for (std::size_t i = 0; i < cells.size(); ++i) cells[i] = std::to_string(i + 1);
            }
            const bool bound = g_map->bind(cells, mapError);
            cells = g_map->names();
            return bound || !mapError.empty();
        }

        bool next(std::vector<std::string>& cells, std::size_t& line)
        {
            if (g_map == nullptr)
                return source_next(cells, line);
            if (!mapError.empty())
                return false;
            // A row that is wrong is passed over to look at the ones after it.
            constexpr std::size_t kNamed = 8;
            std::size_t wrong = 0;
            for (;;)
            {
                std::vector<std::string> theirs;
                std::string why;
                if (!held.empty())
                {
                    theirs.swap(held);
                    line = heldLine;
                }
                else if (!source_next(theirs, line))
                    break;
                if (g_map->row(theirs, line, kJsonNull, cells, why))
                {
                    if (wrong == 0) return true;
                }
                else if (++wrong <= kNamed)
                    mapError += (mapError.empty() ? "" : "\n  ") + why;
            }
            if (wrong > kNamed)
                mapError += "\n  and " + std::to_string(wrong - kNamed) + " more lines that are wrong";
            return false;
        }

        bool source_header(std::vector<std::string>& cells, std::size_t& line)
        {
            if (json != nullptr)
            {
                if (json->rows.empty() && json->header.empty())
                    return false;
                cells = json->header;
                line = 0;
                return true;
            }
            if (delimited->delim == 'D')   // SDF has no header: the places name the columns
            {
                cells.clear();
                for (const SdfColumn& c : g_sdf_columns)
                    if (c.name != "-") cells.push_back(c.name);
                line = 0;
                return !cells.empty();
            }
            std::string record;
            if (!delimited->next(record, line))
                return false;
            cells = delimited->split(record, true);
            return true;
        }

        bool source_next(std::vector<std::string>& cells, std::size_t& line)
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
        std::cout << message_text(MessageId::ImportSqlWarnings);

        if (issue.hasEmptyHeaders)
        {
            std::cout << message_text(MessageId::ImportSqlEmptyHeader);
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
            std::cout << message_text(MessageId::ImportSqlDuplicateHeader);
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
        std::cout << message_text(MessageId::ImportSqlColumns);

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

                std::cout << message_text(MessageId::ImportSqlColumnProfile,
                    {{"arg1", display_value(klass)},
                     {"arg2", display_value(p.maxLen)},
                     {"arg3", display_value(targetType)}});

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
        std::cout << message_text(MessageId::ImportSqlProposedSchema);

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
        std::cout << message_text(MessageId::ImportSqlProposedCreate);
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

    // FORMAT SDF: the columns, from the places that were typed or, without any,
    // from the open table as EXPORT ... SDF lays it out. fields is null when
    // there is no table (PREVIEW, VALIDATE, SCHEMA).
    bool sdf_columns(const std::vector<xbase::FieldDef>* fields, std::string& error)
    {
        g_sdf_columns.clear();
        auto type_of = [](const xbase::FieldDef& f) {
            return static_cast<char>(std::toupper(static_cast<unsigned char>(f.type)));
        };
        auto is_text = [](char t) { return t == 'C' || t == 'V' || t == 'M'; };
        if (g_sdf_spec.empty())
        {
            if (fields == nullptr)
            {
                error = message_text(MessageId::ImportSqlSdfNeedsPlaces);
                return false;
            }
            std::size_t at = 0;
            for (const auto& f : *fields)
            {
                const char t = type_of(f);
                if (t == 'M' || t == 'G' || t == 'P' || t == 'W')
                {
                    // EXPORT ... SDF writes a memo's object id, which means
                    // nothing in another table.
                    error = message_text(MessageId::ImportSqlSdfMemo, {{"arg1", display_value(f.name)}});
                    return false;
                }
                const std::size_t width = cli::fixed_width::sdf_width(f);
                g_sdf_columns.push_back({f.name, at, at + width, is_text(t)});
                at += width;
            }
            return true;
        }

        std::istringstream parts(g_sdf_spec);
        std::string part;
        while (std::getline(parts, part, ','))
        {
            std::istringstream words(part);
            SdfColumn c;
            std::string places, more;
            words >> c.name >> places >> more;
            const auto dash = places.find('-');
            const std::string a = places.substr(0, dash);
            const std::string b = dash == std::string::npos ? a : places.substr(dash + 1);
            auto number = [](const std::string& s) -> std::size_t {
                if (s.empty() || s.size() > 6 || s.find_first_not_of("0123456789") != std::string::npos) return 0;
                return static_cast<std::size_t>(std::stoul(s));
            };
            c.first = number(a);
            c.last = number(b);
            if (!more.empty() || c.first == 0 || c.last < c.first)
            {
                error = message_text(MessageId::ImportSqlSdfPlaces, {{"arg1", display_value(textio::trim(part))}});
                return false;
            }
            --c.first;
            if (fields != nullptr && c.name != "-")
            {
                const auto f = std::find_if(fields->begin(), fields->end(), [&](const xbase::FieldDef& x) {
                    return normalize_field_name(x.name) == normalize_field_name(c.name);
                });
                if (f == fields->end())
                {
                    error = message_text(MessageId::ImportSqlUnknownColumn, {{"arg1", display_value(c.name)}});
                    return false;
                }
                c.text = is_text(type_of(*f));
            }
            g_sdf_columns.push_back(std::move(c));
        }
        std::stable_sort(g_sdf_columns.begin(), g_sdf_columns.end(),
                         [](const SdfColumn& x, const SdfColumn& y) { return x.first < y.first; });
        for (std::size_t i = 1; i < g_sdf_columns.size(); ++i)
            if (g_sdf_columns[i].first < g_sdf_columns[i - 1].last)
            {
                error = message_text(MessageId::ImportSqlSdfOverlap,
                    {{"arg1", display_value(g_sdf_columns[i - 1].name)},
                     {"arg2", display_value(g_sdf_columns[i].name)}});
                return false;
            }
        if (std::all_of(g_sdf_columns.begin(), g_sdf_columns.end(),
                        [](const SdfColumn& c) { return c.name == "-"; }))
        {
            error = message_text(MessageId::ImportSqlSdfPlaces, {{"arg1", display_value(g_sdf_spec)}});
            return false;
        }
        return true;
    }

    ValidateResult run_profile_scan(const std::string& filePath, char delim,
                                    const std::string* nullToken = nullptr,
                                    const std::vector<xbase::FieldDef>* target = nullptr)
    {
        ValidateResult result;
        const bool told = target != nullptr;   // FILE and MAP print their own IMPORT: REFUSED
        if (g_map != nullptr)
            target = nullptr;                  // the map, not the loader, knows our fields

        if (filePath.empty())
        {
            std::cout << message_text(MessageId::ImportSqlPathRequired);
            result.ok = false;
            return result;
        }

        std::ifstream in;
        if (delim != 'X' && !open_text_file(filePath, in))   // X: not a file (AIF-205 C1)
        {
            std::cout << message_text(MessageId::ImportSqlOpenFile, {{"arg1", display_value(filePath)}});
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
            const bool loaded = delim == 'X'
                ? load_external_rows(filePath, target, *result.json, result.jsonError)
                : delim == 'Q'
                ? load_sqlite_rows(filePath, g_sqlite_table, target, *result.json, result.jsonError)
                : (delim == 'G' || delim == 'S')
                ? load_geojson_rows(filePath, delim == 'S', target, *result.json, result.jsonError)
                : (delim == 'V' || delim == 'W')
                ? load_vcard_rows(filePath, delim == 'W', target, *result.json, result.jsonError)
                : is_gedcom_format(delim)
                ? load_gedcom_rows(filePath, delim, target, *result.json, result.jsonError)
                : load_json_rows(filePath, delim == 'N', target, *result.json, result.jsonError);
            if (!loaded)
            {
                if (!told)   // IMPORTSQL FILE prints its own IMPORT: REFUSED
                    std::cout << delimiter_label(delim) << message_text(MessageId::ImportSqlRefused,
                        {{"arg1", display_value(result.jsonError)}});
                result.ok = false;
                return result;
            }
            feed.json = result.json.get();
        }
        else
        {
            feed.delimited = &reader;
        }

        // An SDF refusal is told like a JSON one: FILE prints IMPORT: REFUSED itself.
        auto refuse_sdf = [&](const std::string& why) {
            result.jsonError = why;
            result.ok = false;
            if (!told)
                std::cout << delimiter_label(delim) << message_text(MessageId::ImportSqlRefused,
                    {{"arg1", display_value(why)}});
        };
        if (delim == 'D')
        {
            std::string why;
            if (!sdf_columns(target, why))
            {
                refuse_sdf(why);
                return result;
            }
            if (g_map != nullptr)   // the map trims what is no text
                for (SdfColumn& c : g_sdf_columns) c.text = true;
        }

        std::size_t headerLineNumber = 0;
        if (!feed.header(result.headers, headerLineNumber))
        {
            std::cout << message_text(MessageId::ImportSqlEmptyFile, {{"arg1", display_value(filePath)}});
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
        if (!reader.sdfError.empty())
            refuse_sdf(reader.sdfError);
        else if (!feed.mapError.empty())
            refuse_sdf(feed.mapError);
        else if (std::string why; g_map != nullptr && result.firstBadLine == 0 && !g_map->finish(why))
            refuse_sdf(why);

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

        // vCard (ruling V-a): PARAMS and VALUE are memos (a PHOTO value is
        // kilobytes of base64; an ADR value holds line breaks); VERSION is text.
        if ((delim == 'V' || delim == 'W') && target == nullptr)
            for (std::size_t i = 0; i < result.headers.size() && i < result.profiles.size(); ++i)
                if (result.headers[i] == "VERSION")
                    result.profiles[i].seenText = true;   // 4.0 is text, not N(3,1)
                else if (result.headers[i] == "PARAMS" || result.headers[i] == "VALUE")
                {
                    result.profiles[i].sawLineBreak = true;
                    result.profiles[i].seenText = true;
                    result.profiles[i].sawAnyNonEmpty = true;
                }

        // GEDCOM (ruling D-a): VALUE is a memo (a NOTE runs to kilobytes, CONT
        // makes line breaks); ids, tags, dates and places are text even when
        // a file's values all look like numbers (@1@, DATE 1850).
        if (is_gedcom_format(delim) && target == nullptr)
            for (std::size_t i = 0; i < result.headers.size() && i < result.profiles.size(); ++i)
            {
                const std::string& h = result.headers[i];
                if (h == "VALUE")
                {
                    result.profiles[i].sawLineBreak = true;
                    result.profiles[i].sawAnyNonEmpty = true;
                }
                if (h != "REC_ID" && h != "SEQ" && h != "LEVEL" && h != "ORD")
                    result.profiles[i].seenText = true;
            }

        return result;
    }

    void run_preview_file_profile(const std::string& filePath, char delim)
    {
        const ValidateResult result = run_profile_scan(filePath, delim);
        if (result.headers.empty())
            return;

        std::cout << message_text(MessageId::ImportSqlDelimiter,
            {{"arg1", display_value(delimiter_label(delim))}});
        print_columns_report(result.headers, result.normalizedHeaders, &result.profiles);
        print_header_warnings(result.headerIssue);

        std::cout << "\n";
        std::cout << message_text(MessageId::ImportSqlPreviewReady);
    }

    void print_validate_report(const ValidateResult& result, char delim)
    {
        std::cout << message_text(MessageId::ImportSqlDelimiter,
            {{"arg1", display_value(delimiter_label(delim))}});
        std::cout << "\n";
        std::cout << message_text(MessageId::ImportSqlValidation);
        std::cout << message_text(MessageId::ImportSqlHeaderColumns,
            {{"arg1", display_value(result.headerColumnCount)}});
        std::cout << message_text(MessageId::ImportSqlRowsChecked, {{"arg1", display_value(result.rowsChecked)}});

        print_columns_report(result.headers, result.normalizedHeaders, &result.profiles);
        print_header_warnings(result.headerIssue);

        if (result.firstBadLine != 0)
        {
            std::cout << "\n";
            std::cout << message_text(MessageId::ImportSqlErrors);
            std::cout << message_text(MessageId::ImportSqlWrongWidth,
                {{"arg1", display_value(result.firstBadLine)},
                 {"arg2", display_value(result.expectedColumns)},
                 {"arg3", display_value(result.actualColumns)}});
        }

        std::cout << "\n";
        if (result.ok)
            std::cout << message_text(MessageId::ImportSqlValidationOk);
        else
            std::cout << message_text(MessageId::ImportSqlValidationFailed);
    }

    // nullToken (AIF-169 P2): set when the tail carries NULL AS <token>. A
    // quoted token ('\\N', "NA", '' for an empty cell) loses its quotes.
    char parse_common_options(std::istringstream& iss,
                              std::optional<std::string>* nullToken = nullptr)
    {
        char delim = '|';
        g_sqlite_table.clear();
        g_ext_name.clear();
        g_ext_spec.clear();
        g_sdf_spec.clear();
        g_sdf_columns.clear();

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
                else if (f == "VCARD" || f == "VCF") delim = 'V';              // AIF-206 M5
                else if (f == "VCARDPROP") delim = 'W';
                else if (f == "GEDLINE") delim = 'L';                          // AIF-206 M6
                else if (f == "GEDINDI") delim = 'I';
                else if (f == "GEDFAM") delim = 'F';
                else if (f == "GEDCHILD") delim = 'C';
                else if (f == "CSV") delim = ',';
                else if (f == "SDF")
                {
                    // FORMAT SDF [(<field> <first>-<last>, ...)], 2026-12-31 PT.
                    delim = 'D';
                    iss >> std::ws;
                    if (iss.peek() == '(')
                    {
                        iss.get();
                        std::getline(iss, g_sdf_spec, ')');
                        if (textio::trim(g_sdf_spec).empty()) g_sdf_spec = "()";   // refused, by its name
                        if (iss.eof()) g_sdf_spec += " (";                         // no ) : refused too
                    }
                }
                else if (f == "PIPE") delim = '|';
                else if (f == "TAB" || f == "TSV") delim = '\t';
                else if (f == "ODBC" || ext_registry().count(f) != 0)
                {
                    // AIF-205 C1: a plugged-in source. Its spec is the rest of
                    // the line (TABLE <t> or QUERY <select ...>), so FORMAT is
                    // the last option. Unregistered ODBC still selects it, so
                    // the refusal can say the build has no ODBC client.
                    delim = 'X';
                    g_ext_name = f;
                    std::getline(iss, g_ext_spec);
                    const auto a = g_ext_spec.find_first_not_of(" \t");
                    g_ext_spec = a == std::string::npos ? std::string() : g_ext_spec.substr(a);
                    while (!g_ext_spec.empty() && (g_ext_spec.back() == ' ' || g_ext_spec.back() == '\r' ||
                                                   g_ext_spec.back() == '\t'))
                        g_ext_spec.pop_back();
                    break;
                }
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
                error = message_text(MessageId::ImportSqlCharacterOverflow);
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
                error = message_text(MessageId::ImportSqlInvalidNumber);
                return false;
            }

            if (static_cast<int>(input.size()) > targetWidth)
            {
                error = message_text(MessageId::ImportSqlNumericOverflow);
                return false;
            }

            output = input;
            return true;
        }

        if (targetType == 'D')
        {
            if (!normalize_date_for_dbf(input, output))
            {
                error = message_text(MessageId::ImportSqlInvalidDate);
                return false;
            }
            return true;
        }

        if (targetType == 'L')
        {
            if (!normalize_logical_for_dbf(input, output))
            {
                error = message_text(MessageId::ImportSqlInvalidLogical);
                return false;
            }
            return true;
        }

        if (targetType == 'M')
        {
            output = input;
            return true;
        }

        error = message_text(MessageId::ImportSqlUnsupportedType);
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

    // Which field each CSV/PIPE/TAB column feeds (2026-12-23 PT). The header names
    // decide, compared the way every other FORMAT compares them. Until that date
    // the header was read and ignored: NAME,CITY into (NAME, PHONE, CITY) put the
    // city in PHONE and reported OK.
    //
    //   every name is a field      -> by name; a field without a column stays blank
    //   some or no names are       -> by position as before, and say so, provided
    //                                 each name that IS a field sits at its place
    //                                 (the ID -> SRC_ID demotion of PKPOLICY)
    //   a known name out of place  -> refuse: name and position disagree
    //     beside an unknown one
    //
    // A name given twice has already failed the scan. A file without a header
    // line has no known names, so its note says that its first line was used up.
    // The other formats arrive already mapped.
    bool map_header_to_fields(xbase::DbArea& area, const ValidateResult& scan,
                              std::vector<std::size_t>& target_of)
    {
        const std::size_t nf = area.fields().size();
        const std::size_t nc = scan.expectedColumns;
        target_of.assign(std::min(nc, nf), 0);
        for (std::size_t i = 0; i < target_of.size(); ++i) target_of[i] = i;
        if ((scan.json && g_map == nullptr) || nc > nf || scan.normalizedHeaders.size() != nc)
            return true;   // mapped already, or refused by the caller's column count

        std::unordered_map<std::string, std::size_t> field_of;
        for (std::size_t k = 0; k < nf; ++k)
            field_of.emplace(normalize_field_name(area.fields()[k].name), k);

        std::vector<std::size_t> by_name(nc, nf);   // nf = no such field
        std::string unknown;
        std::size_t known = 0, moved = nc;
        for (std::size_t i = 0; i < nc; ++i)
        {
            const auto it = field_of.find(scan.normalizedHeaders[i]);
            if (it == field_of.end())
            {
                unknown += (unknown.empty() ? "" : ", ") + scan.normalizedHeaders[i] +
                           " -> " + area.fields()[i].name;
                continue;
            }
            by_name[i] = it->second;
            ++known;
            if (it->second != i && moved == nc) moved = i;
        }
        if (known == nc)
        {
            target_of = by_name;
            if (moved != nc)
                std::cout << message_text(MessageId::ImportSqlMatchedHeader);
            return true;
        }
        if (moved != nc)
        {
            std::cout << message_text(MessageId::ImportSqlImportRefused);
            std::cout << message_text(MessageId::ImportSqlHeaderMismatch,
                {{"arg1", display_value((moved + 1))},
                 {"arg2", display_value(scan.normalizedHeaders[moved])},
                 {"arg3", display_value(area.fields()[moved].name)}});
            std::cout << message_text(MessageId::ImportSqlHeaderRename, {{"arg1", display_value(unknown)}});
            return false;
        }
        std::cout << message_text(MessageId::ImportSqlPositionNote, {{"arg1", display_value(unknown)}});
        if (known == 0)
            std::cout << message_text(MessageId::ImportSqlNoHeaderMatch);
        return true;
    }

    void run_file_import(xbase::DbArea& area,
                         const std::string& filePath,
                         const std::string& tableName,
                         char delim,
                         const std::string* nullToken = nullptr,
                         bool check_only = false)
    {
        if (filePath.empty())
        {
            std::cout << message_text(MessageId::ImportSqlSourceRequired);
            return;
        }

        if (tableName.empty())
        {
            std::cout << message_text(MessageId::ImportSqlTargetRequired);
            return;
        }

        if (!current_area_matches_target(area, tableName))
        {
            std::cout << message_text(MessageId::ImportSqlTargetNotOpen, {{"arg1", display_value(tableName)}});
            std::cout << message_text(MessageId::ImportSqlUseFirst, {{"arg1", display_value(tableName)}});
            return;
        }

        // FORMAT JSON / NDJSON (AIF-206): JSON has its own null, so the NULL AS
        // option is for delimited text only; keys map to the open table.
        if (g_map != nullptr)
            nullToken = &kJsonNull;   // the map says which cells are NULL
        else if (is_json_format(delim))
        {
            if (nullToken != nullptr)
            {
                std::cout << message_text(MessageId::ImportSqlImportRefused);
                std::cout << message_text(MessageId::ImportSqlNullOption,
                    {{"arg1", display_value(delimiter_label(delim))}});
                return;
            }
            nullToken = &kJsonNull;
        }

        ValidateResult scan = run_profile_scan(filePath, delim, nullToken,
                                               is_json_format(delim) || delim == 'D' || g_map != nullptr ? &area.fields() : nullptr);

        if (!scan.jsonError.empty())
        {
            std::cout << message_text(MessageId::ImportSqlImportRefused);
            std::cout << message_text(MessageId::ImportSqlSourceError, {{"arg1", display_value(scan.jsonError)}});
            return;
        }

        // FORMAT SQLITE, ruling S-c (AIF-206 M3): a SQLite NULL aimed at a
        // field not declared NULL is stored blank, as an empty CSV cell is,
        // and counted -- not refused as a JSON null is. SQLite has NULL in
        // every column by default; refusing would make most real databases
        // unloadable into a classic table.
        if ((delim == 'Q' || delim == 'X') && scan.json && g_map == nullptr)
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
                std::cout << message_text(MessageId::ImportSqlNullBlank, {{"arg1", display_value(blanked)}});
        }

        // GEDCOM, ruling D-e: a pointer to an id not in the file is kept, and
        // the count is said every time.
        if (is_gedcom_format(delim))
            std::cout << message_text(MessageId::ImportSqlGedPointers,
                {{"arg1", display_value(g_gedcom_dangling)}});

        if (scan.headers.empty())
            return;

        print_header_warnings(scan.headerIssue);

        if (scan.firstBadLine != 0)
        {
            std::cout << message_text(MessageId::ImportSqlErrorBlock);
            std::cout << message_text(MessageId::ImportSqlWrongWidth,
                {{"arg1", display_value(scan.firstBadLine)},
                 {"arg2", display_value(scan.expectedColumns)},
                 {"arg3", display_value(scan.actualColumns)}});
            std::cout << message_text(MessageId::ImportSqlFailedBlock);
            return;
        }

        if (!scan.ok)
        {
            std::cout << message_text(MessageId::ImportSqlFailedBlock);
            return;
        }

        std::ifstream in;
        if (!scan.json && !open_text_file(filePath, in))   // a parsed source needs no file (FORMAT ODBC has none)
        {
            std::cout << message_text(MessageId::ImportSqlOpenFile, {{"arg1", display_value(filePath)}});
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
            std::cout << message_text(MessageId::ImportSqlEmptyFile, {{"arg1", display_value(filePath)}});
            return;
        }

        std::vector<std::size_t> target_of;
        if (!map_header_to_fields(area, scan, target_of))
            return;

        // PKPOLICY (AIF-156, 2026-09-23, owner ruling): IDENTITY IS HOUSE-OWNED;
        // MEANING IS DATA. A primary key is minted at append and never imported.
        // A source database's key may embed meaning (a VIN does); that meaning is
        // preserved by DEMOTING the source key to an ordinary data column, never
        // by letting it feed the house key. target_of already says which field each
        // column feeds, so whether this import would feed the stamped key column
        // is knowable before any
        // row lands -- and a refusal before the first row costs nothing, the
        // same argument the whole-import fence below stands on.
        int import_pk1 = 0;
        try { import_pk1 = area.primaryFieldIndex(); } catch (...) { import_pk1 = 0; }
        const auto key_column = import_pk1 < 1 ? target_of.end()
            : std::find(target_of.begin(), target_of.end(),
                        static_cast<std::size_t>(import_pk1) - 1);
        if (key_column != target_of.end())
        {
            const std::string key_name =
                area.fields()[static_cast<std::size_t>(import_pk1) - 1].name;
            std::cout << message_text(MessageId::ImportSqlImportRefused);
            std::cout << message_text(MessageId::ImportSqlPrimaryKey, {{"arg1", display_value(key_name)}});
            std::cout << message_text(MessageId::ImportSqlKeySource,
                {{"arg1", display_value((key_column - target_of.begin() + 1))}});
            std::cout << message_text(MessageId::ImportSqlKeyAdvice, {{"arg1", display_value(key_name)}});
            return;
        }
        // AUTOINC plan, VFP step: the same for a field the table numbers.
        for (std::size_t c = 0; c < target_of.size(); ++c)
        {
            if (!area.isAutoIncField(static_cast<int>(target_of[c]) + 1)) continue;
            const std::string auto_name = area.fields()[target_of[c]].name;
            std::cout << "IMPORT: REFUSED\n";
            std::cout << "  " << auto_name << " is an AUTOINC field; the table numbers it and source column "
                      << (c + 1) << " would land on it.\n";
            std::cout << "  Leave that column out of the file, or import first and then SET AUTOINC FIELD "
                      << auto_name << ".\n";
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
                const std::size_t k = i < target_of.size() ? target_of[i] : nf;
                if (k < nf && area.fieldIsNullable(static_cast<int>(k + 1)))
                    continue;
                if (!named.empty()) named += ", ";
                named += (k < nf ? area.fields()[k].name : scan.normalizedHeaders[i]) +
                         " (" + std::to_string(n) +
                         (n == 1 ? message_text(MessageId::ImportSqlNullCell) : message_text(MessageId::ImportSqlNullCells));
            }
            if (!named.empty())
            {
                std::cout << message_text(MessageId::ImportSqlImportRefused);
                std::cout << message_text(MessageId::ImportSqlNullNotAllowed, {{"arg1", display_value(named)}});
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
            std::cout << message_text(MessageId::ImportSqlLocked,
                {{"arg1", display_value(importsql_fence.error)}});
            return;
        }
        if (std::string why; !dottalk::rowkeys::counter_ready(area, why))
        {
            std::cout << "IMPORTSQL: refused -- " << why << ".\n";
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
            std::vector<std::pair<int, std::string>> fills;   // field1 -> DEFAULT stored
        };
        std::vector<PlannedRow> plan;
        const auto new_row_rules = dottalk::newrow::Rules::load(area);
        dottalk::importing::RoundedDatetimes roundedTimes;

        const std::size_t nf = area.fields().size();
        if (scan.expectedColumns > nf)
        {
            std::cout << message_text(MessageId::ImportSqlImportRefused);
            std::cout << message_text(MessageId::ImportSqlFieldCount,
                {{"arg1", display_value(scan.expectedColumns)},
                 {"arg2", display_value(nf)}});
            return;
        }

        std::size_t lineNumber = 1;
        std::vector<std::string> fields;
        while (feed.next(fields, lineNumber))
        {
            if (fields.size() != scan.expectedColumns)
            {
                std::cout << message_text(MessageId::ImportSqlImportFailed);
                std::cout << message_text(MessageId::ImportSqlColumnCount,
                    {{"arg1", display_value(lineNumber)},
                     {"arg2", display_value(scan.expectedColumns)},
                     {"arg3", display_value(fields.size())}});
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
                const int f1 = static_cast<int>(target_of[i] + 1);
                const xbase::FieldDef& fd = area.fields()[target_of[i]];
                const char t = static_cast<char>(
                    std::toupper(static_cast<unsigned char>(fd.type)));
                auto refuse = [&](const std::string& why) {
                    std::cout << message_text(MessageId::ImportSqlImportRefused);
                    std::cout << message_text(MessageId::ImportSqlInvalidCell,
                        {{"arg1", display_value(lineNumber)},
                         {"arg2", display_value((i + 1))},
                         {"arg3", display_value(scan.normalizedHeaders[i])},
                         {"arg4", display_value(fd.name)},
                         {"arg5", display_value(why)},
                         {"arg6", display_value(fields[i])}});
                };

                std::string value;
                std::string error;
                if (t == 'W')
                {
                    // DQ-0084 B3 (ruling B-m): a BLOB cell is base64 in every
                    // format (a SQLite BLOB is encoded by its reader); decode it
                    // strictly here, check SET BLOBMAX, and keep the bytes. An
                    // empty cell is the empty BLOB. The field gate is skipped:
                    // the writer stores the bytes as a Binary object.
                    auto refuse_blob = [&](const std::string& why) {
                        std::cout << message_text(MessageId::ImportSqlImportRefused);
                        std::cout << message_text(MessageId::ImportSqlCellError,
                            {{"arg1", display_value(lineNumber)},
                             {"arg2", display_value((i + 1))},
                             {"arg3", display_value(scan.normalizedHeaders[i])},
                             {"arg4", display_value(fd.name)},
                             {"arg5", display_value(why)}});
                    };
                    if (!cli_base64::decode(fields[i], value, error))
                    {
                        refuse_blob(message_text(MessageId::ImportSqlBlobCell,
                            {{"arg1", display_value(fd.name)},
                             {"arg2", display_value(error)}}));
                        return;
                    }
                    if (static_cast<std::uint64_t>(value.size()) > xbase::x64_blob_max_bytes())
                    {
                        refuse_blob(message_text(MessageId::ImportSqlBlobLimit,
                            {{"arg1", std::to_string(value.size())},
                             {"arg2", std::to_string(xbase::x64_blob_max_bytes())}}));
                        return;
                    }
                    row.values[i] = std::move(value);
                    continue;
                }
                if (t == 'C' || t == 'V' || t == 'M')
                {
                    // A text field stores the feed's text as written (2026-12-11, found by the
                    // TPC-DS-derived bundle). The column profile guesses a type from the values
                    // alone, and a column holding only Y and N profiles as logical: converting by
                    // that guess stored 'T'/'F' in a C(1) field, so WHERE x = 'N' matched nothing.
                    // Width and the other field rules are still checked by the store gate below.
                    value = fields[i];
                    // A C field never stores a value cut short (owner ruling 2026-12-16 PT,
                    // "refuse"): the store gate below keeps REPLACE's truncate-to-width
                    // behaviour, so an import checks the width itself and refuses the whole
                    // load, naming the row and field, as it does for a numeric overflow.
                    // Width is in bytes (UTF-8); trailing spaces are padding and do not count.
                    if (t == 'C')
                    {
                        std::size_t used = value.size();
                        while (used > 0 && value[used - 1] == ' ')
                            --used;
                        if (used > static_cast<std::size_t>(fd.length))
                        {
                            std::string shown = value.substr(0, used);
                            if (shown.size() > 60)
                                shown = shown.substr(0, 57) + "...";
                            std::cout << message_text(MessageId::ImportSqlImportRefused);
                            std::cout << message_text(MessageId::ImportSqlTextTooLong,
                                {{"arg1", display_value(lineNumber)},
                                 {"arg2", display_value((i + 1))},
                                 {"arg3", display_value(scan.normalizedHeaders[i])},
                                 {"arg4", display_value(fd.name)},
                                 {"arg5", display_value(used)},
                                 {"arg6", display_value(fd.name)},
                                 {"arg7", display_value(static_cast<unsigned>(fd.length))},
                                 {"arg8", display_value(shown)}});
                            return;
                        }
                    }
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
                        refuse(message_text(MessageId::ImportSqlInvalidDatetime, {{"arg1", display_value(why)}}));
                        return;
                    }
                    roundedTimes.look(target_of[i], value);
                }
                else if (t == 'D')
                {
                    value = sqlsel::iso_date_to_dtos(value);
                }
                std::string gate_err;
                dottalk::fieldstore::StoreRefusal refusal;
                if (!dottalk::fieldstore::validate_and_normalize(area, f1, value, gate_err, &refusal))
                {
                    refuse(gate_err.empty() ? message_text(MessageId::ImportSqlFieldRefusal) : gate_err);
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
                    row_writes.emplace_back(static_cast<int>(target_of[i] + 1), row.values[i]);

            std::string gate_err;
            int refused_field1 = 0;
            if (!xbase::cli::gateFieldWrites(area, row_writes, &gate_err, &refused_field1))
            {
                std::cout << message_text(MessageId::ImportSqlImportRefused);
                std::cout << message_text(MessageId::ImportSqlLinePrefix) << lineNumber << ": "
                          << (gate_err.empty() ? message_text(MessageId::ImportSqlWriteRefusal) : gate_err);
                if (refused_field1 >= 1 &&
                    refused_field1 <= static_cast<int>(area.fields().size()))
                    std::cout << message_text(MessageId::ImportSqlField,
                        {{"arg1", display_value(area.fields()[static_cast<std::size_t>(refused_field1) - 1].name)}});
                std::cout << message_text(MessageId::ImportSqlNothingImported);
                return;
            }

            // AIF-184 RD2: a field the file has no column for gets its DEFAULT,
            // and a row left without a REQUIRED value refuses the file. A column
            // that is there gave its value, also when it is empty or NULL.
            if (new_row_rules.any())
            {
                dottalk::newrow::Row whole;
                for (std::size_t i = 0; i < row.values.size(); ++i)
                {
                    const int f1 = static_cast<int>(target_of[i] + 1);
                    if (row.is_null[i]) whole.nulls.insert(f1);
                    else whole.values[f1] = row.values[i];
                }
                std::vector<int> filled;
                std::string why;
                if (!new_row_rules.complete(whole, filled, why))
                {
                    std::cout << message_text(MessageId::ImportSqlImportRefused);
                    std::cout << message_text(MessageId::ImportSqlRowError,
                        {{"arg1", display_value(lineNumber)},
                         {"arg2", display_value(why)}});
                    return;
                }
                for (const int f1 : filled) row.fills.emplace_back(f1, whole.values[f1]);
            }
            // PER-ROW CHECKS GO HERE (foreign keys, triggers): the row is
            // complete, the table fence is held, and nothing has been written.
            plan.push_back(std::move(row));
        }

        // A MEMO COLUMN NEEDS AN ATTACHED MEMO STORE (AIF-206, 2026-12-16).
        // Measured: DDL CREATE ... SEED CSV opened its new table without the
        // memo attach USE does, so the first memo cell failed in pass two
        // ("memo backend not attached after 0 row(s) were written") and left
        // a blank row behind. Refuse here, before the first append.
        {
            bool memo_column = false;
            for (const std::size_t k : target_of)
            {
                const char ft = static_cast<char>(std::toupper(
                    static_cast<unsigned char>(area.fields()[k].type)));
                if (ft == 'M') { memo_column = true; break; }
            }
            if (memo_column && !plan.empty() &&
                dottalk::cli::memo_field_store::memo_store_for_area(area) == nullptr)
            {
                std::cout << message_text(MessageId::ImportSqlImportRefused);
                std::cout << message_text(MessageId::ImportSqlNoMemoStore);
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
        // field the generator would mint is not among the imported columns.
        //
        // MINT AT THE LAST NANOSECOND (per-row path). The per-row append is
        // dottalk_append_blank_raw_locked(): it appends under the fence this
        // command already holds (borrowed, not retaken) and runs the key
        // generator APPEND uses, so a stamped key field that is not
        // imported comes out minted rather than blank -- a stamped blank can
        // never be filled. The generator scans the table per append; ruling
        // B-d replaces that scan with a counter in a later PR.
        cli::bulk::Options sink_opts;
        sink_opts.legacy_switch = "DOTTALK_IMPORTSQL_BULK";
        sink_opts.writes_memo_payloads = true;
        {
            std::vector<std::string> minters;
            bool minters_known = true;
            // The fields the append numbers (K-h: the primary key or an AUTOINC field).
            try { minters = dottalk::rowkeys::minted_field_names(area); }
            catch (...) { minters_known = false; }
            std::string uncovered;
            for (const std::string& name : minters)
            {
                for (std::size_t i = 0; uncovered.empty() && i < nf; ++i)
                {
                    if (std::find(target_of.begin(), target_of.end(), i) != target_of.end())
                        continue;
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
                sink_opts.force_reason = message_text(MessageId::ImportSqlKeyRegistry);
            }
            else if (!uncovered.empty())
            {
                sink_opts.force_per_row = true;
                sink_opts.force_reason = message_text(MessageId::ImportSqlMintKey,
                    {{"arg1", display_value(uncovered)}});
            }
        }
        sink_opts.per_row_append = [](xbase::DbArea& a) {
            std::uint64_t rn = 0;
            return dottalk_append_blank_raw_locked(a, rn);
        };
        // The raw append and writeCurrent() run no index hooks; put each row's
        // keys into every attached tag (cli/import_index.hpp).
        sink_opts.per_row_after_write = [](xbase::DbArea& a) {
            return cli::importidx::index_appended_row(a);
        };

        // DQ-0149 K3 second part: no imported row may repeat a key, against the
        // stored rows or another imported row; one repeat refuses the whole
        // import before any row is written. A key field the append mints (not
        // imported) is not checked.
        // AIF-184 FK2: and every reference must name a stored parent row. The
        // parent stays locked until the rows are in (import_checks).
        std::vector<dottalk::keys::KeyChange> import_checks;
        if (!plan.empty() && dottalk::keys::has_write_checks(area))
        {
            std::vector<dottalk::keys::RowWrite> kw;
            kw.reserve(plan.size());
            std::uint64_t next = area.recCount64();
            for (const PlannedRow& row : plan)
            {
                std::vector<std::pair<int, std::string>> vals;
                std::set<int> nulls;
                for (std::size_t i = 0; i < row.values.size(); ++i)
                {
                    const int f1 = static_cast<int>(target_of[i] + 1);
                    if (row.is_null[i]) nulls.insert(f1);
                    else vals.emplace_back(f1, row.values[i]);
                }
                dottalk::keys::RowWrite w;
                w.new_recno = ++next;
                w.row = dottalk::keys::user_row(area, vals);
                for (const auto& f : row.fills) w.row.values[f.first] = f.second;
                w.row.nulls = std::move(nulls);
                w.row.from_current = false;
                dottalk::keys::mark_minted(area, w.row);
                kw.push_back(std::move(w));
            }
            dottalk::keys::KeyRefusal refusal;
            std::string kerr;
            if (!dottalk::keys::check_writes(area, kw, import_checks, refusal, kerr))
            {
                std::cout << message_text(MessageId::ImportSqlImportRefused);
                std::cout << "  " << (kerr.empty() ? refusal.message() : (message_text(MessageId::ImportSqlKeyCheck,
                    {{"arg1", display_value(kerr)}})));
                if (kerr.empty() && refusal.other_recno > area.recCount64())
                    std::cout << message_text(MessageId::ImportSqlImportedRecord,
                        {{"arg1", display_value(refusal.other_recno)}});
                std::cout << "\n";
                return;
            }
        }

        if (g_map != nullptr)
        {
            std::cout << "\n";
            for (const std::string& l : g_map->report(kJsonNull))
                std::cout << "  " << l << "\n";
            std::vector<std::string> minted;
            try { minted = dottalk::rowkeys::minted_field_names(area); } catch (...) {}
            if (const std::string blank = g_map->unfilled(minted); !blank.empty())
                std::cout << message_text(MessageId::ImportSqlMapUnfilled, {{"arg1", display_value(blank)}});
        }
        if (check_only)   // MAP CHECK: every gate passed, and nothing is written
        {
            std::cout << message_text(MessageId::ImportSqlMapChecked, {{"arg1", display_value(plan.size())}});
            return;
        }

        if (!plan.empty())
        {
            const std::uint64_t before = area.recCount64();
            cli::bulk::RowSink sink(area, std::move(sink_opts));
            const bool bulk = sink.path() == cli::bulk::Path::Bulk;
            if (!sink.ok())
            {
                std::cout << message_text(MessageId::ImportSqlImportFailed);
                std::cout << message_text(MessageId::ImportSqlStartWrite,
                    {{"arg1", display_value(sink.path_name())}});
                return;
            }
            auto written = [&]() -> std::uint64_t {
                return bulk ? area.recCount64() - before : sink.rows();
            };
            cli_blob::BlobTally blobTally;   // DQ-0084 B3: length + SHA-256 per BLOB field
            for (const PlannedRow& row : plan)
            {
                if (!sink.stage())
                {
                    (void)sink.finish();
                    std::cout << message_text(MessageId::ImportSqlImportFailed);
                    std::cout << message_text(MessageId::ImportSqlLinePrefix) << row.lineNumber
                              << (bulk ? message_text(MessageId::ImportSqlBulkFailed) : message_text(MessageId::ImportSqlAppendFailed))
                              << message_text(MessageId::ImportSqlWritten, {{"arg1", display_value(written())}});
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
                    bool ok = false;
                    const std::size_t k = target_of[i];
                    const int f1 = static_cast<int>(k + 1);
                    if (row.is_null[i])
                    {
                        ok = sink.set_null(f1);
                        if (ok && xbase::is_x64_blob_field(area, f1)) blobTally.add_null(k);
                    }
                    else if (xbase::is_x64_blob_field(area, f1))
                    {
                        // DQ-0084 B3: the bytes become a Binary object (the
                        // APPEND MEMO path: SET BLOBMAX, copy-on-write).
                        std::string stored;
                        ok = ::cli::blob_object_for_bytes(area, f1,
                                                          row.values[i], stored, store_err);
                        if (ok) area.set(f1, stored);
                        if (ok) blobTally.add(k, row.values[i]);
                    }
                    else
                        ok = dottalk::cli::memo_field_store::store_user_value(
                              area, f1, row.values[i], store_err);
                    if (!ok)
                    {
                        (void)sink.finish();
                        std::cout << message_text(MessageId::ImportSqlImportFailed);
                        std::cout << message_text(MessageId::ImportSqlLinePrefix) << row.lineNumber << message_text(MessageId::ImportSqlColumnPrefix) << (i + 1)
                                  << " (" << scan.normalizedHeaders[i] << "): "
                                  << (row.is_null[i] ? message_text(MessageId::ImportSqlNullFailed)
                                      : (store_err.empty() ? message_text(MessageId::ImportSqlSetFailed) : store_err))
                                  << message_text(MessageId::ImportSqlWritten,
                                      {{"arg1", display_value(written())}});
                        return;
                    }
                }
                for (const auto& f : row.fills)
                {
                    if (area.fieldIsNullable(f.first)) (void)area.setFieldNull(f.first, false);
                    (void)sink.set(f.first, f.second);
                }
                if (!sink.commit())
                {
                    (void)sink.finish();
                    std::cout << message_text(MessageId::ImportSqlImportFailed);
                    std::cout << message_text(MessageId::ImportSqlLinePrefix) << row.lineNumber
                              << (bulk ? message_text(MessageId::ImportSqlBulkFailed) : message_text(MessageId::ImportSqlCurrentFailed))
                              << message_text(MessageId::ImportSqlWritten, {{"arg1", display_value(written())}});
                    return;
                }
            }
            if (!sink.finish())
            {
                std::cout << message_text(MessageId::ImportSqlImportFailed);
                std::cout << message_text(MessageId::ImportSqlFinalBulk, {{"arg1", display_value(written())}});
                return;
            }
            importedRows = static_cast<std::size_t>(written());
            indexMisses = static_cast<std::size_t>(sink.index_misses());
            // Which path wrote the rows, and why when it was not the bulk one.
            std::cout << message_text(MessageId::ImportSqlWritePath, {{"arg1", display_value(sink.path_name())}});
            if (!bulk) std::cout << " (" << sink.why_per_row() << ")";
            std::cout << "\n";
            blobTally.print("IMPORT", [&](std::size_t k) { return area.fields()[k].name; }, std::cout);
        }

        if (indexMisses > 0)
        {
            const int area0 = cli::slot_of_area(&area);
            if (area0 >= 0) dottalk::table::set_stale(area0, true);
            std::cout << message_text(MessageId::ImportSqlIndexWarning, {{"arg1", display_value(indexMisses)}});
        }

        roundedTimes.report([&](std::size_t k) { return area.fields()[k].name; },
                            [](const std::string& l) { std::cout << l << "\n"; });

        std::cout << "\n";
        std::cout << message_text(MessageId::ImportSqlImportOk);
        std::cout << message_text(MessageId::ImportSqlRowsImported, {{"arg1", display_value(importedRows)}});
        g_importsql_last_file_ok = true;
    }
}

static void print_importsql_usage_contract()
{
    std::cout
        << message_text(MessageId::ImportSqlUsage);
}

static void print_exportsql_usage_contract()
{
    std::cout
        << message_text(MessageId::ExportSqlUsage);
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

    std::cout << message_text(MessageId::ImportSqlInvoked);

    std::string subcmd;
    iss >> subcmd;

    if (subcmd.empty())
    {
        std::cout << message_text(MessageId::ImportSqlShortUsage);
        return;
    }

    std::string mode = normalize_field_name(subcmd);

    if (mode == "IMPORTSQL")
    {
        iss >> subcmd;
        if (subcmd.empty())
        {
            std::cout << message_text(MessageId::ImportSqlShortUsage);
            return;
        }
        mode = normalize_field_name(subcmd);
    }

    if (mode == "PREVIEW")
    {
        std::string file;
        iss >> file;
        const char delim = parse_common_options(iss);

        std::cout << message_text(MessageId::ImportSqlPreviewMode);
        if (!file.empty())
            std::cout << message_text(MessageId::ImportSqlFile, {{"arg1", display_value(file)}});

        run_preview_file_profile(file, delim);
    }
    else if (mode == "VALIDATE")
    {
        std::string file;
        iss >> file;
        const char delim = parse_common_options(iss);

        std::cout << message_text(MessageId::ImportSqlValidateMode);
        if (!file.empty())
            std::cout << message_text(MessageId::ImportSqlFile, {{"arg1", display_value(file)}});

        const ValidateResult result = run_profile_scan(file, delim);
        print_validate_report(result, delim);
    }
    else if (mode == "SCHEMA")
    {
        std::string file;
        iss >> file;
        const char delim = parse_common_options(iss);

        std::cout << message_text(MessageId::ImportSqlSchemaMode);
        if (!file.empty())
            std::cout << message_text(MessageId::ImportSqlFile, {{"arg1", display_value(file)}});

        const ValidateResult result = run_profile_scan(file, delim);
        std::cout << message_text(MessageId::ImportSqlDelimiter,
            {{"arg1", display_value(delimiter_label(delim))}});
        print_header_warnings(result.headerIssue);

        if (result.firstBadLine != 0)
        {
            std::cout << message_text(MessageId::ImportSqlErrorBlock);
            std::cout << message_text(MessageId::ImportSqlWrongWidth,
                {{"arg1", display_value(result.firstBadLine)},
                 {"arg2", display_value(result.expectedColumns)},
                 {"arg3", display_value(result.actualColumns)}});
            std::cout << message_text(MessageId::ImportSqlSchemaFailed);
            return;
        }

        if (!result.ok)
        {
            std::cout << message_text(MessageId::ImportSqlSchemaFailed);
            return;
        }

        print_schema_report(result);

        std::cout << message_text(MessageId::ImportSqlSchemaOk);
    }
    else if (mode == "CREATE")
    {
        std::string file;
        std::string toKw;
        std::string table;
        iss >> file >> toKw >> table;

        const char delim = parse_common_options(iss);

        std::cout << message_text(MessageId::ImportSqlCreateMode);
        if (!file.empty())
            std::cout << message_text(MessageId::ImportSqlFile, {{"arg1", display_value(file)}});
        if (!table.empty())
            std::cout << message_text(MessageId::ImportSqlTarget, {{"arg1", display_value(table)}});
        std::cout << message_text(MessageId::ImportSqlDelimiter,
            {{"arg1", display_value(delimiter_label(delim))}});

        if (normalize_field_name(toKw) != "TO")
        {
            std::cout << message_text(MessageId::ImportSqlCreateFailed);
            std::cout << message_text(MessageId::ImportSqlCreateSyntax);
            return;
        }

        const ValidateResult result = run_profile_scan(file, delim);

        print_header_warnings(result.headerIssue);

        if (result.firstBadLine != 0)
        {
            std::cout << message_text(MessageId::ImportSqlErrorBlock);
            std::cout << message_text(MessageId::ImportSqlWrongWidth,
                {{"arg1", display_value(result.firstBadLine)},
                 {"arg2", display_value(result.expectedColumns)},
                 {"arg3", display_value(result.actualColumns)}});
            std::cout << message_text(MessageId::ImportSqlCreateFailed);
            return;
        }

        if (!result.ok)
        {
            std::cout << message_text(MessageId::ImportSqlCreateFailed);
            return;
        }

        print_create_report(result, table);

        std::cout << message_text(MessageId::ImportSqlCreateOk);
    }
    else if (mode == "FILE")
    {
        std::string file;
        std::string toKw;
        std::string table;
        iss >> file >> toKw >> table;

        std::optional<std::string> nullToken;
        const char delim = parse_common_options(iss, &nullToken);

        std::cout << message_text(MessageId::ImportSqlFileMode);
        if (!file.empty())
            std::cout << message_text(MessageId::ImportSqlFile, {{"arg1", display_value(file)}});
        if (!table.empty())
            std::cout << message_text(MessageId::ImportSqlTarget, {{"arg1", display_value(table)}});
        std::cout << message_text(MessageId::ImportSqlDelimiter,
            {{"arg1", display_value(delimiter_label(delim))}});

        if (normalize_field_name(toKw) != "TO")
        {
            std::cout << message_text(MessageId::ImportSqlFailedBlock);
            std::cout << message_text(MessageId::ImportSqlFileSyntax);
            return;
        }

        if (nullToken)
            std::cout << message_text(MessageId::ImportSqlNullToken, {{"arg1", display_value(*nullToken)}});
        run_file_import(area, file, table, delim, nullToken ? &*nullToken : nullptr);
    }
    else if (mode == "MAP")
    {
        std::string sub, mapfile, file, toKw, table, more;
        // A name with a space in it goes in double quotes.
        auto name = [&](std::string& s) { iss >> std::quoted(s, '"', '\0'); };
        iss >> sub;
        name(mapfile);
        name(file);
        iss >> toKw >> table >> more;
        const std::string verb = normalize_field_name(sub);

        std::cout << message_text(MessageId::ImportSqlMapMode);
        if (!sub.empty())
            std::cout << message_text(MessageId::ImportSqlMapCommand, {{"arg1", display_value(sub)}});
        if (!mapfile.empty())
            std::cout << message_text(MessageId::ImportSqlMapFile, {{"arg1", display_value(mapfile)}});

        if ((verb != "CHECK" && verb != "LOAD") || normalize_field_name(toKw) != "TO" || table.empty() || !more.empty())
        {
            std::cout << message_text(MessageId::ImportSqlMapSyntax);
            return;
        }
        std::cout << message_text(MessageId::ImportSqlFile, {{"arg1", display_value(file)}});
        std::cout << message_text(MessageId::ImportSqlTarget, {{"arg1", display_value(table)}});
        if (!current_area_matches_target(area, table))
        {
            run_file_import(area, file, table, ',');   // says which table to open
            return;
        }

        std::vector<cli::import_map::Field> fields;
        for (std::size_t i = 0; i < area.fields().size(); ++i)
        {
            const auto& f = area.fields()[i];
            fields.push_back({textio::up(textio::trim(f.name)), static_cast<char>(std::toupper(static_cast<unsigned char>(f.type))),
                              static_cast<int>(f.decimals), area.fieldIsNullable(static_cast<int>(i + 1))});
        }
        cli::import_map::Map map;
        std::string why;
        if (!map.load(mapfile, std::move(fields), why))
        {
            std::cout << message_text(MessageId::ImportSqlImportRefused);
            std::cout << message_text(MessageId::ImportSqlSourceError, {{"arg1", display_value(why)}});
            return;
        }
        g_sdf_spec = map.places;
        g_sqlite_table = map.sqlite_table;
        std::cout << message_text(MessageId::ImportSqlDelimiter, {{"arg1", display_value(delimiter_label(map.delim))}});
        struct MapScope { ~MapScope() { g_map = nullptr; } } scope;
        g_map = &map;
        run_file_import(area, file, table, map.delim, nullptr, verb == "CHECK");
    }
    else
    {
        std::cout << message_text(MessageId::ImportSqlUnknownCommand, {{"arg1", display_value(subcmd)}});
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

    std::cout << message_text(MessageId::ExportSqlInvoked);

    std::string subcmd;
    iss >> subcmd;

    if (subcmd.empty())
    {
        std::cout << message_text(MessageId::ExportSqlShortUsage);
        return;
    }

    std::string mode = normalize_field_name(subcmd);

    if (mode == "EXPORTSQL")
    {
        iss >> subcmd;
        if (subcmd.empty())
        {
            std::cout << message_text(MessageId::ExportSqlShortUsage);
            return;
        }
        mode = normalize_field_name(subcmd);
    }

    if (mode == "PREVIEW")
    {
        std::string table;
        iss >> table;

        std::cout << message_text(MessageId::ImportSqlPreviewMode);
        if (!table.empty())
            std::cout << message_text(MessageId::ImportSqlTable, {{"arg1", display_value(table)}});

        std::cout << message_text(MessageId::ExportSqlPreviewPending);
    }
    else if (mode == "FILE")
    {
        std::string table;
        std::string to_kw;
        std::string file;

        iss >> table >> to_kw >> file;

        std::cout << message_text(MessageId::ImportSqlFileMode);
        if (!table.empty())
            std::cout << message_text(MessageId::ImportSqlTable, {{"arg1", display_value(table)}});
        if (!to_kw.empty())
            std::cout << message_text(MessageId::ImportSqlKeyword, {{"arg1", display_value(to_kw)}});
        if (!file.empty())
            std::cout << message_text(MessageId::ImportSqlFile, {{"arg1", display_value(file)}});

        std::cout << message_text(MessageId::ExportSqlFilePending);
    }
    else
    {
        std::cout << message_text(MessageId::ExportSqlUnknownCommand, {{"arg1", display_value(subcmd)}});
    }
}


// AIF-205 C1: the external row-source registry (see cmd_importsql.hpp).
namespace importsql_ext
{
    void register_format(const std::string& name, Reader reader, Describer describer)
    {
        ext_registry()[normalize_field_name(name)] = reader;
        ext_describers()[normalize_field_name(name)] = describer;
    }
    std::vector<std::pair<std::string, std::string>> describe_source(const std::string& name,
                                                                     const std::string& source)
    {
        auto it = ext_describers().find(normalize_field_name(name));
        if (it == ext_describers().end() || it->second == nullptr) return {};
        return it->second(source);
    }
    bool format_registered(const std::string& name)
    {
        return ext_registry().count(normalize_field_name(name)) != 0;
    }
}
