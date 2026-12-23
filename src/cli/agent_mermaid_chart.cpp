// @dottalk.file v1
// subsystem: cli
// layer: service
// owns: the MERMAID agent's charts of table data (pie, bar, line)
// project: project.x64base.runtime
// lane: agent_objects
// owner: member.derald
// status: experimental

// src/cli/agent_mermaid_chart.cpp
//
// AIF-204 agent objects, phase A2 (scoping doc section 6.1):
//
//   AGENT MERMAID <alias> BY <field> [PIE | BAR | LINE]
//                 [COUNT | SUM <field> | AVG <field> | MIN <field> | MAX <field>]
//                 [TOP <n>] [TEXT] [TO <file>]
//
// THE NUMBERS COME FROM SQLSEL, AND THE AGENT SHOWS IT. The agent writes one
// GROUP BY statement, runs it through the engine's own structured SELECT
// (sqlsel::execute_select, the entry the ODBC driver uses) over the caller's
// OPEN table, and prints the statement and every row it got before the chart,
// so a person can check the picture against the numbers and rerun the same
// SQLSEL by hand. Nothing is estimated and no model is asked; the same table
// gives the same .mmd, byte for byte.
//
// PIE = counts (or SUM) per value, largest first; BAR and LINE use Mermaid's
// xychart-beta, in the field's own order (SQLSEL ORDER BY). More than TOP
// values (default 12): COUNT and SUM fold the rest into "Other (k values)",
// which is still a true total; AVG, MIN and MAX cannot be folded honestly, so
// the rest are left out and the title says how many.
//
// Output: TMP/agents/<ALIAS>_BY_<FIELD>_<KIND>[_<MEASURE>_<FIELD>].mmd
// (overwritten: the agent's own scratch output) or TO <file> (refuses to
// overwrite); then SVG + PNG through render_mermaid() unless TEXT is given.

#include "cli/agents.hpp"

#include "cli/command_output.hpp"
#include "cli/field_display.hpp"
#include "sqlsel/select_context.hpp"
#include "workareas.hpp"
#include "xbase.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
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

std::string trim(std::string s)
{
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back()))) s.pop_back();
    std::size_t i = 0;
    while (i < s.size() && std::isspace(static_cast<unsigned char>(s[i]))) ++i;
    return s.substr(i);
}

// Mermaid quoted label: a double quote would end it.
std::string label_text(std::string s)
{
    for (char& c : s) if (c == '"') c = '\'';
    return s;
}

bool numeric_type(char t)
{
    return t == 'N' || t == 'F' || t == 'I' || t == 'B' || t == 'Y';
}

xbase::DbArea* open_area(const std::string& alias_up)
{
    for (std::size_t i = 0; i < workareas::count(); ++i) {
        xbase::DbArea* a = workareas::db(i);
        if (!a) continue;
        bool open = false;
        try { open = a->isOpen(); } catch (...) { open = false; }
        if (open && up(a->name()) == alias_up) return a;
    }
    return nullptr;
}

struct Point {
    std::string label;     // as shown: "(blank)" / "(null)" for those
    std::string value;     // the number as SQLSEL rendered it
    double num = 0.0;
};

// Decimal places in a rendered number, for the folded "Other" total.
int decimals_of(const std::string& v)
{
    const auto dot = v.find('.');
    return dot == std::string::npos ? 0 : static_cast<int>(v.size() - dot - 1);
}

std::string format_total(double v, int dec)
{
    char buf[64];
    std::snprintf(buf, sizeof buf, "%.*f", dec, v);
    return buf;
}

} // namespace

