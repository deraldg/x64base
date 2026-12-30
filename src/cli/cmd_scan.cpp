// @dottalk.file v1
// subsystem: cli
// layer: command
// owns: 
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

// src/cli/cmd_scan.cpp
// SCAN / ENDSCAN with per-record command execution.
//
// Supports:
//   SCAN [FOR <expr>]
//   ENDSCAN
//
// Notes:
//   - Lines between SCAN..ENDSCAN are buffered via the internal __SCAN_BUFFER command.
//   - Default gate: skips deleted records.
//   - FOR <expr> is evaluated by the DotTalk++ expression engine.
//   - Native DotTalk++ predicates are NOT routed through SQL normalization.
//   - If evaluation fails, FOR matches no records (safe default).
//   - Honors active SET FILTER via filter::visible(&A, nullptr).
//
// Ordered traversal policy:
//   - No active order: physical recno 1..recCount traversal.
//   - Active order: use shared order_iterator (INX/CNX/CDX).
//   - If ordered traversal fails, fall back to physical order.
//
// Re-entrancy / nesting policy:
//   - Only one SCAN block may be buffered at a time.
//   - A SCAN may run inside a running SCAN (AIF-218 M4, 2026-12-29). Each
//     running SCAN owns its body, filter and saved cursor.
//   - An ENDSCAN with no inner block open during execution is refused.
//   - Buffering lines during execution is refused unless an inner block is open.
//
// Execution policy:
//   - Unmatched SCAN control verbs inside the SCAN body are ignored.
//   - ENDSCAN preserves the user's current cursor position on exit.
//   - Buffered body lines replay through the canonical loop executor so
//     shell shortcuts (e.g. TUP -> TUPLE) work the same as at the prompt.

// @dottalk.usage v1
// owner: DOT|SCAN
// command: SCAN
// category: script
// status: supported
// noargs: block-start
// effect: loop
// mutates: scan-state cursor delegates-command-effects
// usage-access: SCAN USAGE
// summary:
//   Buffer and execute a SCAN...ENDSCAN record loop over the current logical rowset.
//
// usage:
//   SCAN
//   SCAN USAGE
//   SCAN FOR <expr>
//   ENDSCAN
//   ENDSCAN USAGE
//
// notes:
//   SCAN with no arguments starts buffering a scan block on the current area.
//   SCAN FOR <expr> adds a predicate to the scan loop.
//   ENDSCAN executes buffered body lines through the canonical command executor.
//   Deleted records and active SET FILTER visibility are honored by the scan gate.
//   Active order traversal uses shared order_iterator when available, with physical fallback.
//   ENDSCAN restores the user's cursor best-effort after execution.
//   SCAN blocks may nest. The inner SCAN restores the outer SCAN's record when it ends.
//
// risk:
//   buffers_commands: yes
//   executes_commands: ENDSCAN
//   delegates_command_effects: yes
//   mutates_cursor: during scan, restored best-effort
//   mutates_table_data: depends on buffered command body
//   requires_open_table: SCAN except usage
//
// related:
//   WHILE
//   UNTIL
//   FOR
//   LOOP
//

#include "cmd_scan.hpp"
#include "block_run.hpp"   // AIF-218 M4

#include "cli/scan_selector.hpp"   // DQ-0208: the shared row test
#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <iostream>
#include <memory>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "xbase.hpp"
#include "textio.hpp"
#include "cli/command_registry.hpp"
#include "scan_state.hpp"
#include "set_relations.hpp"
#include "filters/filter_registry.hpp"

#include "cli/order_state.hpp"
#include "cli/order_nav.hpp"
#include "cli/order_iterator.hpp"

#include "xbase_error_context.hpp"   // STOP_ON_ERROR: generation + trip check
#include "unclosed_blocks.hpp"   // AIF-219 E15
#include "cli/table_state.hpp"       // TABLE buffering state: is a bail recoverable?
#include "workarea_util.hpp"          // cli::slot_of_area
#include "cli/expr/line_parse_utils.hpp"
#include "cli/expr/normalize_where.hpp"
#include "cli/expr/value_eval.hpp"

#include "cmd_loop.hpp"   // loop_get_executor()

using xbase::DbArea;

