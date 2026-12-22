// @dottalk.file v1
// subsystem: cli
// layer: command
// owns: 
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

// src/cli/cmd_continue.cpp
//
// CONTINUE
// CONTINUE FOR <expr>
//
// Continues search after the current record.
// If an order is active, traversal follows active order.
// Otherwise traversal is physical forward order.

// @dottalk.usage v1
// owner: DOT|CONTINUE
// command: CONTINUE
// category: navigation
// status: supported
// noargs: navigate
// effect: locate
// mutates: cursor continue-state
// usage-access: CONTINUE USAGE
// summary:
//   Continue a previous LOCATE search, or continue with an explicit FOR
//   predicate, following active order when present.
//
// usage:
//   CONTINUE
//   CONTINUE USAGE
//   CONTINUE FOR <expr>
//
// notes:
//   CONTINUE with no arguments reuses the active LOCATE/CONTINUE predicate.
//   CONTINUE FOR <expr> searches forward from the current record using the supplied predicate.
//   CONTINUE follows active order when one is present; otherwise it scans physical order.
//   A miss parks at end of file (RECCOUNT()+1, EOF() .T., FOUND() .F.), as in
//   dBASE/VFP (2026-12-08), so DO WHILE FOUND() and DO WHILE .NOT. EOF() loops end.
//   CONTINUE requires an open table except for CONTINUE USAGE.
//   CONTINUE mutates cursor/search state but does not mutate table data.
//
// risk:
//   mutates_cursor: yes when match found
//   mutates_continue_state: yes
//   mutates_table_data: no
//   requires_open_table: yes except usage
//
// related:
//   LOCATE
//   FIND
//   SEEK
//

#include <cctype>
#include <sstream>
#include <string>
#include <vector>

#include "xbase.hpp"
#include "cli/command_output.hpp"
#include "cli/expr/normalize_where.hpp"
#include "cli/order_iterator.hpp"
#include "cli/order_state.hpp"
#include "cli/settings.hpp"
#include "cli/scan_selector.hpp"
#include "help/helpdata_messages.hpp"

namespace locate_continue_bridge {
    void clear();
    void set(const std::string& where_text, bool use_dottalk);
    bool get(std::string& where_text, bool& use_dottalk);
}

namespace {

static std::string trim_copy(const std::string& s)
{
    const auto b = s.find_first_not_of(" \t\r\n");
    if (b == std::string::npos) return {};
    const auto e = s.find_last_not_of(" \t\r\n");
    return s.substr(b, e - b + 1);
}


static std::string continue_upper(std::string s)
{
    for (char& ch : s) ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
    return s;
}

static bool is_continue_usage_request(const std::string& raw)
{
    std::string t = continue_upper(trim_copy(raw));
    if (t.rfind("CONTINUE ", 0) == 0) {
        t = continue_upper(trim_copy(t.substr(9)));
    }
    return t == "USAGE" || t == "HELP" || t == "?";
}

static void print_continue_usage()
{
    cli::cmdout::print_message(dottalk::helpdata::MessageId::ContinueUsageText);
}

static bool parse_continue_args(std::istringstream& in,
                                std::string& where_text,
                                bool& use_expr)
{
    where_text.clear();
    use_expr = false;

    std::string rest;
    std::getline(in, rest);
    rest = trim_copy(rest);

    if (rest.empty()) {
        return true;
    }

    std::string upper = rest;
    for (char& c : upper) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));

    if (upper.rfind("FOR ", 0) != 0) {
        return false;
    }

    where_text = trim_copy(rest.substr(4));
    if (where_text.empty()) {
        return false;
    }

    use_expr = true;
    return true;
}

static bool eval_continue_match_current(xbase::DbArea& A,
                                        const std::string& where_text,
                                        bool use_expr)
{
    cli::scan::SelectionSpec spec{};
    spec.scan_mode = cli::scan::ScanMode::Current;

    // The predicate is evaluated exactly as LOCATE evaluated it: the bare
    // expression text. This branch used to prefix "FOR " whenever LOCATE had
    // stored a simple predicate, and eval_bool cannot read "FOR GPA > 3", so a
    // plain CONTINUE after LOCATE never matched anything (user-manual proof run
    // 2026-12-06). CONTINUE FOR <expr> worked because it took the other branch.
    (void)use_expr;
    if (!where_text.empty()) {
        spec.use_expr = true;
        spec.expr = where_text;
    }

    return cli::scan::match_current(A, spec);
}

