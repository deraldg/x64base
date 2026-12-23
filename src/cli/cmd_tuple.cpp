// @dottalk.file v1
// subsystem: cli
// layer: command
// owns: 
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

// src/cli/cmd_tuple.cpp
// cmd_TUPLE delegates tuple assembly to the canonical builder (tuple_builder.*).
// Printing and CLI flags remain here; data truth lives in the builder.

// @dottalk.usage v1
// owner: DOT|TUPLE
// command: TUPLE
// category: tuple
// status: supported
// noargs: report
// effect: report
// mutates: relation-refresh-state cursor
// usage-access: TUPLE USAGE
// summary:
//   Build and print a tuple row from the canonical tuple builder using a tuple
//   field specification and optional output flags.
//
// usage:
//   TUPLE
//   TUPLE USAGE
//   TUPLE <spec>
//   TUPLE <spec> --HEADER
//   TUPLE <spec> --AREA-PREFIX
//   TUPLE <spec> --NO-ECHO
//   TUPLE <spec> --STRICT
//   TUPLE <spec> --HEADER-ONLY
//   TUPLE <spec> --VALUES-ONLY
//   TUPLE <spec> DEBUG
//   TUPLE <spec> --DEBUG
//   TUPLE <spec> --NULL <token>
//
// examples:
//   TUPLE
//   TUPLE LNAME,FNAME
//   TUPLE STUDENTS.LNAME,STUDENTS.FNAME
//   TUPLE * --HEADER
//   TUPLE * --VALUES-ONLY
//
// notes:
//   TUPLE with no arguments uses the default star spec.
//   TUPLE delegates tuple truth to tuple_builder.
//   TUPLE can print formatted output, raw unit-separated values, or both.
//   --HEADER prints a header row before values.
//   --AREA-PREFIX prefixes header columns with area context.
//   --NO-ECHO preserves legacy raw-only scripting behavior.
//   --VALUES-ONLY prints raw unit-separated values only.
//   DEBUG and --DEBUG print the raw unit-separated row before formatted output.
//   --STRICT asks the tuple builder to reject loose field matches.
//   TUPLE is read-only for table data.
//
// risk:
//   reads_current_workspace: yes
//   refreshes_relations: builder dependent
//   mutates_cursor: builder dependent
//   mutates_table_data: no
//
// related:
//   SMARTLIST
//   TUPVALIDATE
//   TUPTALK
//   ERSATZ
//

#include <algorithm>
#include <cctype>
#include <iostream>
#include <iterator>
#include <sstream>
#include <string>
#include <vector>

#include "textio.hpp"
#include "tuple_builder.hpp"
#include "tuple_types.hpp"
#include "xbase.hpp"
#include "cli/text_show.hpp"   // DQ-0243

namespace {
constexpr char US = '\x1F';

std::string trim(std::string s) {
    auto issp = [](unsigned char c) { return std::isspace(c) != 0; };
    s.erase(s.begin(), std::find_if(s.begin(), s.end(), [&](unsigned char c) { return !issp(c); }));
    s.erase(std::find_if(s.rbegin(), s.rend(), [&](unsigned char c) { return !issp(c); }).base(), s.end());
    return s;
}

std::string up(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    return s;
}

// Extracts and removes known flags from the spec (case-insensitive match against uppercase flag).
bool remove_flag_ci(std::string& s, const std::string& flag_upper) {
    std::string u = up(s);
    bool removed = false;

    for (;;) {
        const auto pos = u.find(flag_upper);
        if (pos == std::string::npos) break;

        const bool left_ok = (pos == 0) || std::isspace(static_cast<unsigned char>(u[pos - 1])) || u[pos - 1] == ',';
        const std::size_t end = pos + flag_upper.size();
        const bool right_ok = (end >= u.size()) || std::isspace(static_cast<unsigned char>(u[end])) || u[end] == ',';

        if (!left_ok || !right_ok) {
            u[pos] = '\x01';
            continue;
        }

        s.erase(pos, flag_upper.size());
        u.erase(pos, flag_upper.size());
        removed = true;
    }

    s = trim(s);

    // normalize whitespace
    std::string out;
    out.reserve(s.size());
    bool prev_space = false;
    for (char c : s) {
        if (std::isspace(static_cast<unsigned char>(c))) {
            if (!prev_space) out.push_back(' ');
            prev_space = true;
        } else {
            out.push_back(c);
            prev_space = false;
        }
    }
    s.swap(out);
    return removed;
}


void print_tuple_usage() {
    std::cout
        << "Usage:\n"
        << "  TUPLE\n"
        << "  TUPLE USAGE\n"
        << "  TUPLE <spec>\n"
        << "  TUPLE <spec> --HEADER\n"
        << "  TUPLE <spec> --AREA-PREFIX\n"
        << "  TUPLE <spec> --NO-ECHO\n"
        << "  TUPLE <spec> --STRICT\n"
        << "  TUPLE <spec> --HEADER-ONLY\n"
        << "  TUPLE <spec> --VALUES-ONLY\n"
        << "  TUPLE <spec> DEBUG\n"
        << "  TUPLE <spec> --DEBUG\n"
        << "  TUPLE <spec> --NULL <token>\n"
        << "Examples:\n"
        << "  TUPLE\n"
        << "  TUPLE LNAME,FNAME\n"
        << "  TUPLE * --HEADER\n"
        << "  TUPLE * --VALUES-ONLY\n";
}

bool is_tuple_usage_request(const std::string& raw) {
    std::string t = up(trim(raw));
    if (t.rfind("TUPLE ", 0) == 0) {
        t = up(trim(t.substr(6)));
    }
    return t == "USAGE" || t == "HELP" || t == "?";
}

std::string join_us(const std::vector<std::string>& vals) {
    std::string out;
    for (std::size_t i = 0; i < vals.size(); ++i) {
        if (i) out.push_back(US);
        out += vals[i];
    }
    return out;
}

std::string join_pretty(const std::vector<std::string>& vals, const std::string& null_token) {
    std::ostringstream oss;
    for (std::size_t i = 0; i < vals.size(); ++i) {
        if (i) oss << " | ";
        const std::string& v = vals[i];
        if (v.empty()) {
            if (!null_token.empty()) oss << null_token;
            else oss << "\"\"";
        } else {
            oss << v;
        }
    }
    return oss.str();
}

} // namespace

