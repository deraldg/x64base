// @dottalk.file v1
// subsystem: cli
// layer: command
// owns: 
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

// src/cli/cmd_list.cpp
//
// @dottalk.usage v1
// owner: DOT|LIST
// command: LIST
// category: report
// status: supported
// noargs: report
// effect: report
// mutates: cursor
// usage-access: LIST USAGE
// summary:
//   Display rows from the current work area using classic LIST-style output,
//   honoring active order/index state and optional filtering modes.
//
// usage:
//   LIST
//   LIST USAGE
//   LIST TOP
//   LIST BOTTOM
//   LIST ALL
//   LIST <limit>
//   LIST NEXT <n> [FOR <predicate>]
//   LIST REST [FOR <predicate>]
//   LIST DELETED
//   LIST FOR <predicate>
//   LIST TOP <limit>
//   LIST BOTTOM <limit>
//   LIST [<scope>] FIELDS <field>[,<field>...] [FOR <predicate>]
//   LIST [<scope>] <field>[,<field>...] [FOR <predicate>]
//   LIST STATUS
//
// notes:
//   A NULL cell prints as `.NULL.` -- the token Visual FoxPro prints -- and a
//     nullable column is widened to at least six characters so the marker is
//     never truncated into something that reads as data. Only VFP-flavour tables
//     carrying a `_NullFlags` column can hold a null, so no other table's column
//     widths change.
//   Under TABLE buffering a PENDING value outranks the physical null: a cell that
//     is null on disk but carries a buffered edit shows the EDIT, because this
//     view is what COMMIT would produce.
//   ISNULL(<field>) tests for a null in a FOR predicate: LIST FOR ISNULL(VNAME).
//     Its argument must be a bare field name -- ISNULL("x") and ISNULL(1+2) are
//     refused, because only a stored cell has a null bit and evaluating the
//     argument would erase the very distinction being asked about (a null field
//     and a blank field both evaluate to the empty string).
//   ISNULL on a field that CANNOT be null answers .F. rather than erroring: that
//     is the true answer. An unknown field name is an error, as it is anywhere.
//   LIST requires an open table except for LIST USAGE.
//   LIST with no arguments displays from the current cursor position.
//   LIST ALL starts at the top and removes the default output limit.
//   LIST NEXT <n> visits n records from the current one, in the active order,
//     and prints those that pass FOR (dBASE/VFP scope); no default limit.
//   LIST REST lists from the current record to the end; no default limit.
//   TOP and BOTTOM move to an endpoint before listing.
//   DELETED selects deleted records using physical traversal.
//   FOR applies an expression predicate after normalization. FOR takes the rest
//     of the line, so it comes last.
//   FIELDS <list> prints only those fields, in the order given; the FIELDS word
//     may be left out (dBASE: LIST ALL NAME, AGE). An unknown field refuses.
//   A word LIST does not recognise REFUSES (it used to be dropped together with
//     the rest of the line, FOR included). WHILE is refused until it is built.
//   LIST STATUS is the same as STATUS.
//   Active order/index state is honored when possible; LIST falls back to physical order with a note.
//   LIST is read-only for table data and restores cursor position best-effort.
//
// risk:
//   reads_table_records: yes
//   mutates_cursor: temporary during scan
//   cursor_restore: best effort
//   mutates_table_data: no
//   uses_table_buffer_overlay: when TABLE buffer is available
//
// related:
//   SMARTLIST
//   SET ORDER
//   SET INDEX
//   COUNT
//   LOCATE
//
#include "workarea_util.hpp"
#include "xbase.hpp"
#include "textio.hpp"
#include "filters/filter_registry.hpp"
#include "cli/expr/api.hpp"
#include "cli/expr/value_eval.hpp"   // unknown_name_for_area
#include "cli/expr/ast.hpp"
#include "cli/expr/glue_xbase.hpp"
#include "cli/expr/parse_utils.hpp"
#include "cli/expr/line_parse_utils.hpp"
#include "value_normalize.hpp"
#include "cli/order_state.hpp"
#include "cli/order_iterator.hpp"
#include "cli/nav_move.hpp"
#include "cli/expr/normalize_where.hpp"
#include "workareas.hpp"
#include "workspace/workarea_utils.hpp"
#include "../xbase/cursor_hook.hpp"
#include "cursor_status.hpp"

