// @dottalk.file v1
// subsystem: cli
// layer: command
// owns: DESCRIBE, the self-describing-object report
// project: project.x64base.runtime
// lane: self-describing-objects
// owner: member.derald
// status: experimental

// src/cli/cmd_describe.cpp
// @dottalk.usage v1
// owner: DOT|DESCRIBE
// command: DESCRIBE
// category: diagnostics
// status: experimental
// noargs: report
// effect: report
// mutates: none
// usage-access: DESCRIBE USAGE
// summary:
//   Report what an open table says about itself, for any user interface to
//   render from: each field's facts (name, type, length, decimals, nullable,
//   primary) and its display hints (width in character cells, alignment,
//   caption), every hint tagged with where it came from.
//
// usage:
//   DESCRIBE
//   DESCRIBE <alias>
//   DESCRIBE [<alias>] AS JSON
//   DESCRIBE [<alias>] AS TEXT
//   DESCRIBE [<alias>] AS TABLE <out.dbf>
//   DESCRIBE DATABASE <dir> [AS JSON]
//   DESCRIBE AGENT <name> [AS JSON]
//   DESCRIBE FUNCTION <name> [AS JSON]
//   DESCRIBE COMMAND <name> [AS JSON]
//   DESCRIBE EXPR <expression> [AS JSON]
//   DESCRIBE SQLSEL SELECT ... [FIT <cols>x<rows>] [AS JSON]
//   DESCRIBE VIEW <name> [FIT <cols>x<rows>] [AS JSON]
//   DESCRIBE USAGE
//
// notes:
//   Phase D1 of the self-describing-objects contract (owner rulings D-a..D-l,
//   2026-12-14). With no alias it describes the current area.
//   FACTS come from the table and are never overridden. HINTS (width, align,
//   caption, format, hidden, help) may be replaced by later layers; each
//   carries a provenance string: derived:<rule>, default:<rule>,
//   domain:<NAME> or stored (phase D2: schemas/SYSDISPFLD + SYSDISPDOM of the
//   table's own database, domains resolved up the database chain).
//   Widths are character cells, never pixels; a renderer maps them with its
//   own font.
//   The width DESCRIBE reports is the value width LIST uses, from the same
//   function (cli::fielddisp), so the two cannot disagree.
//   AS JSON prints the describe_v1 document, keys in contract order.
//   AS TABLE <out.dbf> writes one X64 row per field (relative paths under TMP;
//   never overwrites).
//   FIT <cols>x<rows> (D3a) adds how the fields lay out on a character screen
//   of that size: grid pages of columns, rows visible, and the record form
//   (cli/field_fit.hpp; provenance derived:fit_v1). TEXT and JSON only.
//   DATABASE <dir> (metadata viewer M1, DQ-0091) describes every DBF of a
//   folder, or of a bundle root's dbf/ folder, without opening a work area:
//   per table the same field objects, plus index containers and tags, the
//   LMDB env behind a CDX (present or not), relations from the table's DDL
//   sidecar, the primary key and the field-rule bindings. Read-only: nothing
//   is built, repaired or written (include/cli/describe_database.hpp).
//   FUNCTION <name> (D4, DQ-0012) reports an expression function: its
//   arguments with their types, the type and width it returns and where that
//   width comes from, and the summary, syntax and examples HELP has. The types
//   are declared in cli/expr/function_signature.hpp; the evaluator does not
//   read them. A DEFFN function reports its argument counts only.
//   COMMAND <name> (DQ-0069) reports the forms a command accepts, read from its
//   usage contract in the HELP store: the fixed words, the blanks to fill in,
//   which may be left out or repeated, and the allowed values where the usage
//   line lists them. It also says what the command changes (effect, mutates)
//   and which of its lines reports its own state as JSON (state_report).
//   A usage line it cannot read is reported as text with the reason, never
//   guessed at. A new form shows after the next CMDHELP BUILD.
//   EXPR <expression> (D4) reports what an expression over the current table
//   returns: type, width, whether it can be NULL, and the fields it reads. It
//   reads the field list, never a row, and refuses an expression that cannot
//   run (unknown field or function, wrong argument count, mixed types).
//   SQLSEL SELECT ... (D4) reports the columns of a query, which may read the
//   workspace's views. The query RUNS over the open tables
//   and its rows are dropped; nothing is written, and only SELECT is taken. Its
//   types are SQLSEL's own, which can differ from EXPR's for a function SQLSEL
//   has no type for (YEAR is text there today, 2026-12-22). A column that
//   copies a field takes the field's display hints; a computed column takes
//   the width of its widest value (provenance measured:rows).
//   VIEW <name> (DQ-0263) reports the columns a reader of that view gets, as
//   SQLSEL SELECT * FROM <name> returns them, so a grid or form can use a view
//   as it uses a table. The view RUNS once and its rows are dropped. DESCRIBE
//   <name> does the same when no open table has that alias. A view is read-only.
//   The words AS JSON, AS TEXT and FIT <c>x<r> at the END of the line belong to
//   DESCRIBE, not to the expression or query.
//   Not yet, refused by name: ORDER, WORKSPACE.
//   Same verb as DESCRIBE in Oracle, MySQL, DuckDB, Snowflake, Spark and Db2,
//   and as the ISO SQL dynamic-SQL DESCRIBE: those report facts only; the
//   display hints are this engine's addition.
//
// risk:
//   mutates_table_data: no
//
// related:
//   STRUCT
//   LIST
//   DDL
//

