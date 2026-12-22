// @dottalk.file v1
// subsystem: cli
// layer: command
// owns: 
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

// src/cli/cmd_locate.cpp

// @dottalk.usage v1
// owner: DOT|LOCATE
// command: LOCATE
// category: navigation
// status: supported
// noargs: usage
// effect: locate
// mutates: cursor locate-state continue-state
// usage-access: LOCATE USAGE
// summary:
//   Locate the first record matching a predicate, using simple CDX fast-path
//   when possible and selector-backed scanning otherwise.
//
// usage:
//   LOCATE USAGE
//   LOCATE FOR <expr>
//   LOCATE <field> <op> <value>
//
// examples:
//   LOCATE FOR LNAME = Smith
//   LOCATE LNAME = Smith
//   LOCATE FOR BALANCE > 100
//
// notes:
//   LOCATE requires an open table except for LOCATE USAGE.
//   LOCATE with no predicate shows usage.
//   LOCATE clears previous LOCATE and CONTINUE bridge state before searching.
//   Simple predicates on the active CDX tag may use the CDX fast path.
//   Under SET OPTIMIZE ON in physical order, a self-maintaining tag may narrow
//   the rows tested to its candidates (same answer; SET OPTIMIZE REPORT shows it).
//   Complex predicates are evaluated through the selector and expression path.
//   LOCATE positions on the first matching record and sets FOUND() .T.
//   A miss parks at end of file (RECCOUNT()+1, EOF() .T., FOUND() .F.), as in
//   dBASE/VFP (2026-12-08); before, it went back to the starting record, so a
//   REPLACE after a miss overwrote that row. REPLACE now refuses at EOF.
//   LOCATE updates locate state and CONTINUE bridge state after a match.
//   LOCATE is read-only for table data but mutates cursor/search state.
//
// risk:
//   reads_table_records: yes
//   mutates_cursor: yes when match found
//   mutates_locate_state: yes
//   mutates_continue_state: yes
//   mutates_table_data: no
//   uses_index_fast_path: when simple predicate matches active CDX tag
//
// related:
//   CONTINUE
//   FIND
//   SEEK
//   COUNT
//   SET FILTER
//

#include <cctype>
#include <cstdlib>
#include <memory>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "xbase.hpp"
#include "xindex/index_manager.hpp"
#include "xindex/attach.hpp"
#include "textio.hpp"
#include "predicate_eval.hpp"
#include "xbase_field_getters.hpp"
#include "cli/order_state.hpp"
#include "cli/order_iterator.hpp"
#include "cli/scan_selector.hpp"
#include "cli/expr/normalize_where.hpp"
#include "cli/command_output.hpp"
#include "help/helpdata_messages.hpp"
#include "cli/expr/api.hpp"
#include "cli/expr/for_parser.hpp"
#include "cli/expr/glue_xbase.hpp"
#include "cli/expr/text_compare.hpp"

#include "locate_state.hpp"

namespace dottalk { namespace expr { struct CompileResult; } }
bool extract_for_clause(std::istringstream& iss, std::string& out);
dottalk::expr::CompileResult compile_where(const std::string& text);

// -----------------------------------------------------------------------------
// CONTINUE bridge
// -----------------------------------------------------------------------------

namespace locate_continue_bridge {
    static std::string g_where_text;
    static bool g_use_dottalk = false;
    static bool g_active = false;

    void clear() {
        g_where_text.clear();
        g_use_dottalk = false;
        g_active = false;
    }

    void set(const std::string& where_text, bool use_dottalk) {
        g_where_text = where_text;
        g_use_dottalk = use_dottalk;
        g_active = !g_where_text.empty();
    }

    bool get(std::string& where_text, bool& use_dottalk) {
        if (!g_active || g_where_text.empty()) return false;
        where_text = g_where_text;
        use_dottalk = g_use_dottalk;
        return true;
    }
}

// -----------------------------------------------------------------------------
// helpers
// -----------------------------------------------------------------------------