// Shared SMARTLIST helpers reused here where appropriate.
// LIST keeps its own navigation / summary / cursor-report behavior.
#include "cli/smartlist_query.hpp"
#include "cli/smartlist_output.hpp"
#include "cli/table_object.hpp"
#include "cli/table_state.hpp"

#include <iostream>
#include <iomanip>
#include <string>
#include <cctype>
#include <algorithm>
#include <sstream>
#include <vector>
#include <cstdlib>
#include <cstdint>
#include <type_traits>
#include <utility>
#include <memory>

extern "C" xbase::XBaseEngine* shell_engine();
void cmd_STATUS(xbase::DbArea&, std::istringstream&);

namespace {

struct CursorRestore {
    xbase::DbArea* a{nullptr};
    int32_t saved{0};
    bool active{false};

    explicit CursorRestore(xbase::DbArea& area) : a(&area) {
        saved = area.recno();
        active = (saved >= 1 && saved <= area.recCount());
    }

    void cancel() noexcept { active = false; }

    ~CursorRestore() {
        if (!active || !a) return;
        try {
            a->gotoRec(saved);
            a->readCurrent();
        } catch (...) {
            // best-effort
        }
    }
};

enum class DelFilter {
    Any,
    OnlyDeleted,
    OnlyAlive
};

enum class StartPos {
    Here,
    Top,
    Bottom
};

struct Options {
    bool all{false};
    int  limit{20};
    // NEXT <n> scope (dBASE/VFP): examine at most n records, starting at the
    // current one, in the active order. -1 means no NEXT clause.
    int  next_n{-1};
    // REST scope: from the current record to the end, no default limit.
    bool rest{false};
    bool next_bad{false};
    StartPos start{StartPos::Here};

    DelFilter del{DelFilter::Any};

    bool haveCompiledFor{false};
    std::string forExpr;

    // LIST FIELDS <f1>,<f2>,... (2026-12-15 PT): names as typed; resolved to
    // 1-based field numbers in cmd_LIST, where the area is known.
    bool fields_given{false};
    bool fields_implicit{false};   // dBASE form: LIST NAME, AGE (no FIELDS word)
    std::vector<std::string> fields;
    std::vector<int> field_cols;

