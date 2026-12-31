// @dottalk.file v1
// subsystem: cli
// layer: command
// owns: 
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

// @dottalk.usage v1
// owner: DOT|SKIP
// command: SKIP
// category: navigation
// status: supported
// noargs: navigate
// effect: navigate
// mutates: cursor
// usage-access: SKIP USAGE
// summary:
//   Move the current work-area cursor forward or backward using filter-aware
//   navigation selection.
//
// usage:
//   SKIP
//   SKIP USAGE
//   SKIP <n>
//
// notes:
//   SKIP with no arguments moves forward one logical record.
//   SKIP walks the VISIBLE set: it honours SET FILTER and, since R121, SET
//   DELETED. Contrast GOTO, which addresses a record number absolutely.
//   SKIP <n> moves forward when n is positive and backward when n is negative.
//   SKIP 0 rereads the current record.
//   End of file is a position (2026-12-08): SKIP past the last record, natural
//   or ordered, including an overshooting SKIP <n>, parks at RECCOUNT()+1 with
//   EOF() .T. and every field blank; SKIP -<n> from there steps back onto the
//   last record in the active order. SKIP before the first record sets BOF()
//   and stays on the first record. At EOF there is no current record, so
//   REPLACE and other writers refuse with "no current record".
//   SKIP requires an open table except for SKIP USAGE.
//   Navigation uses the shared filter-aware selector.
//   SKIP mutates cursor position but does not mutate table data.
//
// risk:
//   mutates_cursor: yes
//   mutates_table_data: no
//   requires_open_table: yes except usage
//
// related:
//   GOTO
//   TOP
//   BOTTOM
//   GPS
//

#include <cctype>
#include <sstream>
#include <cstdint>

#include "cli/command_output.hpp"
#include "xbase.hpp"
#include "cli/nav_select.hpp"
#include "cli/settings.hpp"
#include "help/helpdata_messages.hpp"


namespace {
static std::string skip_trim(std::string s)
{
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.front()))) s.erase(s.begin());
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back()))) s.pop_back();
    return s;
}

static std::string skip_upper(std::string s)
{
    for (char& ch : s) ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
    return s;
}

static bool is_skip_usage_request(const std::string& raw)
{
    std::string t = skip_upper(skip_trim(raw));
    if (t.rfind("SKIP ", 0) == 0) {
        t = skip_upper(skip_trim(t.substr(5)));
    }
    return t == "USAGE" || t == "HELP" || t == "?";
}

static void print_skip_usage()
{
    cli::cmdout::print_message(dottalk::helpdata::MessageId::SkipUsageText);
}
} // namespace

