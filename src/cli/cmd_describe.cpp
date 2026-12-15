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
//   DESCRIBE AGENT <name> [AS JSON]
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
//   Not yet, refused by name: FIT (D3) and the non-table kinds (FUNCTION,
//   EXPR, ORDER, WORKSPACE, SQLSEL; D4).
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

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <filesystem>
#include <sstream>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "cli/agents.hpp"
#include "cli/command_output.hpp"
#include "cli/display_catalog.hpp"
#include "cli/field_display.hpp"
#include "workareas.hpp"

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
    cli::cmdout::print_line("  DESCRIBE [<alias>] AS TABLE <out.dbf>   one row per field, as an X64 table");
    cli::cmdout::print_line("                               (a relative path lands under TMP; never overwrites)");
    cli::cmdout::print_line("  DESCRIBE AGENT <name> [AS JSON]   an agent object's contract (AIF-204)");
    cli::cmdout::print_line("  DESCRIBE USAGE               this text");
    cli::cmdout::print_line("Notes:");
    cli::cmdout::print_line("  - Facts (type, length, decimals, null, key) are the table's own and are never overridden.");
    cli::cmdout::print_line("  - Hints (width, align, caption, format, hidden, help) say where they came from:");
    cli::cmdout::print_line("    derived, default, domain:<NAME> or stored. Widths are character cells, never pixels.");
    cli::cmdout::print_line("  - Stored hints live in the table's database (schemas/SYSDISPFLD, SYSDISPDOM) and are");
    cli::cmdout::print_line("    written from the DDL schema file: DDL CREATE DBF ... FROM, or DDL DISPLAY FROM ... TO.");
    cli::cmdout::print_line("  - Not yet: FIT, and FUNCTION / EXPR / ORDER / WORKSPACE / SQLSEL objects.");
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

void print_text(const xbase::DbArea& a, const std::vector<cli::fielddisp::FieldDescription>& fs,
                const std::string& stored_source)
{
    cli::cmdout::print_line(std::string("DESCRIBE ") + desc_upper(a.name()) + "  (" +
                            cli::fielddisp::kContract + ")");
    cli::cmdout::print_line("  kind: table  file: " + file_base(a) +
                            "  records: " + std::to_string(a.recCount()) +
                            "  fields: " + std::to_string(fs.size()));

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
                      d.primary ? "PRIMARY" : "-",
                      d.display_width, d.align.c_str());
        line += buf;
        line += d.caption;
        // Stored or domain hints that have no column of their own.
        std::string extra;
        if (!d.domain.empty()) extra += " domain=" + d.domain;
        if (!d.format.empty()) extra += " format=" + d.format;
        if (d.hidden)          extra += " hidden";
        if (!d.help.empty())   extra += " help";
        if (!extra.empty()) line += "  [" + extra.substr(1) + "]";
        cli::cmdout::print_line(line);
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
    cli::cmdout::print_line("  stored display properties: " + stored_source);
}

void print_json(const xbase::DbArea& a, const std::vector<cli::fielddisp::FieldDescription>& fs,
                const std::string& stored_source)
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
    for (const auto& d : fs) {
        ordered_json f;
        f["ordinal"]  = d.ordinal;
        f["name"]     = d.name;
        f["type"]     = type_text(d.type);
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
        fields.push_back(std::move(f));
    }
    doc["fields"] = std::move(fields);

    std::istringstream lines(doc.dump(2));
    std::string line;
    while (std::getline(lines, line)) cli::cmdout::print_line(line);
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

    for (const auto& t : tok) {
        if (desc_upper(t) == "FIT") {
            refuse("FIT is not available yet (phase D3 of the describe contract).");
            return;
        }
    }

    // AIF-204: DESCRIBE AGENT <name> describes an agent object (agent_v1).
    if (tok.size() == 2 && desc_upper(tok[0]) == "AGENT") {
        if (!table_out.empty()) {
            refuse("AS TABLE is for tables; AGENT LIST AS TABLE writes the agent catalog.");
            return;
        }
        cli::agents::describe(tok[1], as_json);
        return;
    }

    if (tok.size() > 1) {
        const std::string k = desc_upper(tok[0]);
        if (k == "FUNCTION" || k == "EXPR" || k == "ORDER" || k == "WORKSPACE" || k == "SQLSEL") {
            refuse(k + " objects are not described yet (phase D4); DESCRIBE describes open tables for now.");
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
    if (as_json) print_json(*target, fs, stored_source);
    else         print_text(*target, fs, stored_source);
}
