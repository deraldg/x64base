// @dottalk.file v1
// subsystem: cli
// layer: service
// owns: cli::agents registry, SYSAGENT mirror, SYSAGENTRUN run log
// project: project.x64base.runtime
// lane: agent_objects
// owner: member.derald
// status: experimental

// src/cli/agents.cpp
//
// AIF-204 agent objects, phase A1. See include/cli/agents.hpp and
// docs/maintenance/lanes/agent_objects/AGENT_OBJECTS_SCOPING_V1.md.
//
// The run log is append-only and lives under TMP (gitignored), like the pass
// runner's SYSPASSRUN: a run must never dirty a tracked file. SYSAGENT is
// derived from the registry and rebuilt whole, written beside a temporary name
// and swapped in, so a reader never sees half a table.

#include "cli/agents.hpp"

#include "cli/append_fence.hpp"
#include "cli/command_output.hpp"
#include "cli/expr/fn_custom.hpp"
#include "cli/output_router.hpp"
#include "workareas.hpp"
#include "common/path_state.hpp"
#include "identity/identity_admin.hpp"
#include "xbase.hpp"
#include "xbase/dbf_create.hpp"
#include "xbase/field_name_policy.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <ctime>
#include <iostream>
#include <sstream>
#include <streambuf>

namespace fs = std::filesystem;