    // The first word the parser did not recognise. LIST refuses on it: before
    // 2026-12-15 it was dropped together with everything after it, FOR
    // included, so `LIST FIELDS A FOR B = 1` listed every row.
    std::string bad_token;
    std::string bad_reason;
};

static inline std::string upper_copy(std::string s) {
    for (char& c : s) {
        c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    }
    return s;
}

static int resolve_area_index(xbase::DbArea& a) {
    // AIF-120 I1.1 sweep completed 2026-08-22 (AIF-078 GUI design sec 8, O5).
    // This was a MAX_AREA pointer-identity scan. The engine stamps the same
    // number into DbArea::_engine_slot once at construction, so the scan
    // recovered a value the area already carried. Body only -- the signature
    // and every call site are unchanged, which is how I1.1 did it.
    return cli::slot_of_area(&a);
}

static void print_list_row(xbase::DbArea& area,
                           dottalk::table::Table* table_view,
                           int32_t rn,
                           int recw,
                           const std::vector<int>* cols)
{
    if (table_view) {
        try {
            const bool physical_deleted = area.isDeleted();
            dottalk::table::Row row = table_view->snapshot_view(static_cast<int>(rn));
            // The overlay is passed through so the row printer can tell a
            // PENDING buffered value from a physical NULL. Without it the
            // printer would paint `.NULL.` over an edit that is about to
            // replace it -- reporting the opposite of what COMMIT will do.
            const dottalk::table::Overlay ov =
                table_view->overlay_for(static_cast<int>(rn));
            cli::smartlist::print_row(area, row, recw, physical_deleted, &ov, cols);
            return;
        } catch (...) {
            // LIST is a developer tool; if the overlay path is unavailable,
            // fall back to the physical DbArea row rather than abort output.
        }
    }

    cli::smartlist::print_row(area, recw, cols);
}

static void print_list_usage()
{
    std::cout << "Usage:\n"
              << "  LIST\n"
              << "  LIST USAGE\n"
              << "  LIST TOP [ALL|<limit>|DELETED] [FOR <predicate>]\n"
              << "  LIST BOTTOM [ALL|<limit>|DELETED] [FOR <predicate>]\n"
              << "  LIST ALL [FOR <predicate>]\n"
              << "  LIST <limit> [FOR <predicate>]\n"
              << "  LIST NEXT <n> [FOR <predicate>]\n"
              << "  LIST REST [FOR <predicate>]\n"
              << "  LIST [<scope>] FIELDS <field>[,<field>...] [FOR <predicate>]\n"
              << "  LIST [<scope>] <field>[,<field>...] [FOR <predicate>]\n"
              << "  LIST STATUS              (same as STATUS)\n"
              << "  LIST DELETED\n"
              << "  LIST FOR <predicate>\n"
              << "\n"
              << "Notes:\n"
              << "  LIST honors active order/index state when possible.\n"
              << "  LIST falls back to physical order with a note if ordered traversal is unavailable.\n"
              << "  LIST is read-only for table data and restores cursor position best-effort.\n";
}

// Reads the comma-separated list after FIELDS. A list may be written with or
// without spaces around the commas (`A,B`, `A, B`, `A ,B`), so words are joined
// while a comma links them; the first word not linked by a comma ends the list.
static void parse_field_list(std::istringstream& iss, Options& o) {
    std::string text;
    std::string tok;
    for (;;) {
        const auto save = iss.tellg();
        if (!(iss >> tok)) { iss.clear(); break; }
        const bool linked = text.empty() || text.back() == ',' || tok.front() == ',';
        if (!linked) { iss.clear(); iss.seekg(save); break; }
        text += tok;
    }
    o.fields_given = true;
    std::string cur;
    for (char c : text + ",") {
        if (c == ',') {
            if (!cur.empty()) o.fields.push_back(cur);
            cur.clear();
        } else {
            cur.push_back(c);
        }
    }
}

// Clauses may come in any order before FOR, which ends the line:
//   [TOP|BOTTOM] [ALL | DELETED | <limit> | NEXT <n> | REST] [FIELDS <list>] [FOR <pred>]
// Anything else is recorded in bad_token and REFUSED by cmd_LIST: a word that
// is skipped takes the rest of the line with it, and "every row" is not a safe
// answer to a question that was only half read.
static Options parse_opts(std::istringstream& iss) {
    Options o{};

    std::string tok;
    for (;;) {
        const auto tok_start = iss.tellg();
        if (!(iss >> tok)) break;
        if (textio::ieq(tok, "TOP")) {
            o.start = StartPos::Top;
        } else if (textio::ieq(tok, "BOTTOM")) {
            o.start = StartPos::Bottom;
        } else if (textio::ieq(tok, "ALL")) {
            o.all = true;
        } else if (textio::ieq(tok, "DELETED")) {
            o.del = DelFilter::OnlyDeleted;
        } else if (is_uint(tok)) {
            o.limit = std::max(0, std::stoi(tok));
        } else if (textio::ieq(tok, "NEXT")) {
            // LIST NEXT <n>. Before 2026-12-06 NEXT fell through to the FOR
            // probe below, was not FOR, and was silently dropped, so LIST NEXT 5
            // printed the default 20 rows (user-manual proof run).
            std::string n;
            if (iss >> n && is_uint(n)) {
                o.next_n = std::max(0, std::stoi(n));
            } else {
                o.next_bad = true;   // refused in cmd_LIST, never "every row"
                return o;
            }
        } else if (textio::ieq(tok, "REST")) {
            o.rest = true;
        } else if (textio::ieq(tok, "FIELDS")) {
            parse_field_list(iss, o);
            if (o.fields.empty()) {
                o.bad_token = tok;
                o.bad_reason = "FIELDS needs a field list, as in LIST FIELDS LNAME,FNAME";
                return o;
            }
        } else if (textio::ieq(tok, "FOR")) {
            std::string rest_of_line;
            std::getline(iss, rest_of_line);
            const std::string expr = textio::trim(rest_of_line);
            const std::string ua = upper_copy(expr);

            if (ua == "DELETED") {
                o.del = DelFilter::OnlyDeleted;
                return o;
            }
            if (ua == "!DELETED" || ua == "~DELETED") {
                o.del = DelFilter::OnlyAlive;
                return o;
            }

            const std::string cleaned = textio::trim(strip_line_comments(expr));
            if (!cleaned.empty()) {
                o.haveCompiledFor = true;
                o.forExpr = cleaned;
            } else {
                o.bad_token = tok;
                o.bad_reason = "FOR needs a predicate";
            }
            return o;
        } else if (tok.rfind("&&", 0) == 0) {
            break;   // inline comment: the rest of the line is not LIST's
        } else if (textio::ieq(tok, "WHILE")) {
            o.bad_token = tok;
            o.bad_reason = "WHILE is not supported yet; use FOR";
            return o;
        } else if (!o.fields_given) {
            // dBASE III / FoxPro also take the field list without the FIELDS
            // keyword: LIST ALL RID, AMT. cmd_LIST checks every name against
            // the table and refuses the word if it is not a field.
            iss.clear();
            iss.seekg(tok_start);
            parse_field_list(iss, o);
            o.fields_implicit = true;
        } else {
            o.bad_token = tok;
            o.bad_reason = "unrecognized word";
            return o;
        }
    }
    return o;
}

// True when a scope clause (ALL, REST, NEXT n) replaces the default limit.
static bool scope_lifts_limit(const Options& o) {
    return o.all || o.rest || o.next_n >= 0;
}

// NEXT <n> counts the records the scope VISITS, not the rows FOR selects, as
// in dBASE/VFP: LIST NEXT 5 FOR GPA > 3 looks at five records and prints the
// matching ones. A record hidden by SET FILTER or SET DELETED is not visited,
// so visibility is tested with the FOR clause removed.
struct NextScope {
    const Options& opt;
    cli::smartlist::QuerySpec vis;
    int visited{0};