static std::string trim(std::string s) {
    auto issp = [](unsigned char c){ return std::isspace(c); };
    while (!s.empty() && issp(s.front())) s.erase(s.begin());
    while (!s.empty() && issp(s.back()))  s.pop_back();
    return s;
}

static std::string upper_copy(std::string s) {
    for (auto& c : s) c = static_cast<char>(std::toupper((unsigned char)c));
    return s;
}

static std::string unquote(std::string s) {
    s = trim(std::move(s));
    if (s.size() >= 2) {
        char q = s.front();
        if ((q == '"' || q == '\'') && s.back() == q) {
            s = s.substr(1, s.size() - 2);
        }
    }
    return s;
}

static bool looks_complex_where(const std::string& s) {
    std::string U = upper_copy(s);
    return U.find(" AND ") != std::string::npos ||
           U.find(" OR ")  != std::string::npos ||
           U.find('(')     != std::string::npos;
}

static bool expression_has_function_call(const std::string& expr) {
    const auto lp = expr.find('(');
    if (lp == std::string::npos) return false;

    const auto rp = expr.find(')', lp + 1);
    if (rp == std::string::npos) return false;

    return true;
}


static bool is_locate_usage_request(std::string raw)
{
    std::string t = upper_copy(trim(std::move(raw)));
    if (t.rfind("LOCATE ", 0) == 0) {
        t = upper_copy(trim(t.substr(7)));
    }
    return t == "USAGE" || t == "HELP" || t == "?";
}

static void print_locate_usage()
{
    cli::cmdout::print_message(dottalk::helpdata::MessageId::LocateUsageText);
}

// -----------------------------------------------------------------------------
// simple compare
// -----------------------------------------------------------------------------

struct SimpleCmp {
    bool ok{false};
    std::string field;
    std::string op;
    std::string value;
};

static SimpleCmp parse_simple_cmp(const std::string& text) {
    SimpleCmp out{};
    std::istringstream iss(text);

    if (!(iss >> out.field)) return out;
    if (!(iss >> out.op))    return out;

    std::string rest;
    std::getline(iss, rest);
    rest = trim(rest);
    if (rest.empty()) return out;

    out.ok = true;
    out.value = unquote(rest);
    return out;
}

static bool parse_number_like(const std::string& src, double& out) {
    std::string s = trim(src);
    if (s.empty()) return false;

    // Allow thousands separators in command-side numeric literals.
    std::string compact;
    compact.reserve(s.size());
    for (char ch : s) {
        if (ch != ',') compact.push_back(ch);
    }

    char* end = nullptr;
    out = std::strtod(compact.c_str(), &end);
    if (end == compact.c_str()) return false;
    while (*end) {
        if (!std::isspace(static_cast<unsigned char>(*end))) return false;
        ++end;
    }
    return true;
}

static int compare_scalar_values(std::string lhs, std::string rhs) {
    lhs = trim(std::move(lhs));
    rhs = trim(std::move(rhs));

    double ln = 0.0;
    double rn = 0.0;
    if (parse_number_like(lhs, ln) && parse_number_like(rhs, rn)) {
        if (ln < rn) return -1;
        if (ln > rn) return 1;
        return 0;
    }

    if (!predx::get_case_sensitive()) {
        lhs = upper_copy(lhs);
        rhs = upper_copy(rhs);
    }

    if (lhs < rhs) return -1;
    if (lhs > rhs) return 1;
    return 0;
}

static bool eval_simple_cmp_on_current(xbase::DbArea& A,
                                       const SimpleCmp& sc)
{
    const std::string lhs = xfg::getFieldAsString(A, sc.field);
    const std::string rhs = sc.value;
    const std::string op = upper_copy(trim(sc.op));

    const int cmp = compare_scalar_values(lhs, rhs);

    if (op == "=" || op == "==") return cmp == 0;
    if (op == "<>" || op == "!=" || op == "#") return cmp != 0;
    if (op == ">")  return cmp > 0;
    if (op == ">=") return cmp >= 0;
    if (op == "<")  return cmp < 0;
    if (op == "<=") return cmp <= 0;

    return false;
}

// -----------------------------------------------------------------------------
// selector
// -----------------------------------------------------------------------------