namespace cli::agents {

namespace {

std::string up(std::string s)
{
    for (char& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return s;
}

std::string utc_now()
{
    std::time_t t = std::time(nullptr);
    std::tm tmv{};
#if defined(_WIN32)
    gmtime_s(&tmv, &t);
#else
    gmtime_r(&t, &tmv);
#endif
    char buf[24] = {0};
    std::strftime(buf, sizeof(buf), "%Y-%m-%dT%H:%M:%SZ", &tmv);
    return buf;
}

std::string clip(const std::string& s, std::size_t n)
{
    return s.size() <= n ? s : s.substr(0, n);
}

std::vector<Agent> build_registry()
{
    std::vector<Agent> v;

    Agent m;
    m.id = "MERMAID";
    m.inline_ok = true;
    m.interactive_ok = true;
    m.effect = Effect::Produce;
    m.engine = Engine::Code;
    m.perm = "none of its own: reads only tables the caller has open, writes only under TMP/agents; "
             "runs mermaid-cli only where the session allows outside programs";
    m.inputs = "<alias> | ALL  [TEXT] [TO <file.mmd>]  |  <alias> BY <field> [PIE|BAR|LINE] "
               "[COUNT|SUM|AVG|MIN|MAX <field>] [TOP <n>] [TEXT] [TO <file.mmd>]";
    m.output = "file (.mmd Mermaid text, also printed); .svg and .png when mermaid-cli is present";
    m.scope = "TMP/agents (write)";
    m.status = "active";
    m.phase = "A2 -- A1 ER diagram; A2 charts from data, interactive mode, SVG/PNG";
    m.summary = "Draws a Mermaid ER diagram of open tables, or a pie, bar or line chart of one table's data from a SQLSEL GROUP BY it shows.";
    m.run = run_mermaid;
    m.interact = interact_mermaid;
    v.push_back(m);

    Agent c;
    c.id = "CLEANUP";
    c.inline_ok = true;
    c.interactive_ok = true;
    c.effect = Effect::Change;
    c.engine = Engine::Code;
    c.perm = "none of its own: acts as the caller and touches only the TMP slot; moves need APPLY "
             "(or Yes at the console); only EMPTY ... APPLY deletes, and only old trash runs";
    c.inputs = "TEMP [DAYS <n>] [APPLY]  |  UNDO <run>|LAST [APPLY]  |  TRASH  |  EMPTY [DAYS <n>] [APPLY]";
    c.output = "report; with APPLY, files moved to TMP/.trash/<run>/ with MANIFEST.tsv (path, size, sha256)";
    c.scope = "TMP slot only; never tables, sidecars, indexes, LMDB or databases; never through links";
    c.status = "active";
    c.phase = "A3 -- dry run, APPLY to trash, UNDO, EMPTY, interactive y/N";
    c.summary = "Moves temp files older than 14 days to a dated trash folder, dry run unless APPLY, and puts them back with UNDO.";
    c.run = run_cleanup;
    c.interact = interact_cleanup;
    v.push_back(c);

    Agent h;
    h.id = "CHARTS";
    h.inline_ok = true;
    h.interactive_ok = true;
    h.effect = Effect::Produce;
    h.engine = Engine::LocalAi;
    h.perm = "none of its own: reads only a table the caller has open, writes only under TMP/agents; "
             "asks the house model server on 127.0.0.1 only, never a hosted AI; NOAI asks nothing";
    h.inputs = "<alias> [NOAI] [ASK]";
    h.output = "report, and TMP/agents/<alias>_charts.dts (the suggested AGENT MERMAID lines, runnable)";
    h.scope = "TMP/agents (write)";
    h.status = "active";
    h.phase = "A5 -- rules first, the house AI picks when it answers, ASK offers to draw each";
    h.summary = "Suggests which charts of a table are worth drawing: rules from the data first, then the house AI's picks when the server answers.";
    h.run = run_charts;
    h.interact = interact_charts;
    v.push_back(h);

    return v;
}

// ---- tables -----------------------------------------------------------------

using xbase::dbf_create::FieldSpec;

void add_c(std::vector<FieldSpec>& f, const char* n, std::uint32_t len)
{
    FieldSpec s; s.name = n; s.type = 'C'; s.len = len; s.dec = 0; f.push_back(s);
}

void add_n(std::vector<FieldSpec>& f, const char* n, std::uint32_t len)
{
    FieldSpec s; s.name = n; s.type = 'N'; s.len = len; s.dec = 0; f.push_back(s);
}

bool create_x64(const fs::path& path, const char* table, std::vector<FieldSpec> f, std::string& err)
{
    std::vector<std::string> names;
    for (const auto& s : f) names.push_back(s.name);
    const auto plans = xbase::field_name_policy::plan_x64_unique_fallback(names);
    for (std::size_t k = 0; k < f.size() && k < plans.size(); ++k) f[k].descriptor_name = plans[k].descriptor_name;
    return xbase::dbf_create::create_dbf(path.string(), table, f, xbase::dbf_create::Flavor::X64, err);
}

int idx1(const xbase::DbArea& a, const char* name)
{
    const auto& f = a.fields();
    for (std::size_t i = 0; i < f.size(); ++i)
        if (up(f[i].name) == name) return static_cast<int>(i) + 1;
    return 0;
}

bool put(xbase::DbArea& a, const char* name, const std::string& v, std::string& err)
{
    const int i = idx1(a, name);
    if (!i) { err = std::string("AGENT: table column missing: ") + name; return false; }
    if (!a.set(i, v)) { err = std::string("AGENT: cannot set ") + name; return false; }
    return true;
}

std::vector<FieldSpec> run_columns()
{
    std::vector<FieldSpec> f;
    add_c(f, "RUN_ID", 40);
    add_c(f, "STARTED", 20);
    add_c(f, "MEMBER", 48);
    add_c(f, "AGENT", 24);
    add_c(f, "CLASS", 12);
    add_c(f, "ARGS", 160);
    add_c(f, "APPLY", 1);
    add_c(f, "VERDICT", 8);
    add_n(f, "ITEMS", 10);
    add_n(f, "MS", 10);
    add_c(f, "OUTPUT", 160);
    add_c(f, "MESSAGE", 200);
    return f;
}

void log_run(const std::string& agent, const char* cls, const Args& args,
             const Result& r, long long ms, const std::string& started)
{
    std::error_code ec;
    const fs::path dir = home();
    fs::create_directories(dir, ec);
    const fs::path p = dir / "SYSAGENTRUN.dbf";
    std::string err;
    if (!fs::exists(p, ec) && !create_x64(p, "SYSAGENTRUN", run_columns(), err)) {
        cli::cmdout::print_line("AGENT: run not logged: " + (err.empty() ? std::string("cannot create SYSAGENTRUN") : err));
        return;
    }
    xbase::DbArea a;
    try { a.open(p.string()); } catch (...) {}
    if (!a.isOpen()) {
        cli::cmdout::print_line("AGENT: run not logged: cannot open SYSAGENTRUN");
        return;
    }
    std::string member;
    try { member = dottalk::identity::acting_member_key(); } catch (...) {}
    std::string stamp = started;
    stamp.erase(std::remove_if(stamp.begin(), stamp.end(),
                               [](char c) { return c == '-' || c == ':'; }), stamp.end());
    bool ok = false;
    {
        cli::fence::TableFence fence(a);
        if (fence.ready) {
            ok = cli::fence::append_fenced(a, &err) != 0
              && put(a, "RUN_ID", clip("AGENT." + agent + "-" + stamp, 40), err)
              && put(a, "STARTED", started, err)
              && put(a, "MEMBER", clip(member, 48), err)
              && put(a, "AGENT", clip(agent, 24), err)
              && put(a, "CLASS", cls, err)
              && put(a, "ARGS", clip(args.raw, 160), err)
              && put(a, "APPLY", args.apply ? "T" : "F", err)
              && put(a, "VERDICT", r.verdict, err)
              && put(a, "ITEMS", std::to_string(r.items), err)
              && put(a, "MS", std::to_string(ms), err)
              && put(a, "OUTPUT", clip(r.output, 160), err)
              && put(a, "MESSAGE", clip(r.message, 200), err)
              && a.writeCurrent();
        } else {
            err = fence.error;
        }
    }
    a.close();
    if (!ok) cli::cmdout::print_line("AGENT: run not logged: " + (err.empty() ? std::string("SYSAGENTRUN is busy") : err));
}

} // namespace

const char* effect_name(Effect e)
{
    return e == Effect::Produce ? "PRODUCE" : "CHANGE";
}

const char* engine_name(Engine e)
{
    switch (e) {
        case Engine::Code:     return "CODE";
        case Engine::LocalAi:  return "LOCAL_AI";
        case Engine::HostedAi: return "HOSTED_AI";
    }
    return "CODE";
}

std::string classes_text(const Agent& a)
{
    std::string s;
    if (a.inline_ok) s = "INLINE";
    if (a.interactive_ok) s += s.empty() ? "INTERACTIVE" : ",INTERACTIVE";
    return s.empty() ? std::string("-") : s;
}

const std::vector<Agent>& all()
{
    static const std::vector<Agent> reg = build_registry();
    return reg;
}

const Agent* find(const std::string& id)
{
    const std::string want = up(id);
    for (const auto& a : all())
        if (a.id == want) return &a;
    return nullptr;
}

fs::path home()
{
    return dottalk::paths::get_slot(dottalk::paths::Slot::TMP) / "agents";
}

Result run(const std::string& id, const char* cls, xbase::DbArea& current, const Args& args)
{
    const std::string started = utc_now();
    const auto t0 = std::chrono::steady_clock::now();
    Result r;
    const Agent* a = find(id);
    const std::string name = a ? a->id : up(id);
    const std::string want = up(cls ? cls : "INLINE");
    Args log_args = args;

    if (!a) {
        r.verdict = "REFUSED";
        r.message = "no agent named '" + id + "'; AGENT LIST shows them.";
    } else if (a->status != "active" || !a->run) {
        r.verdict = "REFUSED";
        r.message = a->id + " is " + a->status + ", not built yet (phase " + a->phase + ").";
    } else if (want == "TALK" && (a->effect == Effect::Change || args.apply || !a->inline_ok)) {
        // Owner card 2026-12-23 PT: TALK runs read-only agents only.
        r.verdict = "REFUSED";
        r.message = a->id + " is not an agent TALK may run; TALK runs only agents that read.";
    } else if (want == "FUNCTION" && a->effect == Effect::Change) {
        // Ruling A-f: the function form is PRODUCE only. An expression can be
        // evaluated once per record, and nothing there can answer y/N.
        r.verdict = "REFUSED";
        r.message = a->id + " changes files, so it cannot run inside an expression; run the command AGENT " +
                    a->id + " instead, with APPLY to act.";
    } else if (want == "FUNCTION" && !a->inline_ok) {
        r.verdict = "REFUSED";
        r.message = a->id + " has no in-line mode, which AGENT() needs.";
    } else if (want == "FUNCTION" && args.apply) {
        r.verdict = "REFUSED";
        r.message = "APPLY is for agents that change things; " + a->id + " only produces output.";
    } else if (want == "INTERACTIVE" && a->interactive_ok && a->interact) {
        // Ask, then run the in-line class with the answers; the log row keeps
        // the class INTERACTIVE and the arguments the answers produced.
        Args asked;
        std::string why;
        bool ok = false;
        try {
            ok = a->interact(current, asked, why);
        } catch (const std::exception& e) {
            why = std::string("stopped while asking: ") + e.what();
        }
        if (!ok) {
            r.verdict = "REFUSED";
            r.message = why.empty() ? std::string("nothing was asked.") : why;
        } else {
            log_args = asked;
            try {
                r = a->run(current, asked);
            } catch (const std::exception& e) {
                r = Result{};
                r.verdict = "FAILED";
                r.message = std::string("stopped: ") + e.what();
            }
        }
    } else if (want == "INTERACTIVE" && !a->interactive_ok) {
        r.verdict = "REFUSED";
        r.message = a->id + " has no interactive mode yet; give its arguments: AGENT " +
                    a->id + " " + a->inputs + ".";
    } else if (want == "INLINE" && !a->inline_ok) {
        r.verdict = "REFUSED";
        r.message = a->id + " has no in-line mode.";
    } else if (want != "FUNCTION" && args.apply && a->effect == Effect::Produce) {
        r.verdict = "REFUSED";
        r.message = "APPLY is for agents that change things; " + a->id + " only produces output.";
    } else {
        try {
            r = a->run(current, args);
        } catch (const std::exception& e) {
            r = Result{};
            r.verdict = "FAILED";
            r.message = std::string("stopped: ") + e.what();
        } catch (...) {
            r = Result{};
            r.verdict = "FAILED";
            r.message = "stopped by an unknown error.";
        }
    }

    const long long ms = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now() - t0).count();
    if (want != "FUNCTION" && (r.verdict == "REFUSED" || r.verdict == "FAILED") && !r.message.empty())
        cli::cmdout::print_line("AGENT " + name + ": " + r.message);
    log_run(name, want.c_str(), log_args, r, ms, started);
    return r;
}

bool write_catalog_table(fs::path& out, std::string& err)
{
    std::error_code ec;
    const fs::path dir = home();
    fs::create_directories(dir, ec);
    out = dir / "SYSAGENT.dbf";
    const fs::path tmp = dir / "SYSAGENT_NEW.dbf";
    fs::remove(tmp, ec);

    std::vector<FieldSpec> f;
    add_c(f, "AGENT_ID", 24);
    add_c(f, "CLASSES", 24);
    add_c(f, "EFFECT", 8);
    add_c(f, "ENGINE", 10);
    add_c(f, "PERM", 120);
    add_c(f, "INPUTS", 120);
    add_c(f, "OUTPUT", 120);
    add_c(f, "SCOPE", 120);
    add_c(f, "STATUS", 12);
    add_c(f, "PHASE", 80);
    add_c(f, "SUMMARY", 200);
    if (!create_x64(tmp, "SYSAGENT", f, err)) {
        if (err.empty()) err = "AGENT: cannot create SYSAGENT";
        return false;
    }
    bool ok = true;
    {
        xbase::DbArea a;
        try { a.open(tmp.string()); } catch (...) {}
        if (!a.isOpen()) { err = "AGENT: cannot open SYSAGENT"; return false; }
        {
            cli::fence::TableFence fence(a);
            if (!fence.ready) { err = "AGENT: SYSAGENT is busy"; a.close(); return false; }
            for (const auto& g : all()) {
                if (!ok) break;
                ok = cli::fence::append_fenced(a, &err) != 0
                  && put(a, "AGENT_ID", g.id, err)
                  && put(a, "CLASSES", classes_text(g), err)
                  && put(a, "EFFECT", effect_name(g.effect), err)
                  && put(a, "ENGINE", engine_name(g.engine), err)
                  && put(a, "PERM", clip(g.perm, 120), err)
                  && put(a, "INPUTS", clip(g.inputs, 120), err)
                  && put(a, "OUTPUT", clip(g.output, 120), err)
                  && put(a, "SCOPE", clip(g.scope, 120), err)
                  && put(a, "STATUS", g.status, err)
                  && put(a, "PHASE", clip(g.phase, 80), err)
                  && put(a, "SUMMARY", clip(g.summary, 200), err)
                  && a.writeCurrent();
            }
        }
        a.close();
    }
    if (!ok) { fs::remove(tmp, ec); return false; }
    fs::remove(out, ec);
    fs::rename(tmp, out, ec);
    if (ec) { err = "AGENT: cannot replace SYSAGENT: " + ec.message(); return false; }
    return true;
}

bool describe(const std::string& id, bool as_json)
{
    const Agent* a = find(id);
    if (!a) {
        cli::cmdout::print_line("DESCRIBE: no agent named '" + id + "'; AGENT LIST shows them.");
        return false;
    }
    if (as_json) {
        nlohmann::ordered_json d;
        d["describe"] = kContract;
        d["object"] = nlohmann::ordered_json{{"kind", "agent"}, {"id", a->id}};
        d["classes"] = classes_text(*a);
        d["effect"] = effect_name(a->effect);
        d["engine"] = engine_name(a->engine);
        d["permission"] = a->perm;
        d["inputs"] = a->inputs;
        d["output"] = a->output;
        d["scope"] = a->scope;
        d["status"] = a->status;
        d["phase"] = a->phase;
        d["summary"] = a->summary;
        std::istringstream lines(d.dump(2));
        std::string line;
        while (std::getline(lines, line)) cli::cmdout::print_line(line);
        return true;
    }
    cli::cmdout::print_line(std::string("DESCRIBE AGENT ") + a->id + "  (" + kContract + ")");
    cli::cmdout::print_line("  summary:    " + a->summary);
    cli::cmdout::print_line("  classes:    " + classes_text(*a));
    cli::cmdout::print_line(std::string("  effect:     ") + effect_name(a->effect));
    cli::cmdout::print_line(std::string("  engine:     ") + engine_name(a->engine));
    cli::cmdout::print_line("  permission: " + a->perm);
    cli::cmdout::print_line("  call:       AGENT " + a->id + " " + a->inputs);
    cli::cmdout::print_line("  output:     " + a->output);
    cli::cmdout::print_line("  scope:      " + a->scope);
    cli::cmdout::print_line("  status:     " + a->status + "  (phase " + a->phase + ")");
    return true;
}

// ---- AGENT() and AGENTMSG(): the function form (phase A4, ruling A-f) ------

namespace {

std::string g_last_message;   // AGENTMSG(): "<verdict>: <sentence>" of the last AGENT()
int g_function_depth = 0;     // an agent that evaluates AGENT() again is refused

// Drops every line written while an agent runs inside an expression: the
// routed stream (console, capture, taps, print/alternate files) and plain
// std::cout, which some code still writes to directly.
struct QuietRun {
    struct NullBuf : std::streambuf {
        int overflow(int ch) override { return ch; }
        std::streamsize xsputn(const char*, std::streamsize n) override { return n; }
    } null_buf;
    std::streambuf* saved = nullptr;
    QuietRun() {
        cli::OutputRouter::instance().push_mute();
        saved = std::cout.rdbuf(&null_buf);
    }
    ~QuietRun() {
        std::cout.flush();
        std::cout.rdbuf(saved);
        cli::OutputRouter::instance().pop_mute();
    }
};

std::string agent_function(const std::vector<std::string>& argv)
{
    const std::string id = argv.empty() ? std::string() : argv[0];
    Args args;
    if (argv.size() > 1) {
        args.raw = argv[1];
        std::istringstream in(argv[1]);
        std::string t;
        while (in >> t) {
            if (up(t) == "APPLY") { args.apply = true; continue; }
            args.tokens.push_back(t);
        }
    }
    xbase::DbArea* area = workareas::current_db();
    if (!area || g_function_depth > 0) {
        Result r;
        r.verdict = "REFUSED";
        r.message = !area ? std::string("no work area to run in.")
                          : std::string("AGENT() cannot be called from inside an agent.");
        g_last_message = r.verdict + ": " + r.message;
        return std::string();
    }
    ++g_function_depth;
    Result r;
    try {
        QuietRun quiet;
        r = run(id, "FUNCTION", *area, args);
    } catch (...) {
        --g_function_depth;
        throw;
    }
    --g_function_depth;
    g_last_message = r.verdict + (r.message.empty() ? std::string() : ": " + r.message);
    return r.verdict == "OK" ? r.output : std::string();
}

// Self-registration through the function registry, as the header of
// shell_commands.cpp allows for expression functions.
[[maybe_unused]] const bool g_registered = [] {
    dottalk::expr::register_host_fn("AGENT", 1, 2, &agent_function);
    dottalk::expr::register_host_fn("AGENTMSG", 0, 0,
        [](const std::vector<std::string>&) { return g_last_message; });
    return true;
}();

} // namespace

} // namespace cli::agents