    NextScope(const Options& o, const cli::smartlist::QuerySpec& q) : opt(o), vis(q) {
        vis.expr_prog.reset();
    }
    // Call on a positioned, read record. false: the scope is used up, stop.
    // A record the scope does not visit returns true without counting; the
    // caller's own filter test then skips it.
    bool admit(xbase::DbArea& a) {
        if (opt.next_n < 0) return true;
        if (!cli::smartlist::pass_all_filters(a, vis)) return true;
        if (visited >= opt.next_n) return false;
        ++visited;
        return true;
    }
};

static cli::smartlist::QuerySpec make_query_spec(
    const Options& opt,
    const std::shared_ptr<dottalk::expr::Expr>& prog)
{
    cli::smartlist::QuerySpec spec{};
    spec.all = opt.all;
    spec.limit = opt.limit;
    spec.debug = false;
    spec.expr_prog = prog;

    switch (opt.del) {
        case DelFilter::OnlyDeleted:
            spec.del = cli::smartlist::DelFilter::OnlyDeleted;
            break;
        case DelFilter::OnlyAlive:
            spec.del = cli::smartlist::DelFilter::OnlyAlive;
            break;
        case DelFilter::Any:
        default:
            spec.del = cli::smartlist::DelFilter::Any;
            break;
    }

    return spec;
}

static std::int64_t compute_physical_logical_row(xbase::DbArea& a,
                                                 int32_t physical_recno,
                                                 const cli::smartlist::QuerySpec& qspec)
{
    if (physical_recno < 1 || physical_recno > a.recCount()) return 0;

    xbase::cursor_hook::Guard suppress_cursor;
    std::int64_t logical_row = 0;

    for (int32_t rn = 1; rn <= physical_recno; ++rn) {
        if (!a.gotoRec(rn) || !a.readCurrent()) continue;
        if (!cli::smartlist::pass_all_filters(a, qspec)) continue;
        ++logical_row;
    }
    return logical_row;
}

static std::int64_t compute_ordered_logical_row(xbase::DbArea& a,
                                                const std::vector<uint64_t>& recnos_asc,
                                                const cli::OrderIterSpec& spec,
                                                int32_t physical_recno,
                                                const cli::smartlist::QuerySpec& qspec)
{
    if (physical_recno < 1 || physical_recno > a.recCount()) return 0;

    xbase::cursor_hook::Guard suppress_cursor;
    std::int64_t logical_row = 0;

    if (spec.ascending) {
        for (uint64_t rn64 : recnos_asc) {
            const int32_t rn = static_cast<int32_t>(rn64);
            if (!a.gotoRec(rn) || !a.readCurrent()) continue;
            if (!cli::smartlist::pass_all_filters(a, qspec)) continue;
            ++logical_row;
            if (rn == physical_recno) return logical_row;
        }
    } else {
        for (auto it = recnos_asc.rbegin(); it != recnos_asc.rend(); ++it) {
            const int32_t rn = static_cast<int32_t>(*it);
            if (!a.gotoRec(rn) || !a.readCurrent()) continue;
            if (!cli::smartlist::pass_all_filters(a, qspec)) continue;
            ++logical_row;
            if (rn == physical_recno) return logical_row;
        }
    }

    return 0;
}

static const char* backend_name(const cli::OrderIterSpec& spec) {
    switch (spec.backend) {
        case cli::OrderBackend::Natural: return "natural";
        case cli::OrderBackend::Inx:     return "inx";
        case cli::OrderBackend::Cnx:     return "cnx";
        case cli::OrderBackend::Cdx:
            return (spec.cdx_mode == cli::CdxExecMode::Lmdb) ? "cdx(lmdb)" : "cdx(fallback)";
        case cli::OrderBackend::Isx:     return "isx";
        case cli::OrderBackend::Csx:     return "csx";
        default:                         return "ordered";
    }
}

static void print_order_banner(const cli::OrderIterSpec& spec) {
    if (spec.backend == cli::OrderBackend::Natural) return;

    std::cout << "; ORDER: file '" << spec.container_path << "'";
    if (!spec.tag.empty()) {
        std::cout << "  TAG '" << upper_copy(spec.tag) << "'";
    }
    if (spec.backend == cli::OrderBackend::Cdx) {
        std::cout << "  MODE " << ((spec.cdx_mode == cli::CdxExecMode::Lmdb) ? "LMDB" : "FALLBACK");
    }
    std::cout << "  " << (spec.ascending ? "ASC" : "DESC") << "\n";
}

static void print_cursor_line(xbase::DbArea& a, const char* reason) {
    const std::size_t cur = workareas::current_slot();
    const int area_first = 0;
    const int area_last =
        workareas::count() > 0 ? static_cast<int>(workareas::count() - 1) : 0;

    auto snap = xbase::cursor_status::build_snapshot(
        a,
        reason,
        area_first,
        area_last
    );
    snap.area_index = static_cast<int>(cur);

    std::cout << xbase::cursor_status::format_cursor_line(snap) << "\n";
}

static void print_summary(xbase::DbArea& a,
                          int printed,
                          const Options& opt,
                          const cli::OrderIterSpec& spec,
                          const cli::smartlist::QuerySpec& qspec)
{
    const int32_t physical =
        (a.recno() >= 1 && a.recno() <= a.recCount()) ? a.recno() : 0;

    std::int64_t logical = 0;

    if (spec.backend == cli::OrderBackend::Natural) {
        logical = compute_physical_logical_row(a, physical, qspec);
    } else {
        std::vector<uint64_t> recnos_asc;
        cli::OrderIterSpec tmp_spec{};
        std::string err;

        if (cli::order_collect_recnos_asc(a, recnos_asc, &tmp_spec, &err) && !recnos_asc.empty()) {
            logical = compute_ordered_logical_row(a, recnos_asc, tmp_spec, physical, qspec);
        }
    }

    (void)logical; // cursor_status will compute/report using area state

    if (spec.backend == cli::OrderBackend::Natural) {
        if (opt.next_n >= 0) {
            std::cout << printed << " record(s) listed (NEXT " << opt.next_n << ").\n";
        } else if (!scope_lifts_limit(opt)) {
            std::cout << printed << " record(s) listed (limit " << opt.limit
                      << "). Use LIST ALL to show more.\n";
        } else {
            std::cout << printed << " record(s) listed.\n";
        }
        print_cursor_line(a, "LIST");
        return;
    }

    std::cout << printed << " " << backend_name(spec) << " indexed record(s)";
    if (!spec.tag.empty()) {
        std::cout << " (tag=" << upper_copy(spec.tag) << ")";
    }
    if (opt.next_n >= 0) {
        std::cout << " listed (NEXT " << opt.next_n << ").\n";
    } else if (!scope_lifts_limit(opt)) {
        std::cout << " listed (limit " << opt.limit << "). Use LIST ALL to show more.\n";
    } else {
        std::cout << " listed.\n";
    }
    print_cursor_line(a, "LIST");
}

static bool list_from_recnos(xbase::DbArea& a,
                             const std::vector<uint64_t>& recnos_asc,
                             const cli::OrderIterSpec& spec,
                             const Options& opt,
                             const cli::smartlist::QuerySpec& qspec,
                             int recw,
                             int32_t start_rn,
                             dottalk::table::Table* table_view)
{
    xbase::cursor_hook::Guard suppress_cursor;

    int printed = 0;
    bool started = (start_rn == 0);
    NextScope scope(opt, qspec);

    if (spec.ascending) {
        for (uint64_t rn : recnos_asc) {
            if (!started) {
                if (static_cast<int32_t>(rn) != start_rn) continue;
                started = true;
            }
            if (!a.gotoRec(static_cast<int32_t>(rn)) || !a.readCurrent()) continue;
            if (!scope.admit(a)) break;
            if (!cli::smartlist::pass_all_filters(a, qspec)) continue;
            print_list_row(a, table_view, static_cast<int32_t>(rn), recw,
                           opt.field_cols.empty() ? nullptr : &opt.field_cols);
            ++printed;
            if (!scope_lifts_limit(opt) && opt.limit > 0 && printed >= opt.limit) break;
        }
    } else {
        for (auto it = recnos_asc.rbegin(); it != recnos_asc.rend(); ++it) {
            const uint64_t rn = *it;
            if (!started) {
                if (static_cast<int32_t>(rn) != start_rn) continue;
                started = true;
            }
            if (!a.gotoRec(static_cast<int32_t>(rn)) || !a.readCurrent()) continue;
            if (!scope.admit(a)) break;
            if (!cli::smartlist::pass_all_filters(a, qspec)) continue;
            print_list_row(a, table_view, static_cast<int32_t>(rn), recw,
                           opt.field_cols.empty() ? nullptr : &opt.field_cols);
            ++printed;
            if (!scope_lifts_limit(opt) && opt.limit > 0 && printed >= opt.limit) break;
        }
    }

    print_summary(a, printed, opt, spec, qspec);
    return true;
}

} // namespace