static bool selector_match_expr_current(xbase::DbArea& A,
                                        const std::string& expr)
{
    cli::scan::SelectionSpec spec{};
    spec.scan_mode = cli::scan::ScanMode::Current;
    spec.use_expr = !expr.empty();
    spec.expr = expr;
    return cli::scan::match_current(A, spec);
}

// -----------------------------------------------------------------------------
// CDX fast path
// -----------------------------------------------------------------------------

static bool try_locate_cdx_simple(xbase::DbArea& A,
                                  const std::string& where_text,
                                  int& found_recno)
{
#if !DOTTALK_HAS_XINDEX
    (void)A; (void)where_text;
    found_recno = 0;
    return false;
#else
    found_recno = 0;

    if (!orderstate::hasOrder(A) || !orderstate::isCdx(A)) return false;

    const SimpleCmp sc = parse_simple_cmp(where_text);
    if (!sc.ok) return false;

    if (xfg::resolve_field_index_std(A, sc.field) <= 0) return false;

    const std::string tagU = upper_copy(orderstate::activeTag(A));
    if (tagU != upper_copy(sc.field)) return false;

    auto& im = xindex::ensure_manager(A);
    auto cur = im.scan(xindex::Key{}, xindex::Key{});
    if (!cur) return false;

    xindex::Key k;
    xindex::RecNo r;

    bool ok = orderstate::isAscending(A) ? cur->first(k, r)
                                         : cur->last(k, r);

    while (ok) {
        int32_t rn = static_cast<int32_t>(r);

        if (rn > 0 && rn <= A.recCount()) {
            if (A.gotoRec(rn) && A.readCurrent()) {
                if (selector_match_expr_current(A, "") &&
                    eval_simple_cmp_on_current(A, sc))
                {
                    found_recno = rn;
                    return true;
                }
            }
        }

        ok = orderstate::isAscending(A) ? cur->next(k, r)
                                       : cur->prev(k, r);
    }

    return true;
#endif
}

// -----------------------------------------------------------------------------
// main
// -----------------------------------------------------------------------------

