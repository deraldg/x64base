// @dottalk.file v1
// subsystem: cli
// layer: command
// owns:
// project: project.x64base.local_ai
// lane: AIF-204
// owner: member.derald
// status: experimental

// src/cli/agent_charts.cpp
//
// AIF-204 agent objects, phase A5: AGENT CHARTS <alias> [NOAI] [ASK], the
// first LOCAL_AI agent (scoping doc section 8, "the interesting chart
// proposer"; engine ruling A-c; house server section 4a).
//
// RULES FIRST, THE MODEL SECOND, AND THE MODEL ONLY CHOOSES. The agent
// measures the table itself with one SQLSEL statement (COUNT(*) and
// COUNT(DISTINCT f) of every text and logical field) and builds the candidate
// lines by rule: a field with 2 to 12 values is a pie of its counts, and with
// a numeric field in the table also a bar of the first numeric field's SUM.
// Then, unless NOAI, it hands the field list, the counts and the candidates to
// the house model server and asks it to pick at most three and say why. A
// pick that is not one of the candidates is left out and counted, so the model
// can never name a field that does not exist. With no server, a slow server
// or no valid pick, the rule picks stand and the report says why.
//
// Output: the report, and TMP/agents/<ALIAS>_charts.dts, the chosen lines as a
// script (DOTSCRIPT draws them all). ASK offers to draw each one, y/N, at a
// console. The run log's MESSAGE names the model and the server version that
// answered, because two installs can share the port (section 4a).

#include "cli/agents.hpp"

#include "cli/ask.hpp"
#include "cli/command_output.hpp"
#include "cli/field_display.hpp"
#include "cli/house_ai.hpp"
#include "cli/prompt_policy.hpp"
#include "sqlsel/select_context.hpp"
#include "workareas.hpp"
#include "xbase.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <fstream>
#include <set>
#include <sstream>
#include <string>
#include <vector>