namespace {

static inline std::string up(std::string s) {
    for (auto& ch : s) ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
    return s;
}

static inline std::string trim_copy(std::string s) {
    return textio::trim(std::move(s));
}

static inline bool ends_with_iex(const std::string& s, const char* EXT3) {
    const size_t n = s.size();
    return n >= 4 && s[n - 4] == '.'
        && static_cast<char>(std::toupper(static_cast<unsigned char>(s[n - 3]))) == EXT3[0]
        && static_cast<char>(std::toupper(static_cast<unsigned char>(s[n - 2]))) == EXT3[1]
        && static_cast<char>(std::toupper(static_cast<unsigned char>(s[n - 1]))) == EXT3[2];
}

static inline std::string upper_copy(std::string s) {
    for (char& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return s;
}

static void print_scan_usage()
{
    std::cout
        << "Usage:\n"
        << "  SCAN\n"
        << "  SCAN USAGE\n"
        << "  SCAN FOR <expr>\n"
        << "  ENDSCAN\n"
        << "  ENDSCAN USAGE\n";
}

static bool scan_usage_request(const std::string& raw, const char* command_name)
{
    std::string s = upper_copy(trim_copy(raw));
    if (s.empty()) return false;

    const std::string cmd = upper_copy(command_name ? std::string(command_name) : std::string{});
    if (!cmd.empty() && s.rfind(cmd + " ", 0) == 0) {
        s = upper_copy(trim_copy(s.substr(cmd.size() + 1)));
    }

    return s == "USAGE" || s == "HELP" || s == "?";
}

static inline bool is_comment_or_blank(const std::string& raw) {
    std::string s = textio::trim(raw);
    if (s.empty()) return true;
    if (s[0] == '#') return true;
    if (s.size() >= 2 && s[0] == '/' && s[1] == '/') return true;
    return false;
}

static bool expression_has_function_call(const std::string& expr) {
    const auto lp = expr.find('(');
    if (lp == std::string::npos) return false;

    const auto rp = expr.find(')', lp + 1);
    if (rp == std::string::npos) return false;

    // A conservative test is enough here. Native function predicates such as
    // LEFT(LNAME,1), UPPER(LNAME), and SOUNDEX(LNAME) must pass through to
    // eval_bool() without RHS literal repair or SQL normalization.
    return true;
}

enum class DelGate {
    OnlyAlive,
    OnlyDeleted,
    Any
};

// DQ-0208 (2026-12-21 PT, one selection path): the FOR text is kept here and
// compiled at ENDSCAN into the shared row test (cli::scan::RowMatcher), the
// predicate COUNT uses. Before this SCAN called eval_bool on the TEXT for
// every row (re-parsing it each time) and read a row it could not evaluate as
// a non-match without saying so.
struct EvalProg {
    bool enabled{false};
    std::string expr;
    std::shared_ptr<cli::scan::RowMatcher> matcher;

    // Compile once, before the first row. Throws on an unknown field name.
    void prepare(xbase::DbArea& A) {
        if (!enabled || expr.empty()) return;
        matcher = std::make_shared<cli::scan::RowMatcher>(A, expr);
    }

    bool eval(xbase::DbArea& A) const {
        if (!enabled || !matcher) return true;
        return matcher->test(A);
    }
};

static EvalProg build_evaluator_from(xbase::DbArea& A, const std::string& userExpr) {
    EvalProg E{};

    std::string expr = strip_line_comments(userExpr);
    expr = trim_copy(expr);

    if (expr.empty()) {
        E.enabled = true;
        E.expr.clear();
        return E;
    }

    // SCAN is a native DotTalk++ command. Do not route its FOR clause through
    // SQL normalization. SQL-style normalization belongs at SQL/import surfaces,
    // not in the core xBase command loop.
    //
    // Keep unquoted RHS literal repair only for simple non-function predicates:
    //     LNAME = WHITE
    //
    // Function predicates must pass through unchanged:
    //     LEFT(LNAME,1) = "W"
    //     SOUNDEX(LNAME) = SOUNDEX("WHITE")
    //     UPPER(LNAME) = "WHITE"
    if (!expression_has_function_call(expr)) {
        expr = normalize_unquoted_rhs_literals(A, expr);
        expr = trim_copy(expr);
    }

    E.enabled = true;
    E.expr = std::move(expr);
    return E;
}

struct ScanFilter {
    DelGate del{DelGate::OnlyAlive};
    bool haveExpr{false};
    EvalProg E{};

    bool pass_deleted_gate(const xbase::DbArea& a) const {
        bool isDel = false;
        try { isDel = a.isDeleted(); } catch (...) { isDel = false; }

        switch (del) {
            case DelGate::OnlyDeleted: return isDel;
            case DelGate::Any:         return true;
            case DelGate::OnlyAlive:
            default:                   return !isDel;
        }
    }

    bool matches(xbase::DbArea& a) const {
        if (!pass_deleted_gate(a)) return false;
        if (!haveExpr) return true;
        return E.eval(a);
    }
};

struct CursorRestore {
    xbase::DbArea* a{nullptr};
    int32_t saved{0};
    bool active{false};

    explicit CursorRestore(xbase::DbArea& area) : a(&area) {
        try {
            saved = area.recno();
            active = saved >= 1 && area.hasRecno(static_cast<std::uint64_t>(saved));
        } catch (...) {
            active = false;
        }
    }

    ~CursorRestore() {
        if (!active || !a) return;
        try {
            if (a->gotoRec(saved)) {
                (void)a->readCurrent();
            }
        } catch (...) {
            // best-effort restore only
        }
    }

    CursorRestore(const CursorRestore&) = delete;
    CursorRestore& operator=(const CursorRestore&) = delete;
};

// File-local filter state for the active SCAN.
static ScanFilter g_scan_filter;

// How many SCANs are running (AIF-218 M4; a single flag before).
static int g_scan_executing = 0;

static ScanFilter compile_filter(DbArea& A, std::istringstream& iss, bool& hadFor) {
    ScanFilter f{};
    hadFor = false;

    std::streampos save = iss.tellg();
    std::string tok;
    if (!(iss >> tok)) {
        return f;
    }

    if (!textio::ieq(tok, "FOR")) {
        iss.clear();
        iss.seekg(save);
        return f;
    }

    hadFor = true;

    std::string rest;
    std::getline(iss, rest);
    rest = trim_copy(rest);

    if (rest.empty()) {
        return f;
    }

    {
        const std::string U = up(rest);
        if (U == "DELETED") {
            f.del = DelGate::OnlyDeleted;
            f.haveExpr = false;
            return f;
        }
        if (U == "!DELETED" || U == "~DELETED") {
            f.del = DelGate::OnlyAlive;
            f.haveExpr = false;
            return f;
        }
    }

    f.haveExpr = true;
    f.E = build_evaluator_from(A, rest);
    return f;
}

static bool is_scan_control_verb(const std::string& cmdU) {
    return cmdU == "SCAN" || cmdU == "ENDSCAN" || cmdU == "__SCAN_BUFFER";
}

static std::vector<std::string> sanitize_body_lines(const std::vector<std::string>& lines, int& skipped_controls) {
    std::vector<std::string> out;
    skipped_controls = 0;

    out.reserve(lines.size());
    const auto match = dottalk::blocks::match_blocks(lines);
    std::vector<bool> paired(lines.size(), false);
    for (std::size_t i = 0; i < lines.size(); ++i)
        if (match[i] != dottalk::blocks::kNone) paired[i] = paired[match[i]] = true;
    for (std::size_t i = 0; i < lines.size(); ++i) {
        const auto& raw = lines[i];
        const std::string trimmed = textio::trim(raw);
        if (trimmed.empty()) continue;

        std::istringstream li(trimmed);
        std::string cmd;
        li >> cmd;
        if (cmd.empty()) continue;

        const std::string U = up(cmd);
        if (is_scan_control_verb(U) && !paired[i]) {
            ++skipped_controls;
            continue;
        }

        out.push_back(raw);
    }

    return out;
}

// One running SCAN (AIF-218 M4). STOP_ON_ERROR means bail out at the line
// (steward ruling 2026-09-01); the runner in block_run.cpp checks it.
class ScanRun final : public dottalk::blocks::Run {
public:
    ScanRun(DbArea& A, std::vector<std::string> lines, ScanFilter filter, std::unique_ptr<CursorRestore> restore)
        : Run(dottalk::blocks::BlockKind::Scan, A, std::move(lines)),
          restore_(std::move(restore)), filter_(std::move(filter)), buffered_(static_cast<int>(body_.size())) {
        ++g_scan_executing;
        int nrecs = 0;
        try { nrecs = area_.recCount(); } catch (...) { nrecs = 0; }
        // The iterator materializes its records before visiting any, so
        // collecting them here visits the same records in the same order.
        bool ordered = false;
        if (orderstate::hasOrder(area_)) {
            cli::OrderIterSpec spec{};
            std::string err;
            ordered = cli::order_iterate_recnos(area_, [&](uint64_t rn) -> bool { recnos_.push_back(rn); return true; }, &spec, &err);
        }
        if (!ordered) {
            recnos_.clear();
            for (int32_t rn = 1; rn <= nrecs; ++rn) recnos_.push_back(static_cast<uint64_t>(rn));
        }
    }
    ~ScanRun() override { --g_scan_executing; }

    void execute(const std::string& line) override {
        if (loop_get_executor()) { Run::execute(line); return; }
        std::istringstream li(line);
        std::string cmd;
        li >> cmd;
        if (!dli::registry().run(area_, up(cmd), li)) std::cout << "Unknown command in SCAN: " << cmd << "\n";
    }

protected:
    // A record that is skipped (unreadable, filtered out, not visible) does not stop the scan.
    bool enter() override {
        while (at_ < recnos_.size()) {
            const uint64_t rn = recnos_[at_++];
            try {
                if (!area_.gotoRec(static_cast<int32_t>(rn)) || !area_.readCurrent()) continue;
            } catch (...) {
                continue;
            }
            relations_api::refresh_if_enabled();
            bool ok = false;
            try { ok = filter_.matches(area_) && filter::visible(&area_, nullptr); } catch (...) { ok = false; }
            if (!ok) continue;
            ++matched_;
            recno_ = rn;
            return true;
        }
        return false;
    }
    // iterations_ counts records that COMPLETED.
    void leave(bool completed) override {
        if (completed) ++iterations_;
        std::cout.flush();
    }
    void report() override {
        if (stopped_) {
            // A BAILED SCAN LEAVES WORK HALF DONE, so the message has to say where
            // it stopped AND WHAT CAN BE DONE ABOUT IT. Without the first the
            // ruling buys "stop means stop" at the price of a silent partial
            // state; without the second it talks the operator out of the recovery
            // they actually have.
            //
            // THE RECOVERY DEPENDS ON TABLE BUFFERING AND THIS MESSAGE ASKS RATHER
            // THAN ASSUMES. An earlier draft of this block said flatly "nothing is
            // rolled back -- SCAN is not a transaction". That is true with
            // buffering OFF and FALSE with it ON: REPLACE is buffered per area and
            // cmd_ROLLBACK drops the change map, so a bailed scan's writes are
            // discardable. Printing the pessimistic line unconditionally would
            // have steered someone away from the one command that fixes their
            // table.
            //
            // NOT COVERED BY ROLLBACK EVEN WHEN BUFFERING IS ON: DELETE is
            // write-through (TABLE_BUFFER_WAL_DESIGN_2026-07-19, "Only REPLACE is
            // buffered"), so a body that deletes has already deleted. The message
            // does not claim otherwise -- it speaks of buffered CHANGES, which is
            // what the buffer holds.
            // NAMED table_buffering_on, NOT `buffered`. `buffered` is already taken
            // in this function for lines.size() -- how many BODY LINES were
            // buffered -- and the two mean entirely different things. The compiler
            // caught the collision (C4456); the rename is the fix rather than a
            // scope trick, because a reader should not have to work out which
            // `buffered` a line is talking about.
            const int  area0 = cli::slot_of_area(&area_);
            const bool table_buffering_on =
                (area0 >= 0) && dottalk::table::is_enabled(area0);

            std::cout << "ENDSCAN: STOPPED at record " << recno_
                      << " (STOP_ON_ERROR "
                      << xbase::error::errorstop_level_name(xbase::error::get_errorstop())
                      << ").\n";
            std::cout << "  " << iterations_ << " record(s) completed; record "
                      << recno_ << " was partially processed.\n";

            if (table_buffering_on) {
                std::cout << "  TABLE buffering is ON: the changes are held, not"
                             " written. ROLLBACK discards them; COMMIT applies"
                             " them. DELETEs are write-through and are NOT held.\n";
            } else {
                std::cout << "  TABLE buffering is OFF, so those writes went"
                             " straight to the table and there is nothing to roll"
                             " back.\n";
            }
            return;
        }

        std::cout << "ENDSCAN: " << matched_
                  << " match(es), " << iterations_
                  << " iteration(s) over " << buffered_
                  << " line(s).\n";
        // A row whose FOR could not be evaluated was not taken. SCAN cannot
        // refuse afterwards (the body already ran on the rows that matched), so
        // it says so instead of passing those rows over in silence.
        if (filter_.E.matcher && filter_.E.matcher->eval_error_rows() > 0) {
            std::cout << "SCAN FOR error: " << filter_.E.matcher->eval_error() << " ("
                      << filter_.E.matcher->eval_error_rows()
                      << " row(s) could not be evaluated and were not scanned).\n";
        }
        // SET OPTIMIZE REPORT (DQ-0212): how the FOR was checked.
        if (filter_.E.matcher && filter_.E.matcher->active()) {
            cli::scan::report_plan_line("SCAN FOR", "row-at-a-time (SCAN tests FOR as it reaches each row)",
                                        filter_.E.matcher->plan_text());
        }
    }

private:
    std::unique_ptr<CursorRestore> restore_;
    ScanFilter filter_;
    int buffered_;
    std::vector<uint64_t> recnos_;
    std::size_t at_ = 0;
    int matched_ = 0;
    int iterations_ = 0;
    uint64_t recno_ = 0;
};

} // namespace

void cmd_SCAN(DbArea& A, std::istringstream& S)
{
    if (scan_usage_request(S.str(), "SCAN")) {
        print_scan_usage();
        return;
    }

    auto& st = scanblock::state();

    if (st.active) {
        std::cout << "SCAN: already buffering lines. Type ENDSCAN to execute.\n";
        return;
    }

    if (!A.isOpen()) {
        st.active = false;
        st.lines.clear();
        std::cout << "SCAN: no table open in current area.\n";
        return;
    }

    st.active = true;
    dottalk::blocks::loop_opened(dottalk::blocks::Kind::Scan);   // AIF-219 E15
    st.lines.clear();

    bool hadFor = false;
    g_scan_filter = compile_filter(A, S, hadFor);

    std::cout << "SCAN: buffering lines. Type ENDSCAN to execute"
              << (hadFor ? " (FOR present)." : ".") << "\n";
}

// @dottalk.usage v1
// owner: INTERNAL|SCAN_BUFFER
// command: SCAN_BUFFER
// category: control-buffer-internal
// status: developer
// noargs: internal-capture
// effect: capture
// mutates: scan-capture-state
// usage-access: none
// summary:
//   Internal shell target that captures one SCAN body line.
// usage:
//   SCAN_BUFFER <captured-line>
// notes:
//   The shell routes lines here while SCAN capture is active. It is not a public direct command.
// related:
//   SCAN, ENDSCAN
//
void cmd_SCAN_BUFFER(DbArea& /*A*/, std::istringstream& S)
{
    auto& st = scanblock::state();

    if (g_scan_executing && !st.active) {
        std::cout << "SCAN: cannot buffer lines during ENDSCAN.\n";
        return;
    }

    if (!st.active) return;

    std::string raw;
    std::getline(S >> std::ws, raw);
    if (raw.empty()) return;
    if (is_comment_or_blank(raw)) return;

    st.lines.push_back(raw);
}

void cmd_ENDSCAN(DbArea& A, std::istringstream& S)
{
    if (scan_usage_request(S.str(), "ENDSCAN")) {
        print_scan_usage();
        return;
    }

    auto& st = scanblock::state();

    if (g_scan_executing && !st.active) {
        std::cout << "ENDSCAN: already executing.\n";
        return;
    }

    if (!st.active) {
        std::cout << "No active SCAN.\n";
        return;
    }

    auto restore = std::make_unique<CursorRestore>(A);

    std::vector<std::string> raw_lines = st.lines;
    ScanFilter filter = std::move(g_scan_filter);

    st.active = false;
    st.lines.clear();
    g_scan_filter = ScanFilter{};

    int skipped_controls = 0;
    std::vector<std::string> lines = sanitize_body_lines(raw_lines, skipped_controls);

    if (skipped_controls > 0) {
        std::cout << "SCAN: ignored " << skipped_controls
                  << " control line(s) inside SCAN body.\n";
    }

    try {
        filter.E.prepare(A);
    } catch (const std::exception& e) {
        // The body never ran before either: every row failed the test.
        std::cout << "SCAN FOR error: " << e.what() << " - refusing.\n";
        return;
    }

    dottalk::blocks::start(std::make_unique<ScanRun>(A, std::move(lines), std::move(filter), std::move(restore)));
}
