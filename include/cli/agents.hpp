// @dottalk.file v1
// subsystem: cli
// layer: header
// owns: cli::agents, the agent-object registry and its run log
// project: project.x64base.runtime
// lane: agent_objects
// owner: member.derald
// status: experimental

// include/cli/agents.hpp
//
// AIF-204 agent objects, phase A1 (owner rulings A-a..A-j, 2026-12-15 PT;
// docs/maintenance/lanes/agent_objects/AGENT_OBJECTS_SCOPING_V1.md).
//
// An agent object is a named, catalogued job that acts with the CALLER's
// agency (it has no member row, token or permission of its own). Every
// surface -- the AGENT command, later the AGENT() function, TALK, the GUI menu
// and the pass runner -- goes through run(), so every call is checked the same
// way and logged once, in TMP/agents/SYSAGENTRUN.
//
// Built-in agents are registered here in C++ (the code is the truth, as for
// commands) and mirrored on demand into the derived x64 table
// TMP/agents/SYSAGENT, so they can be listed, queried with SQLSEL and
// described.

#pragma once

#include <filesystem>
#include <functional>
#include <string>
#include <vector>

namespace xbase { class DbArea; }

namespace cli::agents {

inline constexpr const char* kContract = "agent_v1";

// What the agent does to the world. Decides the safety rules (ruling A-d):
// PRODUCE reads and makes an output; CHANGE alters files or tables and needs
// APPLY in-line or a y/N answer interactively, and must be reversible.
enum class Effect { Produce, Change };

// What does the work (ruling A-c). LOCAL_AI is the house Ollama server, reached
// through TALK's client, never BBS CHAT. HOSTED_AI is reserved and off.
enum class Engine { Code, LocalAi, HostedAi };

struct Args {
    std::vector<std::string> tokens;   // as typed, after the agent name
    std::string raw;                   // the same, one string, for the run log
    bool apply = false;                // APPLY was given (CHANGE agents only)
};

struct Result {
    std::string verdict = "OK";        // OK, REFUSED, FAILED, DRYRUN
    long items = 0;                    // what the agent counted (tables, files...)
    std::string output;                // path of what it produced, if any
    std::string message;               // one plain sentence
};

using RunFn = std::function<Result(xbase::DbArea& current, const Args&)>;

// INTERACTIVE class (phase A2): ask the caller what to do, through cli::ask
// (the one console prompt helper), and fill `out` with the SAME arguments the
// in-line class takes, so an interactive run is an in-line run with its
// arguments asked for. Returns false with `why` set when there is nobody to
// ask (a script, prompts suppressed) or the caller cancels; run() then refuses
// by name and logs the refusal.
using InteractFn = std::function<bool(xbase::DbArea& current, Args& out, std::string& why)>;

struct Agent {
    std::string id;            // the name you call, upper case
    bool inline_ok = true;     // IN-LINE class built
    bool interactive_ok = false; // INTERACTIVE class built
    Effect effect = Effect::Produce;
    Engine engine = Engine::Code;
    std::string perm;          // permission rule, in words, for DESCRIBE AGENT
    std::string inputs;        // argument shape
    std::string output;        // file, value, table, report
    std::string scope;         // CHANGE agents: the only roots they may touch
    std::string status;        // active, proposed; only active agents run
    std::string phase;         // the phase that builds or built it
    std::string summary;       // one sentence
    RunFn run;                 // empty for proposed agents
    InteractFn interact;       // empty when interactive_ok is false
};

const char* effect_name(Effect e);
const char* engine_name(Engine e);
std::string classes_text(const Agent& a);   // "INLINE", "INLINE,INTERACTIVE"

const std::vector<Agent>& all();
const Agent* find(const std::string& id);   // case-insensitive; nullptr when none

// TMP/agents: where agents write by default and where the two tables live.
std::filesystem::path home();

// Run an agent by name in the given class ("INLINE" or "INTERACTIVE"). Refuses
// an unknown, proposed or not-yet-built-class agent by name, runs it otherwise,
// and appends one SYSAGENTRUN row either way.
Result run(const std::string& id, const char* cls, xbase::DbArea& current, const Args& args);

// The same for a program: in the current work area, nothing is printed, and `text`
// holds the arguments as typed after the agent name. Refused inside an agent.
Result run_quiet(const std::string& id, const char* cls, const std::string& text);

// Rebuild TMP/agents/SYSAGENT from the registry. Returns false with `err` set
// when the table cannot be written.
bool write_catalog_table(std::filesystem::path& out, std::string& err);

// DESCRIBE AGENT <name> / AGENT DESCRIBE <name>. Prints the report (TEXT) or the
// agent_v1 JSON document. Returns false (and prints the refusal) when no agent
// has that name.
bool describe(const std::string& id, bool as_json);

// ---- Mermaid drawing (shared by agents that write .mmd text) ---------------
// Ruling A-h: the .mmd text is always written; SVG (and PNG for the GUI) only
// when mermaid-cli can be found AND the caller's session allows outside
// programs (cli::security external process policy). Never fails a run.
struct Render {
    std::string svg;    // path, empty when not drawn
    std::string png;    // path, empty when not drawn
    std::string note;   // one plain sentence: drawn, or why text only
};
// DOTTALK_MERMAID_CLI when set (used as the start of the command line), else
// the first mmdc on PATH, quoted; "" when there is none.
std::string mermaid_cli_command();
Render render_mermaid(const std::filesystem::path& mmd);

// The agents themselves.
Result run_mermaid(xbase::DbArea& current, const Args& args);        // agent_mermaid.cpp
Result run_mermaid_chart(xbase::DbArea& current, const Args& args);  // agent_mermaid_chart.cpp
bool interact_mermaid(xbase::DbArea& current, Args& out, std::string& why);
Result run_charts(xbase::DbArea& current, const Args& args);         // agent_charts.cpp (A5)
bool interact_charts(xbase::DbArea& current, Args& out, std::string& why);
Result run_cleanup(xbase::DbArea& current, const Args& args);        // agent_cleanup.cpp
bool interact_cleanup(xbase::DbArea& current, Args& out, std::string& why);

} // namespace cli::agents
