// @dottalk.file v1
// subsystem: cli
// layer: command
// owns: AGENT, the agent-object command
// project: project.x64base.runtime
// lane: agent_objects
// owner: member.derald
// status: experimental

// src/cli/cmd_agent.cpp
// @dottalk.usage v1
// owner: DOT|AGENT
// command: AGENT
// category: diagnostics
// status: experimental
// noargs: usage
// effect: report
// mutates: none
// usage-access: AGENT USAGE
// summary:
//   Call an agent object by name: a named, catalogued job that acts with your
//   own permissions and reports what it did. AGENT LIST shows them; DESCRIBE
//   AGENT <name> describes one.
//
// usage:
//   AGENT LIST
//   AGENT LIST AS TABLE
//   AGENT DESCRIBE <name> [AS JSON]
//   AGENT MERMAID <alias> | ALL [TEXT] [TO <file.mmd>]
//   AGENT MERMAID <alias> BY <field> [PIE|BAR|LINE] [COUNT|SUM|AVG|MIN|MAX <field>] [TOP <n>] [TEXT] [TO <file.mmd>]
//   AGENT MERMAID
//   AGENT CLEANUP TEMP [DAYS <n>] [APPLY]
//   AGENT CLEANUP UNDO <run>|LAST [APPLY]
//   AGENT CLEANUP TRASH
//   AGENT CLEANUP EMPTY [DAYS <n>] [APPLY]
//   AGENT CLEANUP
//   AGENT <name> <args> [APPLY]
//   AGENT USAGE
//
// notes:
//   AIF-204, phases A1-A3 (owner rulings A-a..A-j, 2026-12-15 PT). Two classes:
//   IN-LINE (arguments given; never stops to ask; scripts can run it) and
//   INTERACTIVE (no arguments; asks at the console, then shows the in-line
//   command it ran; refused in a script, where nobody can answer). Two effects: PRODUCE
//   (reads, makes an output) and CHANGE (alters files; needs APPLY in-line or
//   a y/N answer, and is reversible; first one in phase A3).
//   Every call, refusals included, appends one row to TMP/agents/SYSAGENTRUN.
//   AGENT LIST AS TABLE rebuilds TMP/agents/SYSAGENT from the registry.
//   An agent has no member row of its own: it acts as the member at the
//   keyboard (docs/ai-friendly/AGENCY_MODEL_V1.md, "capability is not
//   agency").
//   MERMAID draws an erDiagram of open tables (fields, PK, FK, relations), or
//   with BY a pie, bar or line chart of one table's data: it prints the SQLSEL
//   GROUP BY it ran and every row, then the chart. It writes .mmd text under
//   TMP/agents, and .svg + .png when mermaid-cli (mmdc, or DOTTALK_MERMAID_CLI)
//   is present and the session allows outside programs
//   (DOTTALK_ALLOW_HOST_COMMANDS=1); TEXT skips that. Facts only; no model is asked.
//   CLEANUP (a CHANGE agent, phase A3) lists the files in the TMP slot older
//   than DAYS (default 14) and, with APPLY, moves them to TMP/.trash/<run>/
//   with a MANIFEST.tsv (path, size, sha256). It never moves tables, their
//   sidecars, indexes, LMDB folders or database files, lock files, files of a
//   table open now, or wscat_run_* folders (the regression runner sweeps
//   those), and never follows a link. UNDO <run> APPLY puts a run back and
//   checks every file against the manifest. EMPTY [DAYS <n>] APPLY deletes
//   trash runs older than n days (default 30); it is the only path that
//   deletes. With no arguments at a console it shows the dry run and asks y/N.
//
// risk:
//   mutates_table_data: no
//   moves_files: AGENT CLEANUP ... APPLY (TMP slot only, reversible with UNDO)
//   deletes_files: AGENT CLEANUP EMPTY ... APPLY (old trash runs only)
//
// related:
//   DESCRIBE
//   TALK
//   REL
//

#include "cli/agents.hpp"
#include "cli/command_output.hpp"
#include "xbase.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <filesystem>
#include <sstream>
#include <string>
#include <vector>