namespace cli::agents {

namespace {

using nlohmann::json;
using cli::cmdout::print_line;

constexpr int kMinValues = 2;
constexpr int kMaxValues = 12;
constexpr std::size_t kMaxRulePicks = 6;
constexpr std::size_t kMaxAiPicks = 3;
constexpr int kAiTimeoutSec = 120;

std::string up(std::string s)
{
    for (char& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return s;
}

std::string trim(const std::string& s)
{
    std::size_t b = 0, e = s.size();
    while (b < e && std::isspace(static_cast<unsigned char>(s[b]))) ++b;
    while (e > b && std::isspace(static_cast<unsigned char>(s[e - 1]))) --e;
    return s.substr(b, e - b);
}

std::string squash(const std::string& s)   // upper case, single spaces: how lines are compared
{
    std::string out;
    bool sp = false;
    for (char c : trim(s)) {
        if (std::isspace(static_cast<unsigned char>(c))) { sp = true; continue; }
        if (sp && !out.empty()) out += ' ';
        sp = false;
        out += static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    }
    return out;
}

bool numeric_type(char t) { return t == 'N' || t == 'F' || t == 'I' || t == 'Y'; }
bool group_type(char t) { return t == 'C' || t == 'L'; }

struct FieldStat {
    std::string name;
    char type = 'C';
    long values = -1;   // COUNT(DISTINCT); -1 = not measured (not a text or logical field)
};

struct Pick {
    std::string line;
    std::string why;
};

xbase::DbArea* open_area(const std::string& alias)
{
    for (std::size_t i = 0; i < workareas::count(); ++i) {
        xbase::DbArea* a = workareas::db(i);
        if (!a) continue;
        bool open = false;
        try { open = a->isOpen(); } catch (...) { open = false; }
        if (open && up(a->name()) == alias) return a;
    }
    return nullptr;
}

// One SQLSEL statement: COUNT(*) and COUNT(DISTINCT f) of each text/logical field.
bool measure(xbase::DbArea* area, const std::string& alias, std::vector<FieldStat>& stats,
             long& rows, std::string& sql, std::string& err)
{
    sql = "SELECT COUNT(*) AS N";
    std::vector<std::size_t> measured;
    for (std::size_t i = 0; i < stats.size(); ++i) {
        if (!group_type(stats[i].type)) continue;
        sql += ", COUNT(DISTINCT " + stats[i].name + ") AS D" + std::to_string(measured.size() + 1);
        measured.push_back(i);
    }
    sql += " FROM " + alias;
    sqlsel::SelectContext ctx;
    ctx.resolve_table = [&](const std::string& name) -> xbase::DbArea* {
        return up(name) == alias ? area : nullptr;
    };
    ctx.decode_field = [](xbase::DbArea&, int, const std::string& native) { return native; };
    sqlsel::SelectResult res = sqlsel::execute_select(ctx, sql);
    for (const auto& d : res.diagnostics) if (d.is_error()) { err = d.text; break; }
    if (!res.rows.ok || !err.empty() || res.rows.rows.empty()) {
        if (err.empty()) err = "no row came back";
        return false;
    }
    const auto& row = res.rows.rows.front();
    if (row.values.size() < measured.size() + 1) { err = "too few columns came back"; return false; }
    rows = std::strtol(trim(row.values[0]).c_str(), nullptr, 10);
    for (std::size_t k = 0; k < measured.size(); ++k)
        stats[measured[k]].values = std::strtol(trim(row.values[k + 1]).c_str(), nullptr, 10);
    return true;
}

std::vector<Pick> rule_picks(const std::string& alias, const std::vector<FieldStat>& stats)
{
    std::string num;
    for (const auto& f : stats) if (numeric_type(f.type)) { num = f.name; break; }
    std::vector<Pick> out;
    for (const auto& f : stats) {
        if (f.values < kMinValues || f.values > kMaxValues) continue;
        const std::string n = std::to_string(f.values);
        out.push_back({"AGENT MERMAID " + alias + " BY " + f.name,
                       f.name + " has " + n + " values: a pie of how many rows hold each."});
        if (!num.empty())
            out.push_back({"AGENT MERMAID " + alias + " BY " + f.name + " BAR SUM " + num,
                           "the total of " + num + " for each of the " + n + " values of " + f.name + "."});
        if (out.size() >= kMaxRulePicks) break;
    }
    if (out.size() > kMaxRulePicks) out.resize(kMaxRulePicks);
    return out;
}

// Ask the house model to choose among the candidates. Returns false with
// `why` set when it did not answer usefully; `dropped` counts picks that
// were not candidates.
bool ai_picks(const std::string& alias, long rows, const std::vector<FieldStat>& stats,
              const std::vector<Pick>& candidates, std::vector<Pick>& out, int& dropped,
              std::string& model, std::string& server, std::string& why)
{
    model = cli::house_ai::default_model();
    if (cli::house_ai::is_cloud_model(model)) {
        why = "'" + model + "' is a cloud model, and agents use the house server only";
        return false;
    }
    server = cli::house_ai::version();
    if (server.empty()) {
        why = "no local model server answers on " + cli::house_ai::endpoint();
        return false;
    }
    std::string profile = "Table " + alias + ", " + std::to_string(rows) + " rows. Fields (name, type, distinct values):\n";
    for (const auto& f : stats)
        profile += "- " + f.name + " " + std::string(1, f.type) +
                   (f.values >= 0 ? ", " + std::to_string(f.values) + " values" : std::string()) + "\n";
    profile += "CANDIDATES:\n";
    for (const auto& c : candidates) profile += c.line + "\n";
    json messages = json::array();
    messages.push_back({{"role", "system"}, {"content",
        "You choose charts for a person exploring a table in DotTalk++. From the CANDIDATES only, "
        "copied exactly, pick at most 3 lines that would show the most interesting things about "
        "this table, and give the reason in one short sentence each, from the field names and "
        "counts given. Answer with JSON only: {\"picks\":[{\"line\":\"...\",\"why\":\"...\"}]}"}});
    messages.push_back({{"role", "user"}, {"content", profile}});
    json req = {{"model", model}, {"messages", messages}, {"stream", false}, {"format", "json"},
                {"think", false}, {"options", {{"num_ctx", 8192}}}};
    std::string body, err;
    int status = cli::house_ai::http("POST", "/api/chat", req.dump(), body, err, kAiTimeoutSec);
    if (status == 400) {
        std::string t = cli::house_ai::server_error_text(body);
        std::transform(t.begin(), t.end(), t.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        if (t.find("think") != std::string::npos) {   // a model without a thinking switch refuses the field
            req.erase("think");
            body.clear();
            status = cli::house_ai::http("POST", "/api/chat", req.dump(), body, err, kAiTimeoutSec);
        }
    }
    if (status == 0) { why = err; return false; }
    if (status != 200) {
        why = "the model server said (" + std::to_string(status) + "): " + cli::house_ai::server_error_text(body);
        return false;
    }
    std::set<std::string> allowed;
    for (const auto& c : candidates) allowed.insert(squash(c.line));
    try {
        const std::string content = json::parse(body).at("message").value("content", std::string());
        const json j = json::parse(content);
        if (j.contains("picks") && j["picks"].is_array()) {
            for (const auto& p : j["picks"]) {
                if (!p.is_object()) { ++dropped; continue; }
                const std::string line = trim(p.value("line", std::string()));
                if (!allowed.count(squash(line))) { ++dropped; continue; }
                bool dup = false;
                for (const auto& o : out) dup = dup || squash(o.line) == squash(line);
                if (dup) continue;
                if (out.size() >= kMaxAiPicks) { ++dropped; continue; }
                std::string w = trim(p.value("why", std::string()));
                for (char& c : w) if (c == '\n' || c == '\r') c = ' ';
                for (const auto& c : candidates) if (squash(c.line) == squash(line)) out.push_back({c.line, w});
            }
        }
    } catch (const std::exception& e) {
        why = std::string("the model's answer was not the JSON asked for (") + e.what() + ")";
        return false;
    }
    if (out.empty()) { why = "the model picked none of the candidates"; return false; }
    return true;
}

void offer(xbase::DbArea& current, const std::vector<Pick>& picks)
{
    if (cli::prompt::suppressed() || !cli::ask::console_available()) {
        print_line("AGENT CHARTS: ASK draws at a console only; nothing drawn. The lines are in the file.");
        return;
    }
    for (const auto& p : picks) {
        cli::ask::Ask q;
        q.prompt = "Draw it? " + p.line;
        q.options = {{"YES", 'Y', "Yes"}, {"NO", 'N', "No"}};
        q.on_empty = "NO";
        q.when_unattended = "NO";
        if (cli::ask::ask(q).token != "YES") continue;
        Args a;
        std::istringstream in(p.line);
        std::string w;
        in >> w >> w;   // AGENT MERMAID
        while (in >> w) {
            a.tokens.push_back(w);
            a.raw += (a.raw.empty() ? "" : " ") + w;
        }
        run("MERMAID", "INLINE", current, a);
    }
}

} // namespace

Result run_charts(xbase::DbArea& current, const Args& args)
{
    Result r;
    auto refuse = [&](const std::string& why) { r.verdict = "REFUSED"; r.message = why; return r; };
    std::string alias;
    bool noai = false, ask = false;
    for (const auto& t : args.tokens) {
        const std::string u = up(t);
        if (u == "NOAI") { noai = true; continue; }
        if (u == "ASK") { ask = true; continue; }
        if (!alias.empty()) return refuse("did not understand '" + t + "'; expected: AGENT CHARTS <alias> [NOAI] [ASK].");
        alias = u;
    }
    if (alias.empty()) return refuse("name an open table: AGENT CHARTS <alias> [NOAI] [ASK].");
    xbase::DbArea* area = open_area(alias);
    if (!area) return refuse("no open table with alias '" + alias + "'.");

    std::vector<FieldStat> stats;
    for (const auto& d : cli::fielddisp::describe_fields(*area)) {
        FieldStat f;
        f.name = up(d.name);
        f.type = static_cast<char>(std::toupper(static_cast<unsigned char>(d.type)));
        stats.push_back(f);
    }
    long rows = 0;
    std::string sql, err;
    if (!measure(area, alias, stats, rows, sql, err)) {
        r.verdict = "FAILED";
        r.message = "SQLSEL refused the measurement: " + err + ".";
        print_line("SQLSEL: " + sql);
        return r;
    }

    print_line("SQLSEL: " + sql);
    print_line("AGENT CHARTS: " + alias + ", " + std::to_string(rows) + " row(s), " +
               std::to_string(stats.size()) + " field(s)");
    {
        std::size_t w = 5;
        for (const auto& f : stats) w = std::max(w, f.name.size());
        print_line("  " + std::string("FIELD") + std::string(w - 5 + 2, ' ') + "TYPE  VALUES");
        for (const auto& f : stats)
            print_line("  " + f.name + std::string(w - f.name.size() + 2, ' ') + std::string(1, f.type) +
                       "     " + (f.values >= 0 ? std::to_string(f.values) : std::string("-")));
    }
    const std::vector<Pick> rules = rule_picks(alias, stats);
    if (rules.empty()) {
        r.verdict = "OK";
        r.message = "no text or logical field has " + std::to_string(kMinValues) + " to " +
                    std::to_string(kMaxValues) + " values, so there is nothing to chart by rule; nothing written.";
        print_line("AGENT CHARTS: " + r.message);
        return r;
    }
    print_line("Rule picks:");
    for (const auto& p : rules) print_line("  " + p.line + "  -- " + p.why);

    std::vector<Pick> chosen = rules;
    std::string ai_note;
    if (noai) {
        ai_note = "house AI not asked (NOAI)";
        print_line("House AI: not asked (NOAI); the rule picks stand.");
    } else {
        std::vector<Pick> ai;
        int dropped = 0;
        std::string model, server, why;
        if (ai_picks(alias, rows, stats, rules, ai, dropped, model, server, why)) {
            chosen = ai;
            ai_note = "picked by " + model + " on " + cli::house_ai::endpoint() + ", server " + server;
            print_line("House AI picks (" + model + " on " + cli::house_ai::endpoint() + ", server " + server + "):");
            for (const auto& p : ai) print_line("  " + p.line + "  -- " + p.why);
            if (dropped > 0)
                print_line("House AI: " + std::to_string(dropped) + " pick(s) left out: not among the candidates, or past 3.");
        } else {
            ai_note = "house AI: " + why + "; rule picks";
            if (!server.empty()) ai_note += " (" + model + ", server " + server + ")";
            print_line("House AI: " + why + "; the rule picks stand.");
        }
    }

    std::error_code ec;
    std::filesystem::create_directories(home(), ec);
    const std::filesystem::path out = home() / (alias + "_charts.dts");
    std::ofstream f(out, std::ios::binary | std::ios::trunc);
    if (!f) {
        r.verdict = "FAILED";
        r.message = "cannot write " + out.string() + ".";
        return r;
    }
    f << "&& " << out.filename().string() << " -- written by AGENT CHARTS " << alias
      << " (AIF-204 A5); " << ai_note << ".\n";
    f << "&& Each line draws one chart of " << alias << ", which must be open. DOTSCRIPT this file draws them all.\n";
    for (const auto& p : chosen) {
        f << "&& " << p.why << "\n";
        f << p.line << "\n";
    }
    f.close();

    r.verdict = "OK";
    r.items = static_cast<long>(chosen.size());
    r.output = out.string();
    r.message = std::to_string(chosen.size()) + " chart(s) suggested, written to " +
                out.filename().string() + "; " + ai_note + ".";
    print_line("AGENT CHARTS: " + r.message);
    if (ask) offer(current, chosen);
    return r;
}

// INTERACTIVE: AGENT CHARTS with no arguments. Asks for the table (or takes
// the only open one), then runs with ASK so each pick is offered, y/N.
bool interact_charts(xbase::DbArea& current, Args& out, std::string& why)
{
    if (cli::prompt::suppressed() || !cli::ask::console_available()) {
        why = "interactive mode asks at a console; in a script give its arguments: AGENT CHARTS <alias> [NOAI].";
        return false;
    }
    std::vector<std::string> names;
    for (std::size_t i = 0; i < workareas::count(); ++i) {
        const xbase::DbArea* a = workareas::db_const(i);
        bool open = false;
        try { open = a && a->isOpen(); } catch (...) { open = false; }
        if (open) names.push_back(up(a->name()));
    }
    if (names.empty()) { why = "no table is open."; return false; }
    std::string alias = names.size() == 1 ? names.front() : std::string();
    if (alias.empty()) {
        std::string here;
        try { if (current.isOpen()) here = up(current.name()); } catch (...) {}
        cli::ask::Ask q;
        q.kind = cli::ask::Kind::Entry;
        q.prompt = here.empty() ? "Table alias: " : "Table alias (Enter for " + here + "): ";
        alias = up(trim(cli::ask::ask(q).value));
        if (alias.empty()) alias = here;
        if (alias.empty()) { why = "no table named."; return false; }
    }
    out.tokens = {alias, "ASK"};
    out.raw = alias + " ASK";
    return true;
}

} // namespace cli::agents