Result run_mermaid_chart(xbase::DbArea& /*current*/, const Args& args)
{
    Result r;
    auto refuse = [&](const std::string& m) {
        r.verdict = "REFUSED";
        r.message = m;
        return r;
    };
    const std::string shape =
        "AGENT MERMAID <alias> BY <field> [PIE|BAR|LINE] [COUNT|SUM|AVG|MIN|MAX <field>] [TOP <n>] [TEXT] [TO <file>]";

    // ---- parse -------------------------------------------------------------
    std::vector<std::string> tok = args.tokens;
    std::string to_file;
    bool text_only = false;
    std::string alias, by, kind, measure = "COUNT", mfield;
    std::size_t top = 12;
    if (tok.size() < 3 || up(tok[1]) != "BY") return refuse("expected: " + shape + ".");
    alias = up(tok[0]);
    by = up(tok[2]);
    for (std::size_t i = 3; i < tok.size(); ++i) {
        const std::string u = up(tok[i]);
        if (u == "PIE" || u == "BAR" || u == "LINE") {
            if (!kind.empty()) return refuse("give one of PIE, BAR or LINE.");
            kind = u;
        } else if (u == "COUNT") {
            measure = "COUNT";
        } else if (u == "SUM" || u == "AVG" || u == "MIN" || u == "MAX") {
            if (i + 1 >= tok.size()) return refuse(u + " needs a numeric field: " + u + " <field>.");
            measure = u;
            mfield = up(tok[++i]);
        } else if (u == "TOP") {
            if (i + 1 >= tok.size()) return refuse("TOP needs a number from 1 to 50.");
            char* end = nullptr;
            const long n = std::strtol(tok[++i].c_str(), &end, 10);
            if (!end || *end || n < 1 || n > 50) return refuse("TOP needs a number from 1 to 50.");
            top = static_cast<std::size_t>(n);
        } else if (u == "TEXT") {
            text_only = true;
        } else if (u == "TO") {
            if (i + 1 >= tok.size()) return refuse("TO needs a file name: ... TO <file.mmd>.");
            to_file = tok[++i];
        } else {
            return refuse("did not understand '" + tok[i] + "'; expected: " + shape + ".");
        }
    }
    if (kind.empty()) kind = "PIE";
    if (kind == "PIE" && measure != "COUNT" && measure != "SUM")
        return refuse("a pie shows parts of a whole, so it takes COUNT or SUM; use BAR or LINE for " + measure + ".");

    // ---- check the table and fields ------------------------------------------
    xbase::DbArea* area = open_area(alias);
    if (!area) return refuse("no open table with alias '" + tok[0] + "'.");
    const auto descs = cli::fielddisp::describe_fields(*area);
    auto field_type = [&](const std::string& f) -> char {
        for (const auto& d : descs) if (up(d.name) == f) return d.type;
        return '\0';
    };
    const char bt = field_type(by);
    if (!bt) return refuse(alias + " has no field " + by + ".");
    if (bt == 'M' || bt == 'G' || bt == 'W' || bt == 'P')
        return refuse(by + " is a memo or binary field; group by a field with short values.");
    if (!mfield.empty()) {
        const char mt = field_type(mfield);
        if (!mt) return refuse(alias + " has no field " + mfield + ".");
        if (!numeric_type(mt)) return refuse(measure + " needs a numeric field; " + mfield + " is type " + std::string(1, mt) + ".");
    }

    // ---- the numbers, from SQLSEL --------------------------------------------
    const std::string mexpr = measure == "COUNT" ? std::string("COUNT(*)") : measure + "(" + mfield + ")";
    const std::string sql = "SELECT " + by + ", " + mexpr + " AS VALUE FROM " + alias +
                            " GROUP BY " + by + " ORDER BY " + by;
    sqlsel::SelectContext ctx;
    ctx.resolve_table = [&](const std::string& name) -> xbase::DbArea* {
        return up(name) == alias ? area : nullptr;
    };
    // Only the BY field and the measure are selected, never a memo, so the
    // native text is used as it is; the identity decoder lets SQLSEL open a
    // table that has memo fields. The context puts the borrowed area's record
    // pointer back when the statement ends.
    ctx.decode_field = [](xbase::DbArea&, int, const std::string& native) { return native; };
    sqlsel::SelectResult res = sqlsel::execute_select(ctx, sql);
    std::string err;
    for (const auto& d : res.diagnostics) if (d.is_error()) { err = d.text; break; }
    if (!res.rows.ok || !err.empty()) {
        r.verdict = "FAILED";
        r.message = "SQLSEL refused the statement: " + (err.empty() ? std::string("no reason given") : err) + ".";
        cli::cmdout::print_line("SQLSEL: " + sql);
        return r;
    }

    std::vector<Point> pts;
    for (const auto& row : res.rows.rows) {
        if (row.values.size() < 2) continue;
        Point p;
        const bool lnull = dottalk::is_null_cell(row.cell_kind(0));
        p.label = lnull ? "(null)" : trim(row.values[0]);
        if (!lnull && p.label.empty()) p.label = "(blank)";
        p.value = dottalk::is_null_cell(row.cell_kind(1)) ? std::string("0") : trim(row.values[1]);
        if (p.value.empty()) p.value = "0";
        p.num = std::strtod(p.value.c_str(), nullptr);
        pts.push_back(p);
    }

    // Print the statement and every row before the chart (the check).
    cli::cmdout::print_line("SQLSEL: " + sql);
    {
        std::size_t w = by.size();
        for (const auto& p : pts) w = std::max(w, p.label.size());
        char buf[512];
        std::snprintf(buf, sizeof buf, "  %-*s  %s", static_cast<int>(w), by.c_str(), "VALUE");
        cli::cmdout::print_line(buf);
        for (const auto& p : pts) {
            std::snprintf(buf, sizeof buf, "  %-*s  %s", static_cast<int>(w), p.label.c_str(), p.value.c_str());
            cli::cmdout::print_line(buf);
        }
        cli::cmdout::print_line("  " + std::to_string(pts.size()) + " value(s)");
    }
    if (pts.empty()) return refuse(alias + " has no rows to chart.");
    if (kind == "PIE")
        for (const auto& p : pts)
            if (!(p.num > 0.0)) return refuse("a pie needs every value above zero (" + p.label + " is " + p.value + "); use BAR.");

    // ---- keep the largest TOP, fold or leave out the rest ---------------------
    const std::size_t all_n = pts.size();
    std::size_t left_out = 0;
    Point other;
    bool folded = false;
    if (pts.size() > top) {
        std::vector<std::size_t> idx(pts.size());
        for (std::size_t i = 0; i < idx.size(); ++i) idx[i] = i;
        std::stable_sort(idx.begin(), idx.end(), [&](std::size_t a, std::size_t b) { return pts[a].num > pts[b].num; });
        std::vector<bool> keep(pts.size(), false);
        for (std::size_t i = 0; i < top; ++i) keep[idx[i]] = true;
        std::vector<Point> kept;
        double rest = 0.0;
        int dec = 0;
        for (std::size_t i = 0; i < pts.size(); ++i) {
            if (keep[i]) { kept.push_back(pts[i]); continue; }
            rest += pts[i].num;
            dec = std::max(dec, decimals_of(pts[i].value));
            ++left_out;
        }
        pts.swap(kept);
        if (measure == "COUNT" || measure == "SUM") {
            folded = true;
            other.label = "Other (" + std::to_string(left_out) + " values)";
            other.num = rest;
            other.value = format_total(rest, dec);
        }
    }
    if (kind == "PIE")
        std::stable_sort(pts.begin(), pts.end(), [](const Point& a, const Point& b) { return a.num > b.num; });
    if (folded) pts.push_back(other);

    // ---- the Mermaid text ------------------------------------------------------
    const std::string what = measure == "COUNT" ? std::string("count") : mexpr;
    std::string title = alias + " by " + by + ": " + what;
    if (left_out && !folded) title += ", " + std::to_string(left_out) + " more values not shown";
    std::vector<std::string> lines;
    lines.push_back("%% AGENT MERMAID (agent objects A2): " + alias + " by " + by + ", " + mexpr +
                    "; numbers from: " + sql);
    if (kind == "PIE") {
        lines.push_back("pie showData");
        lines.push_back("    title " + title);
        for (const auto& p : pts) lines.push_back("    \"" + label_text(p.label) + "\" : " + p.value);
    } else {
        lines.push_back("xychart-beta");
        lines.push_back("    title \"" + label_text(title) + "\"");
        std::string xs, ys;
        for (std::size_t i = 0; i < pts.size(); ++i) {
            xs += (i ? ", \"" : "\"") + label_text(pts[i].label) + "\"";
            ys += (i ? ", " : "") + pts[i].value;
        }
        lines.push_back("    x-axis \"" + by + "\" [" + xs + "]");
        // A bar's length is its value, so bars start at zero (a cut axis makes
        // 2.71 look like a third of 3.12). Below zero, the axis starts at the
        // lowest value. A line is about change, so Mermaid picks its range.
        std::string range;
        if (kind == "BAR") {
            std::size_t lo = 0, hi = 0;
            for (std::size_t i = 1; i < pts.size(); ++i) {
                if (pts[i].num < pts[lo].num) lo = i;
                if (pts[i].num > pts[hi].num) hi = i;
            }
            const std::string low = pts[lo].num < 0.0 ? pts[lo].value : std::string("0");
            const std::string high = pts[hi].num > 0.0 ? pts[hi].value : std::string("0");
            if (low != high) range = " " + low + " --> " + high;
        }
        lines.push_back("    y-axis \"" + label_text(what == "count" ? std::string("COUNT(*)") : mexpr) + "\"" + range);
        lines.push_back(std::string("    ") + (kind == "BAR" ? "bar" : "line") + " [" + ys + "]");
    }

    // ---- where it goes ---------------------------------------------------------
    std::error_code ec;
    fs::path out;
    if (to_file.empty()) {
        std::string stem = alias + "_BY_" + by + "_" + kind;
        if (measure != "COUNT") stem += "_" + measure + "_" + mfield;
        out = home() / (stem + ".mmd");
    } else {
        out = fs::path(to_file);
        if (out.extension().empty()) out += ".mmd";
        if (!out.is_absolute()) out = home() / out;
        if (fs::exists(out, ec)) return refuse(out.filename().string() + " already exists; erase it or pick another name.");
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

    r.items = static_cast<long>(all_n);
    r.output = out.string();
    r.message = std::string(kind == "PIE" ? "pie" : (kind == "BAR" ? "bar chart" : "line chart")) + " of " +
                std::to_string(all_n) + " value(s) written to " + out.filename().string();
    cli::cmdout::print_line("AGENT MERMAID: " + r.message);
    if (!text_only) cli::cmdout::print_line("AGENT MERMAID: " + render_mermaid(out).note);
    return r;
}

} // namespace cli::agents