void cmd_LIST(xbase::DbArea& a, std::istringstream& iss) {
    CursorRestore _restore_(a);

    const std::streampos arg_start = iss.tellg();
    std::string first_arg;
    if (iss >> first_arg) {
        if (textio::ieq(first_arg, "USAGE") ||
            textio::ieq(first_arg, "HELP") ||
            first_arg == "/?" || first_arg == "?") {
            print_list_usage();
            return;
        }
        iss.clear();
        if (arg_start != std::streampos(-1)) {
            iss.seekg(arg_start);
        }
    } else {
        iss.clear();
        if (arg_start != std::streampos(-1)) {
            iss.seekg(arg_start);
        }
    }

    // LIST STATUS is the dBASE/FoxPro spelling of STATUS. Before 2026-12-15 the
    // word was dropped and LIST printed records instead.
    {
        const auto probe = iss.tellg();
        std::string w1, w2;
        if (iss >> w1 && textio::ieq(w1, "STATUS") && !(iss >> w2)) {
            std::istringstream none;
            cmd_STATUS(a, none);
            return;
        }
        iss.clear();
        iss.seekg(probe);
    }

    if (!a.isOpen()) {
        std::cout << "No table open.\n";
        return;
    }

    Options opt = parse_opts(iss);
    if (opt.next_bad) {
        std::cout << "LIST: NEXT needs a record count, as in LIST NEXT 5.\n";
        return;
    }
    if (!opt.bad_token.empty()) {
        std::cout << "LIST: " << opt.bad_reason << ": '" << opt.bad_token
                  << "' - refusing. See LIST USAGE.\n";
        return;
    }
    for (const std::string& name : opt.fields) {
        int idx = 0;
        const auto& defs = a.fields();
        for (std::size_t i = 0; i < defs.size(); ++i) {
            if (textio::ieq(defs[i].name, name)) { idx = static_cast<int>(i) + 1; break; }
        }
        if (idx <= 0) {
            if (opt.fields_implicit) {
                std::cout << "LIST: unrecognized word: '" << name
                          << "' (not a LIST clause or a field of this table) - refusing. See LIST USAGE.\n";
            } else {
                std::cout << "LIST FIELDS: unknown field '" << name << "' - refusing.\n";
            }
            return;
        }
        opt.field_cols.push_back(idx);
    }
    const std::vector<int>* cols = opt.field_cols.empty() ? nullptr : &opt.field_cols;

    std::shared_ptr<dottalk::expr::Expr> _prog;
    if (opt.haveCompiledFor) {
        std::string norm = normalize_unquoted_rhs_literals(a, opt.forExpr);
        auto cr = dottalk::expr::compile_where(norm);
        if (cr) {
            // Unknown-name fix C (2026-12-12): a name the table does not have
            // refuses before any row, as an unparseable FOR does below.
            if (const auto unknown = dottalk::expr::unknown_name_for_area(a, cr.program.get())) {
                std::cout << "; LIST FOR error: unknown field '" << *unknown << "' - refusing.\n";
                return;
            }
            _prog = std::shared_ptr<dottalk::expr::Expr>(std::move(cr.program));
        } else {
            // R3: failure travels in the return value -- and until 2026-08-27
            // this branch RECEIVED the refusal, printed it, and then listed
            // EVERY ROW. It announced that it could not answer the question
            // asked, and then answered a different one, which is worse than
            // silence because the output looks like a result set.
            //
            // compile_where is the ONE funnel AIF-074 ED-01b built precisely so
            // a partly-parsed predicate could not be evaluated as though it were
            // whole. Discarding its verdict here reopened that class one level
            // up, at the consumer.
            //
            // Now LIST REFUSES. An unparseable FOR produces no rows, because
            // "every row" is not a conservative answer to a filter nobody could
            // compile -- it is the least conservative answer available.
            std::cout << "; LIST FOR error: " << cr.error << " - refusing.\n";
            return;
        }
    }

    cli::smartlist::QuerySpec qspec = make_query_spec(opt, _prog);

    const int32_t total = a.recCount();
    if (total <= 0) {
        std::cout << "(empty)\n";
        return;
    }

    bool nav_ok = true;
    switch (opt.start) {
        case StartPos::Top:
            nav_ok = cli::nav::go_endpoint(a, cli::nav::Endpoint::Top, "LIST");
            break;
        case StartPos::Bottom:
            nav_ok = cli::nav::go_endpoint(a, cli::nav::Endpoint::Bottom, "LIST");
            break;
        case StartPos::Here:
        default:
            if (opt.all) nav_ok = a.top();
            else if (a.recno() <= 0) nav_ok = a.top();
            break;
    }
    if (!nav_ok) return;

    const int recw = cli::smartlist::recno_width(a);
    cli::smartlist::print_header(a, recw, cols);

    xbase::XBaseEngine* eng = shell_engine();
    const int area0 = resolve_area_index(a);
    std::unique_ptr<dottalk::table::Table> table_view;

    if (eng && area0 >= 0) {
        try {
            table_view = std::make_unique<dottalk::table::Table>(*eng, area0);
        } catch (...) {
            table_view.reset();
        }
    }

    // Explicit LIST DELETED must use physical traversal.
    // Active order/index streams generally exclude deleted records, so an
    // ordered pass cannot be the source of truth for deleted-only inspection.
    if (orderstate::hasOrder(a) && opt.del != DelFilter::OnlyDeleted) {
        cli::OrderIterSpec spec{};
        std::vector<uint64_t> recnos_asc;
        std::string err;

        const bool ok = cli::order_collect_recnos_asc(a, recnos_asc, &spec, &err);

        int32_t start_rn = 0;
        if (!opt.all && a.recno() >= 1 && a.recno() <= a.recCount()) {
            // LIST without ALL is cursor-relative. However, when an active
            // SET FILTER or LIST FOR predicate is present, starting from a
            // current record that does not pass the predicate can produce a
            // false empty result under ordered traversal. In that case, start
            // from the top of the ordered stream and let pass_all_filters()
            // decide row visibility.
            const int32_t cur = a.recno();
            xbase::cursor_hook::Guard suppress_cursor_for_probe;
            // NEXT and REST are scopes that BEGIN at the current record,
            // whether or not it passes FOR, so they never restart at the top.
            if (opt.next_n >= 0 || opt.rest) {
                start_rn = cur;
            } else if (a.gotoRec(cur) && a.readCurrent() && cli::smartlist::pass_all_filters(a, qspec)) {
                start_rn = cur;
            }
        }

        if (ok && !recnos_asc.empty()) {
            print_order_banner(spec);
            list_from_recnos(a, recnos_asc, spec, opt, qspec, recw, start_rn, table_view.get());
            return;
        }

        if (!err.empty()) {
            std::cout << "; LIST order note: " << err << " - falling back to physical order\n";
        } else {
            std::cout << "; LIST order note: ordered backend unavailable - falling back to physical order\n";
        }
    }

    {
        xbase::cursor_hook::Guard suppress_cursor;

        int printed = 0;
        const int32_t start = opt.all ? 1 : a.recno();
        NextScope scope(opt, qspec);

        for (int32_t rn = start; rn <= total; ++rn) {
            if (!a.gotoRec(rn) || !a.readCurrent()) continue;
            if (!scope.admit(a)) break;
            if (!cli::smartlist::pass_all_filters(a, qspec)) continue;
            print_list_row(a, table_view.get(), rn, recw, cols);
            ++printed;
            if (!scope_lifts_limit(opt) && opt.limit > 0 && printed >= opt.limit) break;
        }

        cli::OrderIterSpec natural_spec{};
        natural_spec.backend = cli::OrderBackend::Natural;
        natural_spec.cdx_mode = cli::CdxExecMode::Fallback;
        natural_spec.ascending = true;

        print_summary(a, printed, opt, natural_spec, qspec);
    }
}
