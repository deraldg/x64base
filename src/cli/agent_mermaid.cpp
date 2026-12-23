// @dottalk.file v1
// subsystem: cli
// layer: service
// owns: the MERMAID agent (ER diagram of open tables)
// project: project.x64base.runtime
// lane: agent_objects
// owner: member.derald
// status: experimental

// src/cli/agent_mermaid.cpp
//
// AIF-204 agent objects, phase A1: AGENT MERMAID <alias> | ALL [TEXT] [TO <file>].
// Phase A2 adds charts of the data (<alias> BY <field> ..., agent_mermaid_chart.cpp),
// SVG/PNG through mermaid-cli unless TEXT (agent_render.cpp) and the
// interactive class (interact_mermaid, below).
//
// Writes a Mermaid `erDiagram` (https://mermaid.js.org, MIT) of open tables:
// one entity per table with its fields (type and size as the table states
// them, PK from the x64 header, FK on the "many" side of a relation whose
// other side is a declared PRIMARY key) and one line per relation between the
// tables drawn; a relation with no declared key on either side is drawn dotted
// and says so, because the engine does not know its cardinality. <alias> draws
// that table plus every open table one relation away from it; ALL draws every
// open table.
//
// FACTS ONLY. The text is built from the table headers (cli::fielddisp, the
// same function DESCRIBE and LIST use) and the live relation set; nothing is
// guessed and no model is asked, so the same tables give the same file, byte
// for byte (no timestamp in it).
//
// Output: the Mermaid text is printed and written to TMP/agents/<NAME>_er.mmd
// (overwritten each run: it is the agent's own scratch output), or to
// TO <file> (relative paths under TMP/agents; refuses to overwrite).

#include "cli/agents.hpp"

#include "cli/ask.hpp"
#include "cli/prompt_policy.hpp"

#include "cli/command_output.hpp"
#include "cli/field_display.hpp"
#include "workareas.hpp"
#include "xbase.hpp"

#if DOTTALK_WITH_RELATIONS
  #include "set_relations.hpp"
#endif

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <set>
#include <sstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;