#include "cli/xcol_store.hpp"
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <filesystem>
#include <sstream>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "cli/agents.hpp"
#include "cli/describe_command.hpp"
#include "cli/describe_database.hpp"
#include "cli/describe_function.hpp"
#include "cli/describe_query.hpp"
#include "cli/command_output.hpp"
#include "cli/display_catalog.hpp"
#include "cli/field_display.hpp"
#include "cli/field_fit.hpp"
#include "cli/foreign_keys.hpp"
#include "cli/key_catalog.hpp"
#include "cli/workspace_views.hpp"
#include "workareas.hpp"
#include "workarea_util.hpp"

#if __has_include("cli/path_resolver.hpp") && __has_include("cli/cmd_setpath.hpp")
  #include "cli/path_resolver.hpp"
  #include "cli/cmd_setpath.hpp"
  #define DESCRIBE_HAVE_PATHS 1
#else
  #define DESCRIBE_HAVE_PATHS 0
#endif
#include "xbase.hpp"

namespace {

std::string desc_upper(std::string s)
{
    for (char& ch : s) ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
    return s;
}

std::vector<std::string> desc_tokens(const std::string& rest)
{
    std::vector<std::string> out;
    std::istringstream in(rest);
    std::string t;
    while (in >> t) out.push_back(t);
    return out;
}

void print_describe_usage()
{
    cli::cmdout::print_line("Usage:");
    cli::cmdout::print_line("  DESCRIBE                     describe the current table");
    cli::cmdout::print_line("  DESCRIBE <alias>             describe an open table by alias");
    cli::cmdout::print_line("  DESCRIBE [<alias>] AS JSON   the describe_v1 document");
    cli::cmdout::print_line("  DESCRIBE [<alias>] AS TEXT   the report (default)");
    cli::cmdout::print_line("  DESCRIBE [<alias>] FIT <cols>x<rows> [AS JSON]   how the fields lay out on that screen");
    cli::cmdout::print_line("                               (grid pages of columns, rows visible, record form)");
    cli::cmdout::print_line("  DESCRIBE [<alias>] AS TABLE <out.dbf>   one row per field, as an X64 table");
    cli::cmdout::print_line("                               (a relative path lands under TMP; never overwrites)");
    cli::cmdout::print_line("  DESCRIBE DATABASE <dir> [AS JSON]   every table of a database: fields, index tags,");
    cli::cmdout::print_line("                               LMDB envs, relations, primary key, rule bindings (read-only)");
    cli::cmdout::print_line("  DESCRIBE AGENT <name> [AS JSON]   an agent object's contract (AIF-204)");
    cli::cmdout::print_line("  DESCRIBE FUNCTION <name> [AS JSON]   an expression function: argument types, result type and width");
    cli::cmdout::print_line("  DESCRIBE COMMAND <name> [AS JSON]   the forms a command accepts, their blanks, and what it changes");
    cli::cmdout::print_line("  DESCRIBE EXPR <expression> [AS JSON]   what an expression over the current table returns;");
    cli::cmdout::print_line("                               reads no row");
    cli::cmdout::print_line("  DESCRIBE SQLSEL SELECT ... [FIT <cols>x<rows>] [AS JSON]   a query's columns; the query runs,");
    cli::cmdout::print_line("                               its rows are dropped");
    cli::cmdout::print_line("  DESCRIBE VIEW <name> [FIT <cols>x<rows>] [AS JSON]   the columns a view returns; the view runs,");
    cli::cmdout::print_line("                               its rows are dropped");
    cli::cmdout::print_line("  DESCRIBE USAGE               this text");
    cli::cmdout::print_line("Notes:");
    cli::cmdout::print_line("  - Facts (type, length, decimals, null, key) are the table's own and are never overridden.");
    cli::cmdout::print_line("  - Hints (width, align, caption, format, hidden, help) say where they came from:");
    cli::cmdout::print_line("    derived, default, domain:<NAME> or stored. Widths are character cells, never pixels.");
    cli::cmdout::print_line("  - Stored hints live in the table's database (schemas/SYSDISPFLD, SYSDISPDOM) and are");
    cli::cmdout::print_line("    written from the DDL schema file: DDL CREATE DBF ... FROM, or DDL DISPLAY FROM ... TO.");
    cli::cmdout::print_line("  - FIT is character-cell arithmetic (provenance derived:fit_v1): grid chrome 3 lines,");
    cli::cmdout::print_line("    form chrome 2 lines, hidden fields skipped, captions as headers. It reads no rows.");
    cli::cmdout::print_line("  - Not yet: ORDER / WORKSPACE objects.");
}

void refuse(const std::string& why)
{
    cli::cmdout::print_line("DESCRIBE: " + why);
}

// An open area whose alias matches `token`, case-insensitively; -1 when none.
int find_open_slot(const std::string& token)
{
    const std::string want = desc_upper(token);
    for (std::size_t i = 0; i < workareas::count(); ++i) {
        const xbase::DbArea* a = workareas::db_const(i);
        if (!a) continue;
        bool open = false;
        try { open = a->isOpen(); } catch (...) { open = false; }
        if (!open) continue;
        if (desc_upper(a->name()) == want) return static_cast<int>(i);
    }
    return -1;
}

std::string file_base(const xbase::DbArea& a)
{
    try {
        return std::filesystem::path(a.filename()).filename().string();
    } catch (...) {
        return std::string();
    }
}

std::string type_text(char t)
{
    return std::string(1, t);
}

// DQ-0149 K1: the KEY column. The one-field key reads PRIMARY as before; a
// part of a composite key reads PK <position>/<parts>.
std::string key_text(const cli::fielddisp::FieldDescription& d)
{
    if (d.primary) return "PRIMARY";
    if (d.autoinc) return "AUTOINC";
    if (d.key_seq > 0 && d.key_parts >= 2)
        return "PK " + std::to_string(d.key_seq) + "/" + std::to_string(d.key_parts);
    return "-";
}

void print_fit_text(const cli::fielddisp::FitResult& r)
{
    using namespace cli::fielddisp;
    cli::cmdout::print_line("  FIT " + std::to_string(r.cols) + "x" + std::to_string(r.rows) + "  (" +
                            kFitRule + "; grid chrome " + std::to_string(kFitGridChrome) +
                            " lines, form chrome " + std::to_string(kFitFormChrome) + " lines)");
    cli::cmdout::print_line("    grid: " + std::to_string(r.grid_rows_visible) + " data rows, " +
                            std::to_string(r.grid_pages) + " page(s) of columns");
    for (int p = 1; p <= r.grid_pages; ++p) {
        std::string line = "      page " + std::to_string(p) + ":";
        int used = 0;
        for (const auto& c : r.columns) {
            if (c.page != p) continue;
            used += (used == 0 ? 0 : kFitColGap) + c.width;
            line += " " + c.name + "(" + std::to_string(c.width) + (c.truncated ? ", cut" : "") + ")";
        }
        line += "  = " + std::to_string(used) + " cells";
        cli::cmdout::print_line(line);
    }
    if (!r.skipped_hidden.empty()) {
        std::string line = "      hidden, not shown:";
        for (const auto& n : r.skipped_hidden) line += " " + n;
        cli::cmdout::print_line(line);
    }
    cli::cmdout::print_line("    form: label " + std::to_string(r.form_label_width) + ", value " +
                            std::to_string(r.form_value_width) + ", " +
                            std::to_string(r.form_fields_per_page) + " fields per page, " +
                            std::to_string(r.form_pages) + " page(s), two-up " +
                            (r.form_two_up ? "yes" : "no"));
    if (!r.form_truncated.empty()) {
        std::string line = "      cut in the form:";
        for (const auto& t : r.form_truncated) line += " " + t.name + " (" + t.reason + ")";
        cli::cmdout::print_line(line);
    }
}

nlohmann::ordered_json fit_json(const cli::fielddisp::FitResult& r)
{
    using nlohmann::ordered_json;
    using namespace cli::fielddisp;
    ordered_json shown = ordered_json::array(), paged = ordered_json::array(),
                 cols = ordered_json::array();
    for (const auto& c : r.columns) {
        (c.page == 1 ? shown : paged).push_back(c.name);
        cols.push_back(ordered_json{{"name", c.name}, {"header", c.header}, {"width", c.width},
                                    {"page", c.page}, {"truncated", c.truncated}});
    }
    ordered_json cut = ordered_json::array();
    for (const auto& t : r.form_truncated) cut.push_back(ordered_json{{"name", t.name}, {"reason", t.reason}});
    ordered_json f;
    f["request"] = std::to_string(r.cols) + "x" + std::to_string(r.rows);
    f["cols"] = r.cols;
    f["rows"] = r.rows;
    f["unit"] = "cell";
    f["columns_shown"] = std::move(shown);
    f["columns_paged"] = std::move(paged);
    f["skipped_hidden"] = r.skipped_hidden;
    f["grid"] = ordered_json{{"chrome_lines", kFitGridChrome}, {"column_gap", kFitColGap},
                             {"rows_visible", r.grid_rows_visible}, {"row_height", 1},
                             {"pages", r.grid_pages}, {"columns", std::move(cols)}};
    f["record_layout"] = ordered_json{{"chrome_lines", kFitFormChrome}, {"label_sep", kFitLabelSep},
                                      {"label_width", r.form_label_width},
                                      {"value_width", r.form_value_width},
                                      {"fields_per_page", r.form_fields_per_page},
                                      {"pages", r.form_pages}, {"two_up", r.form_two_up},
                                      {"truncated", std::move(cut)}};
    f["prov"] = kFitRule;
    return f;
}

// The field table of a report: one line per field or result column, then the
// hint sources. `sources`, for a query, says where each column came from.
void print_field_rows(const std::vector<cli::fielddisp::FieldDescription>& fs,
                      const std::vector<std::string>* sources = nullptr)
{
    std::size_t name_w = 5;   // "FIELD"
    for (const auto& d : fs) name_w = std::max(name_w, d.name.size());

    char buf[64];
    auto pad = [](std::string s, std::size_t w) {
        if (s.size() < w) s.append(w - s.size(), ' ');
        return s;
    };

    cli::cmdout::print_line("     #  " + pad("FIELD", name_w) +
                            "  TYPE   LEN DEC  NULL  KEY      WIDTH  ALIGN  CAPTION");
    for (const auto& d : fs) {
        std::string line;
        std::snprintf(buf, sizeof buf, "  %4d  ", d.ordinal);
        line += buf;
        line += pad(d.name, name_w);
        std::snprintf(buf, sizeof buf, "  %-4s %5u %3u  %-4s  %-7s  %5d  %-5s  ",
                      type_text(d.type).c_str(), d.length, d.decimals,
                      d.nullable ? "yes" : "no",
                      key_text(d).c_str(),
                      d.display_width, d.align.c_str());
        line += buf;
        line += d.caption;
        // The field's rule (AIF-184 RD3), and stored or domain hints, that have no column of their own.
        std::string extra;
        if (d.required) extra += " required";
        if (!d.default_value.empty()) extra += " default=" + d.default_value;
        if (!d.domain.empty()) extra += " domain=" + d.domain;
        if (!d.format.empty()) extra += " format=" + d.format;
        if (d.hidden)          extra += " hidden";
        if (!d.help.empty())   extra += " help";
        if (!extra.empty()) line += "  [" + extra.substr(1) + "]";
        if (sources) line += "  <- " + ((*sources)[static_cast<std::size_t>(d.ordinal - 1)].empty()
                                            ? std::string("computed") : (*sources)[static_cast<std::size_t>(d.ordinal - 1)]);
        cli::cmdout::print_line(line);
    }

    // DQ-0149 K1: a composite primary key, in key order, and what it does not
    // do yet. A one-field key needs no line: its KEY cell says PRIMARY.
    {
        std::vector<std::string> parts;
        int nparts = 0;
        for (const auto& d : fs) {
            if (d.key_seq <= 0 || d.key_parts < 2) continue;
            nparts = d.key_parts;
            if (parts.size() < static_cast<std::size_t>(nparts)) parts.resize(static_cast<std::size_t>(nparts));
            parts[static_cast<std::size_t>(d.key_seq - 1)] = d.name;
        }
        if (nparts >= 2) {
            std::string names;
            for (const auto& n : parts) names += (names.empty() ? "" : ", ") + n;
            cli::cmdout::print_line("  primary key: " + names +
                                    " (repeats refused on write)");
        }
    }

    // Provenance, grouped so the report stays readable: one line per rule.
    std::vector<std::string> rules;
    for (const auto& d : fs) {
        for (const std::string* r : {&d.display_width_prov, &d.align_prov, &d.caption_prov,
                                     &d.format_prov, &d.hidden_prov, &d.help_prov}) {
            if (*r == "none" || *r == "default:shown") continue;
            if (std::find(rules.begin(), rules.end(), *r) == rules.end()) rules.push_back(*r);
        }
    }
    std::string prov = "  hints from:";
    for (const auto& r : rules) prov += " " + r;
    cli::cmdout::print_line(prov);
}

void print_text(const xbase::DbArea& a, const std::vector<cli::fielddisp::FieldDescription>& fs,
                const std::string& stored_source, const cli::fielddisp::FitResult* fitr)
{
    cli::cmdout::print_line(std::string("DESCRIBE ") + desc_upper(a.name()) + "  (" +
                            cli::fielddisp::kContract + ")");
    cli::cmdout::print_line("  kind: table  file: " + file_base(a) +
                            "  records: " + std::to_string(a.recCount()) +
                            "  fields: " + std::to_string(fs.size()));
    {
        // Columnar C1b: shown only when a column copy exists.
        const std::string xl = cli::xcol::status_line(const_cast<xbase::DbArea&>(a));  // reads stamps from disk only
        if (!xl.empty()) cli::cmdout::print_line("  " + xl);
    }
    print_field_rows(fs);
    // DQ-0149 K1, second part: UNIQUE keys from the table's own database
    // (SYSKEY/SYSKEYFLD), shown only when there are any.
    for (const auto& k : dottalk::keys::keys_for_area(a)) {
        cli::cmdout::print_line("  unique key " + k.name + ": " + dottalk::keys::join_fields(k) +
                                " (repeats refused on write)");
    }
    // AIF-184 FK2: the foreign keys it declares, and those that point at it.
    {
        std::vector<dottalk::fkeys::FKeyDef> out, in;
        std::string err;
        if (!dottalk::fkeys::keys_for_area(a, out, in, err)) cli::cmdout::print_line("  foreign keys: " + err);
        for (const auto& k : out)
            cli::cmdout::print_line("  foreign key " + k.name + ": " + dottalk::fkeys::join_fields(k.fields) + " -> " +
                                    k.parent + (k.hard ? " (checked on every write)" : " (declared, not checked)"));
        for (const auto& k : in)
            if (k.table != k.parent)
                cli::cmdout::print_line("  referenced by " + k.table + " (" + dottalk::fkeys::join_fields(k.fields) +
                                        "), foreign key " + k.name + (k.hard ? "" : " (declared, not checked)"));
    }
    cli::cmdout::print_line("  stored display properties: " + stored_source);
    if (fitr) print_fit_text(*fitr);
}

void print_json(const xbase::DbArea& a, const std::vector<cli::fielddisp::FieldDescription>& fs,
                const std::string& stored_source, const cli::fielddisp::FitResult* fitr)
{
    using nlohmann::ordered_json;
    ordered_json doc;
    doc["describe"] = cli::fielddisp::kContract;
    doc["object"] = ordered_json{
        {"kind", "table"},
        {"alias", desc_upper(a.name())},
        {"file", file_base(a)},
        {"records", a.recCount()}
    };
    doc["stored"] = stored_source;
    ordered_json fields = ordered_json::array();
    for (const auto& d : fs) fields.push_back(cli::describedb::field_json(d));
    doc["fields"] = std::move(fields);
    {
        // DQ-0149 K1, second part: present only when the table has UNIQUE keys.
        ordered_json keys = ordered_json::array();
        for (const auto& k : dottalk::keys::keys_for_area(a)) {
            ordered_json kf = ordered_json::array();
            for (const auto& f : k.fields) kf.push_back(f);
            keys.push_back(ordered_json{{"name", k.name}, {"kind", k.kind}, {"fields", std::move(kf)},
                                        {"enforced", false}});
        }
        if (!keys.empty()) doc["keys"] = std::move(keys);
    }
    if (fitr) doc["fit"] = fit_json(*fitr);

    std::istringstream lines(doc.dump(2));
    std::string line;
    while (std::getline(lines, line)) cli::cmdout::print_line(line);
}

void print_document(const nlohmann::ordered_json& doc)
{
    std::istringstream lines(doc.dump(2));
    std::string line;
    while (std::getline(lines, line)) cli::cmdout::print_line(line);
}

std::string trimmed(const std::string& s)
{
    const auto b = s.find_first_not_of(" \t\r\n");
    if (b == std::string::npos) return std::string();
    return s.substr(b, s.find_last_not_of(" \t\r\n") - b + 1);
}

// Take the last word off `s` and return it.
std::string pop_word(std::string& s)
{
    s = trimmed(s);
    const auto at = s.find_last_of(" \t");
    std::string w = at == std::string::npos ? s : s.substr(at + 1);
    s = at == std::string::npos ? std::string() : trimmed(s.substr(0, at));
    return w;
}

// The columns of a SELECT. With `view`, the SELECT reads that view and `text` is
// the view's own SELECT, shown to say what it is.
void describe_select_text(const std::string& text, const std::string& view, bool as_json,
                          bool want_fit, int cols, int rows)
{
    std::string err;
    cli::describeq::SelectDescription q;
    if (!cli::describeq::describe_select(view.empty() ? text : "SELECT * FROM " + view, q, err)) {
        refuse(err);
        return;
    }
    cli::fielddisp::FitResult fitr;
    if (want_fit) fitr = cli::fielddisp::fit(q.columns, cols, rows);
    if (!as_json) {
        cli::cmdout::print_line("DESCRIBE " + (view.empty() ? std::string("SQLSEL") : "VIEW " + view) + "  (" +
                                cli::fielddisp::kContract + ")");
        cli::cmdout::print_line("  " + text);
        cli::cmdout::print_line(std::string("  kind: ") + (view.empty() ? "query" : "view") +
                                "  rows: " + std::to_string(q.rows) +
                                "  columns: " + std::to_string(q.columns.size()) +
                                (view.empty() ? "" : "  read-only"));
        print_field_rows(q.columns, &q.sources);
        if (want_fit) print_fit_text(fitr);
        return;
    }
    nlohmann::ordered_json doc;
    doc["describe"] = cli::fielddisp::kContract;
    if (view.empty())
        doc["object"] = nlohmann::ordered_json{{"kind", "query"}, {"text", text}, {"rows", q.rows}};
    else
        doc["object"] = nlohmann::ordered_json{{"kind", "view"}, {"name", view}, {"text", text},
                                               {"rows", q.rows}, {"read_only", true}};
    nlohmann::ordered_json fields = nlohmann::ordered_json::array();
    for (std::size_t i = 0; i < q.columns.size(); ++i) {
        auto f = cli::describedb::field_json(q.columns[i]);
        f["source"] = q.sources[i].empty() ? nlohmann::ordered_json(nullptr) : nlohmann::ordered_json(q.sources[i]);
        fields.push_back(std::move(f));
    }
    doc["fields"] = std::move(fields);
    if (want_fit) doc["fit"] = fit_json(fitr);
    print_document(doc);
}

// EXPR and SQLSEL carry free text, so DESCRIBE's own words are read only from
// the end of the line: [FIT <c>x<r>] [AS JSON|TEXT].
void describe_free_text(xbase::DbArea& area, const std::string& kind, std::string text)
{
    bool as_json = false;
    std::string cut = text, last = desc_upper(pop_word(cut));
    if ((last == "JSON" || last == "TEXT") && desc_upper(pop_word(cut)) == "AS") {
        as_json = last == "JSON";
        text = cut;
    }
    int cols = 0, rows = 0;
    bool want_fit = false;
    cut = text;
    const std::string size = pop_word(cut);
    if (!cut.empty() && desc_upper(pop_word(cut)) == "FIT") {
        std::string why;
        if (!cli::fielddisp::parse_fit_size(size, cols, rows, why)) { refuse(why); return; }
        want_fit = true;
        text = cut;
    }
    text = trimmed(text);

    nlohmann::ordered_json doc;
    std::string err;
    if (kind == "EXPR") {
        if (want_fit) { refuse("FIT is for tables and queries; an expression is one value."); return; }
        if (!cli::describeq::describe_expr(&area, text, doc, err)) { refuse(err); return; }
        if (as_json) print_document(doc); else cli::describeq::print_expr_text(doc);
        return;
    }

    std::istringstream words(text);
    std::string first;
    words >> first;
    if (desc_upper(first) != "SELECT") {
        refuse("SQLSEL takes a SELECT: DESCRIBE SQLSEL SELECT <columns> FROM <table> ... [AS JSON].");
        return;
    }
    describe_select_text(text, "", as_json, want_fit, cols, rows);
}

} // namespace