void cmd_SKIP(xbase::DbArea& A, std::istringstream& in)
{
    const std::string raw_args = in.str();
    if (is_skip_usage_request(raw_args)) {
        print_skip_usage();
        return;
    }

    if (!A.isOpen()) {
        cli::cmdout::print_prefixed_message("SKIP", dottalk::helpdata::MessageId::NavNoFileOpenText);
        return;
    }

    int n = 1;
    if (!(in >> n)) {
        n = 1;
    }

    const bool talk = cli::Settings::instance().talk_on.load();

    // THE END-OF-FILE POSITION (2026-12-09). SKIP past the last record parks
    // on RECCOUNT()+1 with EOF() .T., as dBASE/VFP do; SKIP before the first
    // stays on it with BOF() .T. Until this, both printed "at end." and left
    // the pointer where it was, so DO WHILE .NOT. EOF() ... SKIP never ended.
    auto park_at_end = [&](bool forward) {
        if (forward) {
            (void)A.gotoEof();
        } else {
            A.markBof();
        }
        if (talk) {
            cli::cmdout::print_message(
                dottalk::helpdata::MessageId::NavRecnoLine,
                {{"recno", std::to_string(A.recno64())}});
        }
    };

    // A new row waiting for COMMIT stands after the last record: forward from
    // it is the end of file, back from it is the last record.
    if (A.onNewRow() && n > 0) {
        park_at_end(true);
        return;
    }
    if ((A.eof() && A.recCount64() > 0) || (A.onNewRow() && n < 0)) {
        if (n > 0) {   // already past the end: nothing further to reach
            cli::cmdout::print_prefixed_message("SKIP", dottalk::helpdata::MessageId::NavAtEndText);
            return;
        }
        if (n < 0) {   // step back onto the last record in the current order
            const std::int64_t last = cli::navsel::pick_recno(
                A, cli::navsel::Mode::AutoByVisibility, cli::navsel::Step::Last, 0);
            if (last <= 0 || !A.gotoRec64(static_cast<std::uint64_t>(last)) || !A.readCurrent()) {
                cli::cmdout::print_prefixed_message("SKIP", dottalk::helpdata::MessageId::NavFailedText);
                return;
            }
            ++n;
            if (n == 0) {
                if (talk) {
                    cli::cmdout::print_message(
                        dottalk::helpdata::MessageId::NavRecnoLine,
                        {{"recno", std::to_string(A.recno64())}});
                }
                return;
            }
        }
    }

    if (n == 0) {
        if (!A.readCurrent()) {
            cli::cmdout::print_prefixed_message("SKIP", dottalk::helpdata::MessageId::NavReadCurrentFailedText);
            return;
        }
        if (talk) {
            cli::cmdout::print_message(
                dottalk::helpdata::MessageId::NavRecnoLine,
                {{"recno", std::to_string(A.recno64())}});
        }
        return;
    }

    // Fast path: an unfiltered ordered SKIP performs the whole delta on a single
    // index cursor (one seek + N advances) instead of N re-seeking unit steps.
    // order_skip() moves up to |n| positions (partial-to-boundary) and leaves the
    // work area positioned and read. The per-record visibility loop below runs
    // only when a SET FILTER is active (which needs per-candidate visibility).
    // R121: THE SAME PREDICATE AS resolve_mode, DELIBERATELY. This guard and
    // the mode chooser ask one question -- "may anything be hidden here" -- and
    // if they ask it differently the fast path becomes a hole straight through
    // the fix: an ordered SKIP with no SET FILTER would take the index shortcut
    // and step onto a deleted row while the slow path a line below refused to.
    // That is R5 with a performance excuse.
    // AIF-148: the fast path needs AN INDEX CURSOR, which is a stricter thing
    // than an attached container.  hasOrder() let a tagless .cdx in here, and
    // the failure it produced was printed as NavAtEndText -- a FALSE ANSWER on
    // record 1 of 6, not a refusal.  isNaturalOrder() sends that case to the
    // physical walk below, which is what it was always in.
    if (!filter::view_is_filtered(&A) && !orderstate::isNaturalOrder(A)) {
        // order_skip() stops AT the boundary when |n| overshoots it, which
        // cannot tell "landed on the last record" from "ran past it". So take
        // all but the last step in bulk and the last one alone: if that final
        // unit step cannot move, the count ran off the end.
        const int unit = (n > 0) ? 1 : -1;
        const int bulk = n - unit;
        if (bulk != 0 && !order_skip(A, bulk)) {
            park_at_end(n > 0);
            return;
        }
        if (order_skip(A, unit)) {
            if (talk) {
                cli::cmdout::print_message(
                    dottalk::helpdata::MessageId::NavRecnoLine,
                    {{"recno", std::to_string(A.recno64())}});
            }
            return;
        }
        // Could not move -> already at the order boundary: step off it.
        park_at_end(n > 0);
        return;
    }

    int steps = (n >= 0 ? n : -n);
    const auto step_kind = (n >= 0)
        ? cli::navsel::Step::Next
        : cli::navsel::Step::Prior;

    std::int64_t current = static_cast<std::int64_t>(A.recno64());
    std::int64_t rn = 0;
    bool moved = false;

    while (steps-- > 0) {
        rn = cli::navsel::pick_recno(
            A,
            cli::navsel::Mode::AutoByVisibility,
            step_kind,
            current);

        if (rn <= 0) {
            // Ran out of records before the count was spent: off the end.
            // Backward, the pointer rests on the first record it reached.
            if (moved && n < 0 &&
                (!A.gotoRec64(static_cast<std::uint64_t>(current)) || !A.readCurrent())) {
                cli::cmdout::print_prefixed_message("SKIP", dottalk::helpdata::MessageId::NavFailedText);
                return;
            }
            park_at_end(n > 0);
            return;
        }

        current = rn;
        moved = true;
    }

    if (!moved || !A.gotoRec64(static_cast<std::uint64_t>(current)) || !A.readCurrent()) {
        cli::cmdout::print_prefixed_message("SKIP", dottalk::helpdata::MessageId::NavFailedText);
        return;
    }

    if (talk) {
        cli::cmdout::print_message(
            dottalk::helpdata::MessageId::NavRecnoLine,
            {{"recno", std::to_string(A.recno64())}});
    }
}