namespace cli::agents {

namespace {

std::string up(std::string s)
{
    for (char& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return s;
}

// Mermaid entity and attribute names: letters, digits, '_' and '-', not
// starting with a digit. xBase names already fit; anything else becomes '_'.
std::string mm_name(const std::string& s)
{
    std::string o;
    for (char c : s) {
        const unsigned char u = static_cast<unsigned char>(c);
        o += (std::isalnum(u) || c == '_' || c == '-') ? static_cast<char>(std::toupper(u)) : '_';
    }
    if (o.empty() || std::isdigit(static_cast<unsigned char>(o[0]))) o = "T_" + o;
    return o;
}

// The type as the table states it: C(20), N(8,2), D, L, T, I, M ...
std::string mm_type(const cli::fielddisp::FieldDescription& d)
{
    std::string t(1, d.type);
    switch (d.type) {
        case 'C': case 'V': case 'Q':
            return t + "(" + std::to_string(d.length) + ")";
        case 'N': case 'F':
            return d.decimals
                ? t + "(" + std::to_string(d.length) + "," + std::to_string(d.decimals) + ")"
                : t + "(" + std::to_string(d.length) + ")";
        default:
            return t;
    }
}

struct Table {
    std::string alias;      // as opened, upper case
    const xbase::DbArea* area = nullptr;
};

struct Rel {
    std::string parent;     // upper case alias
    std::string child;
    std::vector<std::string> pf, cf;
};

std::vector<Table> open_tables()
{
    std::vector<Table> out;
    std::set<std::string> seen;
    for (std::size_t i = 0; i < workareas::count(); ++i) {
        const xbase::DbArea* a = workareas::db_const(i);
        if (!a) continue;
        bool open = false;
        try { open = a->isOpen(); } catch (...) { open = false; }
        if (!open) continue;
        const std::string al = up(a->name());
        if (al.empty() || !seen.insert(al).second) continue;
        out.push_back(Table{al, a});
    }
    return out;
}

std::vector<Rel> live_relations()
{
    std::vector<Rel> out;
#if DOTTALK_WITH_RELATIONS
    for (const auto& s : relations_api::export_relations()) {
        Rel r;
        r.parent = up(s.parent);
        r.child = up(s.child);
        r.pf = !s.parent_fields.empty() ? s.parent_fields : s.fields;
        r.cf = !s.child_fields.empty() ? s.child_fields : s.fields;
        for (auto& f : r.pf) f = up(f);
        for (auto& f : r.cf) f = up(f);
        out.push_back(std::move(r));
    }
#endif
    return out;
}

std::string join(const std::vector<std::string>& v, const char* sep)
{
    std::string s;
    for (std::size_t i = 0; i < v.size(); ++i) {
        if (i) s += sep;
        s += v[i];
    }
    return s;
}

} // namespace

Result run_mermaid(xbase::DbArea& current, const Args& args)
{
    Result r;
    std::vector<std::string> tok = args.tokens;

    // Phase A2: "<alias> BY <field> ..." is a chart of the data.
    if (tok.size() >= 2 && up(tok[1]) == "BY") return run_mermaid_chart(current, args);
    bool text_only = false;
    tok.erase(std::remove_if(tok.begin(), tok.end(), [&](const std::string& t) {
                  if (up(t) != "TEXT") return false;
                  text_only = true;
                  return true;
              }),
              tok.end());

    std::string to_file;
    if (tok.size() >= 2 && up(tok[tok.size() - 2]) == "TO") {
        to_file = tok.back();
        tok.resize(tok.size() - 2);
    } else if (!tok.empty() && up(tok.back()) == "TO") {
        r.verdict = "REFUSED";
        r.message = "TO needs a file name: AGENT MERMAID <alias> | ALL TO <file.mmd>.";
        return r;
    }
    for (const auto& t : tok) {
        const std::string u = up(t);
        if (u == "BY" || u == "CHART" || u == "PIE" || u == "BAR" || u == "LINE") {
            r.verdict = "REFUSED";
            r.message = "a chart needs a table and a field: AGENT MERMAID <alias> BY <field> [PIE|BAR|LINE].";
            return r;
        }
    }
    if (tok.size() != 1) {
        r.verdict = "REFUSED";
        r.message = tok.empty()
            ? "name a table or ALL: AGENT MERMAID <alias> | ALL [TO <file.mmd>], or a chart: AGENT MERMAID <alias> BY <field>."
            : "expected one alias or ALL, got '" + join(tok, " ") + "'.";
        return r;
    }
    const std::string what = up(tok[0]);

    const std::vector<Table> tables = open_tables();
    const std::vector<Rel> rels = live_relations();
    auto is_open = [&](const std::string& al) {
        return std::any_of(tables.begin(), tables.end(), [&](const Table& t) { return t.alias == al; });
    };

    // Which tables to draw.
    std::vector<std::string> pick;
    if (what == "ALL") {
        for (const auto& t : tables) pick.push_back(t.alias);
        if (pick.empty()) {
            r.verdict = "REFUSED";
            r.message = "no tables are open.";
            return r;
        }
    } else {
        if (!is_open(what)) {
            r.verdict = "REFUSED";
            r.message = "no open table with alias '" + tok[0] + "'.";
            return r;
        }
        pick.push_back(what);
        for (const auto& rel : rels) {
            if (rel.parent == what && is_open(rel.child)) pick.push_back(rel.child);
            if (rel.child == what && is_open(rel.parent)) pick.push_back(rel.parent);
        }
    }
    // Keep work-area order, drop repeats.
    std::vector<std::string> order;
    for (const auto& t : tables)
        if (std::find(pick.begin(), pick.end(), t.alias) != pick.end()) order.push_back(t.alias);

    auto in_pick = [&](const std::string& al) {
        return std::find(order.begin(), order.end(), al) != order.end();
    };
    std::vector<Rel> drawn;
    for (const auto& rel : rels)
        if (in_pick(rel.parent) && in_pick(rel.child)) drawn.push_back(rel);
    // The relation store is a hash map: sort, so the same tables give the same
    // file on every platform and every run.
    std::sort(drawn.begin(), drawn.end(), [](const Rel& a, const Rel& b) {
        return a.parent != b.parent ? a.parent < b.parent : a.child < b.child;
    });

    // Cardinality is drawn only from DECLARED keys, never guessed. An xBase
    // relation says "for each parent row, position the child"; it does not say
    // which side is the one and which the many. The PRIMARY designation in the
    // x64 header does:
    //   parent side = the parent's PRIMARY key  -> PARENT ||--o{ CHILD, FK on the child fields;
    //   child side  = the child's PRIMARY key   -> CHILD ||--o{ PARENT (a lookup), FK on the parent fields;
    //   neither                                 -> a dotted line, no FK, "(no declared key)".
    auto primary_of = [&](const std::string& al) {
        std::vector<std::string> pk;
        const auto it = std::find_if(tables.begin(), tables.end(), [&](const Table& t) { return t.alias == al; });
        if (it == tables.end()) return pk;
        for (const auto& d : cli::fielddisp::describe_fields(*it->area))
            if (d.primary) pk.push_back(up(d.name));
        return pk;
    };
    auto same_set = [](std::vector<std::string> a, std::vector<std::string> b) {
        std::sort(a.begin(), a.end());
        std::sort(b.begin(), b.end());
        return !a.empty() && a == b;
    };
    struct Edge { std::string one, many; std::vector<std::string> one_f, many_f; bool known; };
    std::vector<Edge> edges;
    for (const auto& rel : drawn) {
        if (same_set(rel.pf, primary_of(rel.parent)))
            edges.push_back(Edge{rel.parent, rel.child, rel.pf, rel.cf, true});
        else if (same_set(rel.cf, primary_of(rel.child)))
            edges.push_back(Edge{rel.child, rel.parent, rel.cf, rel.pf, true});
        else
            edges.push_back(Edge{rel.parent, rel.child, rel.pf, rel.cf, false});
    }
    auto is_fk = [&](const std::string& al, const std::string& field) {
        for (const auto& e : edges)
            if (e.known && e.many == al && std::find(e.many_f.begin(), e.many_f.end(), field) != e.many_f.end())
                return true;
        return false;
    };

    std::vector<std::string> lines;
    lines.push_back("%% AGENT MERMAID (agent objects A1): ER diagram of open tables; facts from the table headers and live relations");
    lines.push_back("erDiagram");
    for (const auto& al : order) {
        const auto it = std::find_if(tables.begin(), tables.end(), [&](const Table& t) { return t.alias == al; });
        const auto fs_ = cli::fielddisp::describe_fields(*it->area);
        lines.push_back("    " + mm_name(al) + " {");
        for (const auto& d : fs_) {
            std::string keys;
            if (d.primary) keys = "PK";
            if (is_fk(al, up(d.name))) keys += keys.empty() ? "FK" : ", FK";
            std::string l = "        " + mm_type(d) + " " + mm_name(d.name);
            if (!keys.empty()) l += " " + keys;
            lines.push_back(l);
        }
        lines.push_back("    }");
    }
    for (const auto& e : edges) {
        const std::string label = e.one_f == e.many_f
            ? join(e.one_f, " + ")
            : join(e.one_f, " + ") + " = " + join(e.many_f, " + ");
        if (e.known)
            lines.push_back("    " + mm_name(e.one) + " ||--o{ " + mm_name(e.many) + " : \"" + label + "\"");
        else
            lines.push_back("    " + mm_name(e.one) + " }o..o{ " + mm_name(e.many) + " : \"" + label +
                            " (no declared key)\"");
    }

    // Where it goes.
    std::error_code ec;
    fs::path out;
    if (to_file.empty()) {
        out = home() / ((what == "ALL" ? std::string("ALL") : mm_name(what)) + "_er.mmd");
    } else {
        out = fs::path(to_file);
        if (out.extension().empty()) out += ".mmd";
        if (!out.is_absolute()) out = home() / out;
        if (fs::exists(out, ec)) {
            r.verdict = "REFUSED";
            r.message = out.filename().string() + " already exists; erase it or pick another name.";
            return r;
        }
    }
    fs::create_directories(out.parent_path(), ec);
    {
        std::ofstream f(out, std::ios::binary | std::ios::trunc);
        if (!f) {
            r.verdict = "FAILED";
            r.message = "cannot write " + out.string() + ".";
            return r;
        }
        for (const auto& l : lines) f << l << "\n";
    }

    for (const auto& l : lines) cli::cmdout::print_line(l);
    r.items = static_cast<long>(order.size());
    r.output = out.string();
    r.message = std::to_string(order.size()) + " table(s), " + std::to_string(drawn.size()) +
                " relation(s) written to " + out.filename().string();
    cli::cmdout::print_line("AGENT MERMAID: " + r.message);
    if (!text_only) cli::cmdout::print_line("AGENT MERMAID: " + render_mermaid(out).note);
    return r;
}

// ---- INTERACTIVE class (phase A2) --------------------------------------------
// AGENT MERMAID with no arguments. Asks through cli::ask (the console prompt
// helper USE, QUIT and REBUILD use), builds the in-line arguments, prints them
// ("Same as: ...", so the run can be pasted into a script) and hands them back
// to run(). In a script, or with prompts suppressed, nobody is asked and
// nothing is read: the run is refused by name with the in-line form instead.
bool interact_mermaid(xbase::DbArea& current, Args& out, std::string& why)
{
    if (cli::prompt::suppressed() || !cli::ask::console_available()) {
        why = "interactive mode asks its questions at a console; in a script give its arguments: "
              "AGENT MERMAID <alias> | ALL, or AGENT MERMAID <alias> BY <field> [PIE|BAR|LINE].";
        return false;
    }
    const std::vector<Table> tables = open_tables();
    if (tables.empty()) {
        why = "no tables are open; USE one first.";
        return false;
    }
    std::string here;
    try { if (current.isOpen()) here = up(current.name()); } catch (...) {}
    {
        std::vector<std::string> names;
        for (const auto& t : tables) names.push_back(t.alias);
        cli::cmdout::print_line("Open tables: " + join(names, ", "));
    }

    cli::ask::Ask q1;
    q1.kind = cli::ask::Kind::Entry;
    q1.prompt = here.empty() ? "Table alias (or ALL): " : "Table alias (Enter for " + here + ", or ALL): ";
    std::string alias = up(cli::ask::ask(q1).value);
    while (!alias.empty() && alias.back() == ' ') alias.pop_back();
    while (!alias.empty() && alias.front() == ' ') alias.erase(alias.begin());
    if (alias.empty()) alias = here;
    if (alias.empty()) { why = "no table given."; return false; }
    const auto it = std::find_if(tables.begin(), tables.end(), [&](const Table& t) { return t.alias == alias; });
    if (alias != "ALL" && it == tables.end()) { why = "no open table with alias '" + alias + "'."; return false; }

    std::vector<std::string> tok{alias};
    if (alias != "ALL") {
        cli::ask::Ask q2;
        q2.prompt = "Draw what?";
        q2.options = {{"ER", 'E', "ER diagram"}, {"PIE", 'P', "Pie chart"}, {"BAR", 'B', "Bar chart"},
                      {"LINE", 'L', "Line chart"}, {"CANCEL", 'X', "Cancel"}};
        q2.on_empty = "ER";
        q2.when_unattended = "CANCEL";
        const std::string kind = cli::ask::ask(q2).token;
        if (kind == "CANCEL" || kind.empty()) { why = "cancelled at the prompt."; return false; }
        if (kind != "ER") {
            std::vector<std::string> names;
            for (const auto& d : cli::fielddisp::describe_fields(*it->area)) names.push_back(up(d.name));
            cli::cmdout::print_line("Fields: " + join(names, ", "));
            cli::ask::Ask q3;
            q3.kind = cli::ask::Kind::Entry;
            q3.prompt = "Group by which field? ";
            std::istringstream f(cli::ask::ask(q3).value);
            std::string by;
            f >> by;
            if (by.empty()) { why = "no field given."; return false; }
            tok.push_back("BY");
            tok.push_back(up(by));
            tok.push_back(kind);
            cli::ask::Ask q4;
            q4.kind = cli::ask::Kind::Entry;
            q4.prompt = kind == "PIE" ? "Measure (Enter for COUNT, or SUM <field>): "
                                      : "Measure (Enter for COUNT, or SUM|AVG|MIN|MAX <field>): ";
            std::istringstream m(cli::ask::ask(q4).value);
            std::string w;
            while (m >> w) tok.push_back(up(w));
        }
    }
    out.tokens = tok;
    out.raw = join(tok, " ");
    cli::cmdout::print_line("Same as: AGENT MERMAID " + out.raw);
    return true;
}

} // namespace cli::agents