void cmd_LOCATE(xbase::DbArea& A, std::istringstream& iss)
{
    const std::string raw_args = iss.str();
    if (is_locate_usage_request(raw_args)) {
        print_locate_usage();
        return;
    }

    if (!A.isOpen()) {
        cli::cmdout::print_message(dottalk::helpdata::MessageId::NoOpenTable);
        return;
    }

    locate_state::clear();
    locate_continue_bridge::clear();

    std::string where_text;
    bool has_where = extract_for_clause(iss, where_text);

    if (!has_where) {
        std::ostringstream os;
        os << iss.rdbuf();
        where_text = trim(os.str());

        if (where_text.empty()) {
            print_locate_usage();
            return;
        }
    }

    // Normalize simple DotTalk++ predicates only.
    // Function predicates must pass through unchanged so the native
    // expression evaluator receives the real expression text:
    //     LEFT(LNAME,1) = "W"
    //     SOUNDEX(LNAME) = SOUNDEX("WHITE")
    //     UPPER(LNAME) = "WHITE"
    if (!expression_has_function_call(where_text)) {
        where_text = normalize_unquoted_rhs_literals(A, where_text);
    }

    const bool use_dottalk = looks_complex_where(where_text);

    // SET OPTIMIZE REPORT (DQ-0212): one line after LOCATE's own output. The
    // tag path below walks the active tag from its first key and tests each
    // row it reaches; it never seeks, so the report says so.
    cli::scan::PlanLineAtExit plan_line;

    // --- CDX fast path
    if (!use_dottalk) {
        int found_recno = 0;

        if (try_locate_cdx_simple(A, where_text, found_recno)) {
            plan_line = cli::scan::PlanLineAtExit(
                "LOCATE FOR",
                "walks the active tag " + orderstate::activeTag(A) +
                    " from its first key and tests each row it reaches (a walk, not a seek)",
                [] { return std::string("simple comparison checked per row"); });
            plan_line.set_narrow("no index narrowing (an index order is active)");
            if (found_recno > 0) {
                A.setFound(true);
                cli::cmdout::print_message(dottalk::helpdata::MessageId::LocateFoundText);
                locate_state::set_after_match(where_text, A.recno(), false);
                locate_continue_bridge::set(where_text, false);
            } else {
                // A miss parks on the end-of-file position (dBASE/VFP).
                (void)A.gotoEof();
                A.setFound(false);
                cli::cmdout::print_message(dottalk::helpdata::MessageId::LocateNotFoundText);
            }
            return;
        }
    }

    // --- fallback scan, in the ACTIVE ORDER when there is one.
    //
    // dBASE/VFP: LOCATE with no scope searches the whole table in the
    // controlling order and stops on the first match in that order. This scan
    // used to walk A.top()/A.skip(1), which is physical here, so with SET ORDER
    // TO TAG LNAME active it stopped on the first PHYSICAL match (user-manual
    // proof run 2026-12-06: recno 5 instead of 137). It now collects the order
    // the same way CONTINUE does (cmd_continue.cpp continue_ordered_shared), so
    // LOCATE and CONTINUE walk one sequence.
    const int32_t start_rec = A.recno();
    // Step 4a (DQ-0213, 2026-12-22 PT): under SET OPTIMIZE ON, in physical
    // order, a tag may propose the candidate rows (the rules of
    // collect_selected_recnos). They come in ascending record order and each
    // is tested in full below, so the first one that passes is the row the
    // whole-table walk would stop on.
    const cli::scan::IndexCandidates ic = cli::scan::index_candidates(A, where_text);
    plan_line = cli::scan::PlanLineAtExit(
        "LOCATE FOR",
        ic.used ? "reads only the candidates in record order, stops at the first match"
        : orderstate::hasOrder(A) ? "row-at-a-time in the active order, stops at the first match"
                                  : "row-at-a-time in physical order, stops at the first match",
        [] { return std::string("condition checked per row as text (LOCATE and CONTINUE are not on the compiled path yet)"); });
    plan_line.set_narrow(ic.narrow);
    std::vector<int32_t> sequence;
    if (ic.used) {
        sequence.reserve(ic.recnos.size());
        for (uint64_t rn : ic.recnos) sequence.push_back(static_cast<int32_t>(rn));
    } else if (orderstate::hasOrder(A)) {
        std::vector<uint64_t> recnos;
        cli::OrderIterSpec ospec{};
        std::string err;
        if (cli::order_collect_recnos_asc(A, recnos, &ospec, &err) && !recnos.empty()) {
            sequence.reserve(recnos.size());
            if (ospec.ascending) {
                for (uint64_t rn : recnos) sequence.push_back(static_cast<int32_t>(rn));
            } else {
                for (auto it = recnos.rbegin(); it != recnos.rend(); ++it)
                    sequence.push_back(static_cast<int32_t>(*it));
            }
        }
    }
    if (sequence.empty() && !ic.used) {
        for (int32_t rn = 1; rn <= A.recCount(); ++rn) sequence.push_back(rn);
    }

    for (int32_t rn : sequence) {
        if (rn <= 0 || rn > A.recCount()) continue;
        if (!A.gotoRec(rn)) continue;
        if (selector_match_expr_current(A, where_text)) {
            A.setFound(true);
            cli::cmdout::print_message(dottalk::helpdata::MessageId::LocateFoundText);
            locate_state::set_after_match(where_text, A.recno(), use_dottalk);
            locate_continue_bridge::set(where_text, use_dottalk);
            return;
        }
    }

    // A miss parks on the end-of-file position, as dBASE/VFP do: EOF() is .T.,
    // FOUND() .F., RECNO() is RECCOUNT()+1. It used to restore the start
    // record, so a DO WHILE FOUND() / .NOT. EOF() loop could not end and a
    // following REPLACE wrote the record the search started on (2026-12-09).
    (void)start_rec;
    (void)A.gotoEof();
    A.setFound(false);
    cli::cmdout::print_message(dottalk::helpdata::MessageId::LocateNotFoundText);
}