// Shell entry point: DESCRIBE
void cmd_DESCRIBE(xbase::DbArea& area, std::istringstream& is)
{
    std::string rest;
    std::getline(is, rest);
    std::vector<std::string> tok = desc_tokens(rest);

    if (tok.size() == 1) {
        const std::string u = desc_upper(tok[0]);
        if (u == "USAGE" || u == "HELP" || u == "?") {
            print_describe_usage();
            return;
        }
    }

    // AIF-201 D4: EXPR and SQLSEL take the rest of the line as written. A bare
    // DESCRIBE EXPR, or one with only an output form, is still a table alias.
    if (tok.size() > 1 && !(tok.size() == 3 && desc_upper(tok[1]) == "AS")) {
        const std::string k = desc_upper(tok[0]);
        if (k == "EXPR" || k == "SQLSEL") {
            describe_free_text(area, k, trimmed(rest).substr(k.size()));
            return;
        }
    }

    // Trailing AS TABLE <path>.
    bool as_json = false;
    std::string table_out;
    if (tok.size() >= 3 && desc_upper(tok[tok.size() - 3]) == "AS" &&
        desc_upper(tok[tok.size() - 2]) == "TABLE") {
        table_out = tok.back();
        tok.resize(tok.size() - 3);
    } else if (tok.size() >= 2 && desc_upper(tok[tok.size() - 2]) == "AS"
               && desc_upper(tok.back()) == "TABLE") {
        refuse("AS TABLE needs an output path: DESCRIBE [<alias>] AS TABLE <out.dbf>.");
        return;
    }
    // Trailing AS <form>.
    if (table_out.empty() && tok.size() >= 2 && desc_upper(tok[tok.size() - 2]) == "AS") {
        const std::string form = desc_upper(tok.back());
        if (form == "JSON") {
            as_json = true;
        } else if (form == "TEXT") {
            as_json = false;
        } else {
            refuse("unknown output form '" + tok.back() + "'; use AS JSON, AS TEXT or AS TABLE <out.dbf>.");
            return;
        }
        tok.resize(tok.size() - 2);
    }

    // FIT <cols>x<rows> (D3a), anywhere before the AS clause.
    bool want_fit = false;
    int fit_cols = 0, fit_rows = 0;
    for (std::size_t i = 0; i < tok.size(); ++i) {
        if (desc_upper(tok[i]) != "FIT") continue;
        if (want_fit) {
            refuse("FIT given twice.");
            return;
        }
        if (i + 1 >= tok.size()) {
            refuse("FIT needs a screen size as <cols>x<rows>, for example FIT 80x25.");
            return;
        }
        std::string why;
        if (!cli::fielddisp::parse_fit_size(tok[i + 1], fit_cols, fit_rows, why)) {
            refuse(why);
            return;
        }
        want_fit = true;
        tok.erase(tok.begin() + static_cast<std::ptrdiff_t>(i), tok.begin() + static_cast<std::ptrdiff_t>(i + 2));
        --i;
    }
    if (want_fit && !table_out.empty()) {
        refuse("FIT is not written to a table; use FIT ... AS TEXT or AS JSON.");
        return;
    }

    // DQ-0091: DESCRIBE DATABASE <dir> describes a whole database, read-only.
    if (!tok.empty() && desc_upper(tok[0]) == "DATABASE") {
        if (tok.size() != 2) {
            refuse("DATABASE needs one folder: DESCRIBE DATABASE <dir> [AS JSON]."
                   " A folder name with spaces is not supported yet.");
            return;
        }
        if (want_fit) {
            refuse("FIT is for one table; DESCRIBE DATABASE lists every table.");
            return;
        }
        if (!table_out.empty()) {
            refuse("AS TABLE is for one table's fields; use DESCRIBE DATABASE <dir> AS JSON.");
            return;
        }
        nlohmann::ordered_json doc;
        std::string err;
        if (!cli::describedb::describe_database(tok[1], doc, err)) {
            refuse(err);
            return;
        }
        if (as_json) {
            std::istringstream lines(doc.dump(2));
            std::string line;
            while (std::getline(lines, line)) cli::cmdout::print_line(line);
        } else {
            cli::describedb::print_database_text(doc);
        }
        return;
    }

    // AIF-204: DESCRIBE AGENT <name> describes an agent object (agent_v1).
    if (tok.size() == 2 && desc_upper(tok[0]) == "AGENT") {
        if (want_fit) {
            refuse("FIT is for tables; an agent has no fields to lay out.");
            return;
        }
        if (!table_out.empty()) {
            refuse("AS TABLE is for tables; AGENT LIST AS TABLE writes the agent catalog.");
            return;
        }
        cli::agents::describe(tok[1], as_json);
        return;
    }

    // AIF-201 D4: DESCRIBE FUNCTION <name>. A table whose alias is FUNCTION is
    // still described by the bare DESCRIBE FUNCTION, as before.
    if (tok.size() == 2 && desc_upper(tok[0]) == "FUNCTION") {
        if (want_fit) {
            refuse("FIT is for tables; a function has no fields to lay out.");
            return;
        }
        if (!table_out.empty()) {
            refuse("AS TABLE is for one table's fields; use DESCRIBE FUNCTION <name> AS JSON.");
            return;
        }
        nlohmann::ordered_json doc;
        std::string err;
        if (!cli::describefn::describe_function(tok[1], doc, err)) {
            refuse(err);
            return;
        }
        if (as_json) {
            std::istringstream lines(doc.dump(2));
            std::string line;
            while (std::getline(lines, line)) cli::cmdout::print_line(line);
        } else {
            cli::describefn::print_function_text(doc);
        }
        return;
    }

    // DQ-0069: DESCRIBE COMMAND <name>. A name may have two words (SET ORDER). A
    // table whose alias is COMMAND is still described by the bare form.
    if (tok.size() > 1 && desc_upper(tok[0]) == "COMMAND") {
        if (want_fit) {
            refuse("FIT is for tables; a command has no fields to lay out.");
            return;
        }
        if (!table_out.empty()) {
            refuse("AS TABLE is for one table's fields; use DESCRIBE COMMAND <name> AS JSON.");
            return;
        }
        std::string name = tok[1];
        for (std::size_t i = 2; i < tok.size(); ++i) name += " " + tok[i];
        nlohmann::ordered_json doc;
        std::string err;
        if (!cli::describecmd::describe_command(name, doc, err)) {
            refuse(err);
            return;
        }
        if (as_json) print_document(doc);
        else         cli::describecmd::print_command_text(doc);
        return;
    }

    // DQ-0263: DESCRIBE VIEW <name>, and DESCRIBE <name> when no open table has
    // that alias (an open table wins, as it does in SQLSEL).
    const auto describe_view = [&](const cli::views::View& v) {
        if (!table_out.empty()) {
            refuse("AS TABLE is for one table's fields; use DESCRIBE VIEW <name> AS JSON.");
            return;
        }
        describe_select_text(v.text, v.name, as_json, want_fit, fit_cols, fit_rows);
    };
    if (tok.size() == 2 && desc_upper(tok[0]) == "VIEW") {
        const auto* v = cli::views::find(area.wsHandle(), tok[1]);
        if (!v) {
            refuse("no view named '" + tok[1] + "' in this workspace. VIEW LIST shows them.");
            return;
        }
        if (cli::find_open_area_in_workspace_ci(tok[1], area.wsHandle(), "DESCRIBE")) {
            refuse("an open table named '" + tok[1] + "' is read instead of the view; close it, or DESCRIBE " +
                   tok[1] + " for the table.");
            return;
        }
        describe_view(*v);
        return;
    }

    if (tok.size() > 1) {
        const std::string k = desc_upper(tok[0]);
        if (k == "VIEW") {
            refuse("VIEW needs one name: DESCRIBE VIEW <name> [FIT <cols>x<rows>] [AS JSON].");
            return;
        }
        if (k == "FUNCTION") {
            refuse("FUNCTION needs one name: DESCRIBE FUNCTION <name> [AS JSON].");
            return;
        }
        if (k == "ORDER" || k == "WORKSPACE") {
            refuse(k + " objects are not described yet (phase D4).");
            return;
        }
        refuse("expected at most one alias, got '" + rest + "'.");
        return;
    }

    const xbase::DbArea* target = &area;
    if (tok.size() == 1) {
        if (tok[0].find(':') != std::string::npos) {
            refuse("a workspace-qualified alias is not supported yet; SELECT the table and use DESCRIBE.");
            return;
        }
        const int slot = find_open_slot(tok[0]);
        if (slot < 0) {
            if (const auto* v = cli::views::find(area.wsHandle(), tok[0])) {
                describe_view(*v);
                return;
            }
            if (desc_upper(tok[0]) == "VIEW") {
                refuse("VIEW needs one name: DESCRIBE VIEW <name> [FIT <cols>x<rows>] [AS JSON].");
                return;
            }
            if (desc_upper(tok[0]) == "FUNCTION") {
                refuse("FUNCTION needs one name: DESCRIBE FUNCTION <name> [AS JSON].");
                return;
            }
            if (desc_upper(tok[0]) == "COMMAND") {
                refuse("COMMAND needs a name: DESCRIBE COMMAND <name> [AS JSON].");
                return;
            }
            if (desc_upper(tok[0]) == "EXPR") {
                refuse("EXPR needs an expression: DESCRIBE EXPR <expression> [AS JSON].");
                return;
            }
            if (desc_upper(tok[0]) == "SQLSEL") {
                refuse("SQLSEL takes a SELECT: DESCRIBE SQLSEL SELECT <columns> FROM <table> ... [AS JSON].");
                return;
            }
            refuse("no open table with alias '" + tok[0] + "'.");
            return;
        }
        target = workareas::db_const(static_cast<std::size_t>(slot));
    }

    bool open = false;
    try { open = target && target->isOpen(); } catch (...) { open = false; }
    if (!open) {
        refuse("no table is open in the current area.");
        return;
    }

    auto fs = cli::fielddisp::describe_fields(*target);
    std::string stored_source;
    dottalk::display::overlay_all(*target, fs, stored_source);

    if (!table_out.empty()) {
        std::filesystem::path p(table_out);
        if (p.extension().empty()) p += ".dbf";
#if DESCRIBE_HAVE_PATHS
        if (!p.is_absolute()) p = dottalk::paths::get_slot(dottalk::paths::Slot::TMP) / p;
#endif
        std::string err;
        if (!dottalk::display::write_description_table(p.string(), fs, err)) {
            cli::cmdout::print_line(err.rfind("DESCRIBE:", 0) == 0 ? err : "DESCRIBE: " + err);
            return;
        }
        cli::cmdout::print_line("DESCRIBE " + desc_upper(target->name()) + ": " +
                                std::to_string(fs.size()) + " field row(s) written to " +
                                p.filename().string());
        return;
    }
    cli::fielddisp::FitResult fitr;
    if (want_fit) fitr = cli::fielddisp::fit(fs, fit_cols, fit_rows);
    if (as_json) print_json(*target, fs, stored_source, want_fit ? &fitr : nullptr);
    else         print_text(*target, fs, stored_source, want_fit ? &fitr : nullptr);
}