static bool continue_ordered_shared(xbase::DbArea& A,
                                    int32_t start_rec,
                                    const std::string& where_text,
                                    bool use_expr,
                                    int32_t& found_recno)
{
    found_recno = 0;

    std::vector<uint64_t> recnos;
    cli::OrderIterSpec spec{};
    std::string err;

    if (!cli::order_collect_recnos_asc(A, recnos, &spec, &err)) {
        return false;
    }

    if (recnos.empty()) {
        return false;
    }

    auto find_pos = [&](int32_t rec) -> int {
        for (size_t i = 0; i < recnos.size(); ++i) {
            if (static_cast<int32_t>(recnos[i]) == rec) {
                return static_cast<int>(i);
            }
        }
        return -1;
    };

    const int pos = find_pos(start_rec);

    if (spec.ascending) {
        const size_t begin = (pos >= 0) ? static_cast<size_t>(pos + 1) : 0;

        for (size_t i = begin; i < recnos.size(); ++i) {
            const int32_t rn = static_cast<int32_t>(recnos[i]);
            if (rn <= 0 || rn > A.recCount()) continue;
            if (!A.gotoRec(rn)) continue;
            if (eval_continue_match_current(A, where_text, use_expr)) {
                found_recno = rn;
                return true;
            }
        }
    } else {
        if (pos >= 0) {
            for (size_t i = static_cast<size_t>(pos); i-- > 0;) {
                const int32_t rn = static_cast<int32_t>(recnos[i]);
                if (rn <= 0 || rn > A.recCount()) continue;
                if (!A.gotoRec(rn)) continue;
                if (eval_continue_match_current(A, where_text, use_expr)) {
                    found_recno = rn;
                    return true;
                }
            }
        }
    }

    return false;
}

static bool continue_physical_shared(xbase::DbArea& A,
                                     int32_t start_rec,
                                     const std::string& where_text,
                                     bool use_expr,
                                     int32_t& found_recno)
{
    found_recno = 0;

    for (int32_t rn = start_rec + 1; rn <= A.recCount(); ++rn) {
        if (!A.gotoRec(rn)) continue;
        if (eval_continue_match_current(A, where_text, use_expr)) {
            found_recno = rn;
            return true;
        }
    }

    return false;
}

} // namespace

void cmd_CONTINUE(xbase::DbArea& A, std::istringstream& in)
{
    if (is_continue_usage_request(in.str())) {
        print_continue_usage();
        return;
    }

    if (!A.isOpen()) {
        cli::cmdout::print_prefixed_message("CONTINUE",
            dottalk::helpdata::MessageId::NavNoFileOpenText);
        return;
    }

    if (A.recno() <= 0 || A.recCount() <= 0) {
        cli::cmdout::print_prefixed_message("CONTINUE",
            dottalk::helpdata::MessageId::NavFailedText);
        return;
    }

    std::string where_text;
    bool use_expr = false;

    if (!parse_continue_args(in, where_text, use_expr)) {
        print_continue_usage();
        return;
    }

    // CONTINUE FOR <expr> takes the same literal normalization LOCATE applies
    // (cmd_locate.cpp), so `CONTINUE FOR LNAME = ZEKE` reads as LOCATE would.
    if (use_expr && where_text.find('(') == std::string::npos) {
        where_text = normalize_unquoted_rhs_literals(A, where_text);
    }

    // Plain CONTINUE reuses the last successful LOCATE/CONTINUE predicate.
    if (!use_expr) {
        if (!locate_continue_bridge::get(where_text, use_expr)) {
            cli::cmdout::print_prefixed_message("CONTINUE",
                dottalk::helpdata::MessageId::ContinueNoActiveLocateText);
            return;
        }
    }

    const int32_t start_rec = A.recno();
    int32_t found_recno = 0;
    bool found = false;

    // SET OPTIMIZE REPORT (DQ-0212): one line after CONTINUE's own output.
    cli::scan::PlanLineAtExit plan_line(
        "CONTINUE",
        orderstate::hasOrder(A) ? "row-at-a-time in the active order, from the row after the last match"
                                : "row-at-a-time in physical order, from the row after the last match",
        [] { return std::string("condition checked per row as text (LOCATE and CONTINUE are not on the compiled path yet)"); });
    // Step 4a narrows LOCATE but not CONTINUE: a candidate list kept from the
    // LOCATE could miss a row changed since (a REPLACE inside the loop), and a
    // fresh probe on every CONTINUE costs more than the short walk to the
    // next match.
    plan_line.set_narrow("no index narrowing (CONTINUE walks on from the last match)");

    if (orderstate::hasOrder(A)) {
        found = continue_ordered_shared(A, start_rec, where_text, use_expr, found_recno);
    } else {
        found = continue_physical_shared(A, start_rec, where_text, use_expr, found_recno);
    }

    if (!found || found_recno <= 0) {
        // A miss parks on the end-of-file position (see cmd_LOCATE).
        (void)A.gotoEof();
        A.setFound(false);
        cli::cmdout::print_prefixed_message("CONTINUE",
            dottalk::helpdata::MessageId::ContinueNotFoundText);
        return;
    }

    if (!A.gotoRec(found_recno) || !A.readCurrent()) {
        cli::cmdout::print_prefixed_message("CONTINUE",
            dottalk::helpdata::MessageId::NavFailedText);
        return;
    }

    A.setFound(true);
    // Keep CONTINUE chain alive.
    locate_continue_bridge::set(where_text, use_expr);

    if (cli::Settings::instance().talk_on.load()) {
        cli::cmdout::print_message(
            dottalk::helpdata::MessageId::ContinueFoundAtText,
            {{"recno", std::to_string(A.recno())}});
    }
}