namespace {

std::string up(std::string s)
{
    for (char& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return s;
}

void usage()
{
    using cli::cmdout::print_line;
    print_line("Usage:");
    print_line("  AGENT LIST                          the agents, their class, effect and status");
    print_line("  AGENT LIST AS TABLE                 rebuild TMP/agents/SYSAGENT from the registry");
    print_line("  AGENT DESCRIBE <name> [AS JSON]     one agent's contract (same as DESCRIBE AGENT <name>)");
    print_line("  AGENT MERMAID <alias> | ALL [TEXT] [TO <file.mmd>]");
    print_line("                                      Mermaid ER diagram of open tables, printed and");
    print_line("                                      written under TMP/agents");
    print_line("  AGENT MERMAID <alias> BY <field> [PIE|BAR|LINE] [COUNT|SUM|AVG|MIN|MAX <field>]");
    print_line("                [TOP <n>] [TEXT] [TO <file.mmd>]");
    print_line("                                      chart of one table's data; shows the SQLSEL it ran");
    print_line("  AGENT MERMAID                       asks what to draw (console only)");
    print_line("  AGENT CLEANUP TEMP [DAYS <n>] [APPLY]");
    print_line("                                      list TMP files older than n days (14); APPLY moves");
    print_line("                                      them to TMP/.trash/<run>; never tables or their files");
    print_line("  AGENT CLEANUP UNDO <run> | LAST [APPLY]");
    print_line("                                      put a trash run back, each file checked by sha256");
    print_line("  AGENT CLEANUP TRASH                 list the trash runs");
    print_line("  AGENT CLEANUP EMPTY [DAYS <n>] [APPLY]");
    print_line("                                      delete trash runs older than n days (30) for good");
    print_line("  AGENT CLEANUP                       shows the dry run and asks y/N (console only)");
    print_line("  AGENT <name> <args> [APPLY]         run an agent in-line; APPLY only for agents that change things");
    print_line("  AGENT USAGE                         this text");
    print_line("Notes:");
    print_line("  - An agent acts with your permissions; it has no identity of its own.");
    print_line("  - In-line: arguments given, never asks. Interactive (no arguments): asks, then");
    print_line("    shows the in-line command it ran. A script cannot answer, so it is refused there.");
    print_line("  - SVG and PNG need mermaid-cli and DOTTALK_ALLOW_HOST_COMMANDS=1; TEXT skips them.");
    print_line("  - Every call is logged in TMP/agents/SYSAGENTRUN, refusals included.");
}

void list()
{
    using cli::cmdout::print_line;
    print_line("AGENT LIST  (" + std::string(cli::agents::kContract) + ")");
    print_line("  AGENT     CLASSES             EFFECT   ENGINE     STATUS    PHASE");
    char buf[256];
    for (const auto& a : cli::agents::all()) {
        std::string phase = a.phase;
        const auto cut = phase.find(' ');
        if (cut != std::string::npos) phase = phase.substr(0, cut);
        std::snprintf(buf, sizeof buf, "  %-9s %-19s %-8s %-10s %-9s %s",
                      a.id.c_str(), cli::agents::classes_text(a).c_str(),
                      cli::agents::effect_name(a.effect), cli::agents::engine_name(a.engine),
                      a.status.c_str(), phase.c_str());
        print_line(buf);
    }
    print_line("  " + std::to_string(cli::agents::all().size()) +
               " agent(s). DESCRIBE AGENT <name> for one agent's contract.");
}

} // namespace

// Shell entry point: AGENT
void cmd_AGENT(xbase::DbArea& area, std::istringstream& is)
{
    std::string rest;
    std::getline(is, rest);
    std::vector<std::string> tok;
    {
        std::istringstream in(rest);
        std::string t;
        while (in >> t) tok.push_back(t);
    }

    if (tok.empty()) { usage(); return; }
    const std::string verb = up(tok[0]);
    if (verb == "USAGE" || verb == "HELP" || verb == "?") { usage(); return; }

    if (verb == "LIST") {
        if (tok.size() == 3 && up(tok[1]) == "AS" && up(tok[2]) == "TABLE") {
            std::filesystem::path out;
            std::string err;
            if (!cli::agents::write_catalog_table(out, err)) {
                cli::cmdout::print_line(err.rfind("AGENT:", 0) == 0 ? err : "AGENT: " + err);
                return;
            }
            cli::cmdout::print_line("AGENT LIST: " + std::to_string(cli::agents::all().size()) +
                                    " agent row(s) written to " + out.filename().string());
            return;
        }
        if (tok.size() != 1) {
            cli::cmdout::print_line("AGENT: LIST takes no arguments, or AS TABLE.");
            return;
        }
        list();
        return;
    }

    if (verb == "DESCRIBE") {
        bool as_json = false;
        if (tok.size() == 4 && up(tok[2]) == "AS" && up(tok[3]) == "JSON") { as_json = true; tok.resize(2); }
        if (tok.size() != 2) {
            cli::cmdout::print_line("AGENT: DESCRIBE needs one agent name: AGENT DESCRIBE <name> [AS JSON].");
            return;
        }
        cli::agents::describe(tok[1], as_json);
        return;
    }

    cli::agents::Args args;
    for (std::size_t i = 1; i < tok.size(); ++i) {
        if (up(tok[i]) == "APPLY") { args.apply = true; continue; }
        args.tokens.push_back(tok[i]);
    }
    {
        std::string raw;
        for (std::size_t i = 1; i < tok.size(); ++i) raw += (i > 1 ? " " : "") + tok[i];
        args.raw = raw;
    }
    // No arguments after the name is the interactive class (phase A2).
    const char* cls = tok.size() == 1 ? "INTERACTIVE" : "INLINE";
    cli::agents::run(tok[0], cls, area, args);
}