void cmd_TUPLE(xbase::DbArea& /*A*/, std::istringstream& args) {
    std::string spec{std::istreambuf_iterator<char>(args), std::istreambuf_iterator<char>()};
    spec = trim(spec);

    if (is_tuple_usage_request(spec)) {
        print_tuple_usage();
        return;
    }

    if (spec.empty()) spec = "*";

    bool want_header = false;
    bool header_area_prefix = false;
    bool want_echo = true;
    bool strict_fields = false;
    bool header_only = false;
    bool values_only = false;
    bool debug_raw = false;
    std::string null_token;

    {
        std::string s2 = spec;

        if (remove_flag_ci(s2, "--HEADER")) want_header = true;
        if (remove_flag_ci(s2, "--AREA-PREFIX")) header_area_prefix = true;
        if (remove_flag_ci(s2, "--NO-ECHO")) want_echo = false;
        if (remove_flag_ci(s2, "--STRICT")) strict_fields = true;
        if (remove_flag_ci(s2, "--HEADER-ONLY")) header_only = true;
        if (remove_flag_ci(s2, "--VALUES-ONLY")) values_only = true;

        // "DEBUG" or "--DEBUG" => print raw US-separated line as well.
        if (remove_flag_ci(s2, "DEBUG") || remove_flag_ci(s2, "--DEBUG")) debug_raw = true;

        // Very small parser for: --null TOKEN
        {
            std::string u = up(s2);
            const auto p = u.find("--NULL");
            if (p != std::string::npos) {
                s2.erase(p, 6);
                s2 = trim(s2);
                std::istringstream iss(s2);
                std::string tok;
                if (iss >> tok) null_token = tok;
            }
        }

        spec = trim(s2);
        if (spec.empty()) spec = "*";
    }

    dottalk::TupleBuildOptions opt;
    opt.want_header = false; // header printed here
    opt.header_area_prefix = header_area_prefix;
    opt.strict_fields = strict_fields;
    opt.null_token = null_token;

    // Header row (names)
    if (want_header && !values_only) {
        auto r = dottalk::build_tuple_from_spec(spec, opt);
        if (!r.ok) {
            std::cout << r.error << "\n";
            return;
        }

        std::vector<std::string> cols;
        cols.reserve(r.row.columns.size());
        for (const auto& c : r.row.columns) cols.push_back(c.name);

        const std::string raw_h = join_us(cols);
        const std::string pretty_h = join_pretty(cols, std::string{});

        if (debug_raw || values_only || !want_echo) {
            std::cout << raw_h << "\n";
        }
        if (want_echo && !values_only) {
            std::cout << pretty_h << "\n";
        }

        if (header_only) return;
    }

    if (header_only) return;

    // Value row
    auto r = dottalk::build_tuple_from_spec(spec, opt);
    if (!r.ok) {
        std::cout << r.error << "\n";
        return;
    }

    if (r.row.values.empty()) {
        std::cout << "(empty)\n";
        return;
    }

    // Shown as UTF-8, read in each column's own table's code page (DQ-0243).
    for (std::size_t i = 0; i < r.row.values.size() && i < r.row.columns.size(); ++i)
        r.row.values[i] = cli::shown_cell(r.row.columns[i], std::move(r.row.values[i]));

    const std::string raw = join_us(r.row.values);
    const std::string pretty = join_pretty(r.row.values, null_token);

    // New rule:
    //   default => formatted only
    //   DEBUG/--DEBUG => formatted + raw
    //   --VALUES-ONLY => raw only
    // Compatibility:
    //   --NO-ECHO => raw only (legacy scripting behavior)
    if (values_only || (!want_echo && !debug_raw)) {
        std::cout << raw << "\n";
        return;
    }

    if (debug_raw) std::cout << raw << "\n";
    std::cout << pretty << "\n";
}
