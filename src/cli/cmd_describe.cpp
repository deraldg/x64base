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
//   DESCRIBE USAGE
//
// notes:
//   Phase D1 of the self-describing-objects contract (owner rulings D-a..D-l,
//   2026-12-14). With no alias it describes the current area.
//   FACTS come from the table and are never overridden. HINTS (width, align,
//   caption) may be replaced by later layers; each carries a provenance string:
//   derived:<rule> or default:<rule> in D1, because nothing is stored yet.
//   Widths are character cells, never pixels; a renderer maps them with its
//   own font.
//   The width DESCRIBE reports is the value width LIST uses, from the same
//   function (cli::fielddisp), so the two cannot disagree.
//   AS JSON prints the describe_v1 document, keys in contract order.
//   Not in D1, refused by name: AS TABLE, FIT, and the non-table kinds
//   (FUNCTION, EXPR, ORDER, WORKSPACE, SQLSEL). Stored captions, formats and
//   domains arrive in D2.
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

#include "cli/command_output.hpp"
#include "cli/field_display.hpp"
#include "workareas.hpp"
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
    cli::cmdout::print_line("  DESCRIBE USAGE               this text");
    cli::cmdout::print_line("Notes:");
    cli::cmdout::print_line("  - Facts (type, length, decimals, null, key) are the table's own and are never overridden.");
    cli::cmdout::print_line("  - Hints (width, align, caption) say where they came from: derived or default until stored");
    cli::cmdout::print_line("    display properties arrive (phase D2). Widths are character cells, never pixels.");
    cli::cmdout::print_line("  - Not yet: AS TABLE, FIT, and FUNCTION / EXPR / ORDER / WORKSPACE / SQLSEL objects.");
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

void print_text(const xbase::DbArea& a, const std::vector<cli::fielddisp::FieldDescription>& fs)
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
        cli::cmdout::print_line(line);
    }

    // Provenance, grouped so the report stays readable: one line per rule.
    std::vector<std::string> rules;
    for (const auto& d : fs) {
        for (const std::string* r : {&d.display_width_prov, &d.align_prov, &d.caption_prov}) {
            if (std::find(rules.begin(), rules.end(), *r) == rules.end()) rules.push_back(*r);
        }
    }
    std::string prov = "  hints from:";
    for (const auto& r : rules) prov += " " + r;
    cli::cmdout::print_line(prov);
    cli::cmdout::print_line("  stored display properties: none (phase D2)");
}

void print_json(const xbase::DbArea& a, const std::vector<cli::fielddisp::FieldDescription>& fs)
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

    // Trailing AS <form>.
    bool as_json = false;
    if (tok.size() >= 2 && desc_upper(tok[tok.size() - 2]) == "AS") {
        const std::string form = desc_upper(tok.back());
        if (form == "JSON") {
            as_json = true;
        } else if (form == "TEXT") {
            as_json = false;
        } else if (form == "TABLE") {
            refuse("AS TABLE is not available yet (phase D2 of the describe contract).");
            return;
        } else {
            refuse("unknown output form '" + tok.back() + "'; use AS JSON or AS TEXT.");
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

    if (tok.size() > 1) {
        const std::string k = desc_upper(tok[0]);
        if (k == "FUNCTION" || k == "EXPR" || k == "ORDER" || k == "WORKSPACE" || k == "SQLSEL") {
            refuse(k + " objects are not described yet (phase D4); D1 describes open tables.");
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

    const auto fs = cli::fielddisp::describe_fields(*target);
    if (as_json) print_json(*target, fs);
    else         print_text(*target, fs);
}
