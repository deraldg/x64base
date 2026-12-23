// @dottalk.file v1
// subsystem: cli
// layer: command
// owns: 
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

// @dottalk.usage v1
// owner: DOT|DISPLAY
// command: DISPLAY
// category: record
// status: supported
// noargs: report
// effect: mixed
// mutates: cursor
// usage-access: DISPLAY USAGE
// summary:
//   Display the current record or display a requested record by record number.
//
// usage:
//   DISPLAY
//   DISPLAY USAGE
//   DISPLAY <recno>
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
//   DISPLAY with no arguments displays the current record.
//   DISPLAY <recno> navigates to that record number, then displays it.
//   Memo payload display values are resolved through the memo display layer.
//   DISPLAY USAGE prints usage before open-table checks or cursor movement.
//
// risk:
//   reads_record: yes
//   mutates_cursor: DISPLAY <recno>
//   mutates_table_data: no
//   requires_open_table: yes except usage
//
// related:
//   LIST
//   BROWSE
//   RECNO
//

#include "cli/null_display.hpp"
#include "xbase.hpp"
#include "cli/memo_display.hpp"
#include "cli/output_router.hpp"
#include "cli/message_catalog.hpp"
#include "cli/command_output.hpp"
#include "help/helpdata_messages.hpp"

#include <sstream>
#include <string>
#include <algorithm>
#include <cctype>

using namespace xbase;

namespace {

static inline void print_line(const std::string& s)
{
    auto& out = cli::OutputRouter::instance().out();
    out << s << '\n';
}

static std::string trim(std::string s)
{
    auto issp = [](unsigned char c){
        return c==' '||c=='\t'||c=='\r'||c=='\n';
    };
    while(!s.empty() && issp((unsigned char)s.front())) s.erase(s.begin());
    while(!s.empty() && issp((unsigned char)s.back()))  s.pop_back();
    return s;
}

static std::string up(std::string s)
{
    std::transform(s.begin(), s.end(), s.begin(),
        [](unsigned char c){ return (char)std::toupper(c); });
    return s;
}


static void print_display_usage()
{
    cli::cmdout::print_message(dottalk::helpdata::MessageId::DisplayUsageText);
}

static bool display_usage_request(std::istringstream& iss)
{
    std::string tok;
    if (!(iss >> tok)) {
        iss.clear();
        iss.seekg(0);
        return false;
    }

    const std::string u = up(tok);
    if (u == "USAGE" || u == "HELP" || u == "?") {
        return true;
    }

    iss.clear();
    iss.seekg(0);
    return false;
}

} // anonymous namespace

void cmd_DISPLAY(DbArea& a, std::istringstream& iss)
{
    using namespace dottalk::msg;

    if (display_usage_request(iss)) {
        print_display_usage();
        return;
    }

    if (!a.isOpen()) {
        cli::cmdout::print_message(dottalk::helpdata::MessageId::NoOpenTable);
        return;
    }

    long want = 0;
    if (iss >> want) {
        if (want < 1 || want > (long)a.recCount()) {
            print_line(text(Code::InvalidSyntax)); // better than custom string
            return;
        }
        a.gotoRec((int32_t)want);
    }

    // No record to show is an answer, not an internal error (DQ-0240,
    // 2026-12-21 PT): an empty table prints what LIST prints, and the
    // end-of-file position (after a failed LOCATE or SEEK, or SKIP past the
    // last record) says so.
    if (a.recCount64() == 0 && !a.onNewRow()) {
        cli::cmdout::print_message(dottalk::helpdata::MessageId::SeekEmptyText);
        return;
    }
    if (a.eof() && a.recCount64() != 0) {
        cli::cmdout::print_prefixed_message("DISPLAY", dottalk::helpdata::MessageId::NavAtEndText);
        return;
    }

    const long rec = a.recno();
    if (rec <= 0 || !a.hasRecno(static_cast<std::uint64_t>(rec))) {
        print_line(text(Code::InternalError)); // fallback for bad state
        return;
    }

    a.readCurrent();

    {
        cli::cmdout::print_message(
            dottalk::helpdata::MessageId::DisplayRecordHeaderText,
            {
                {"recno", std::to_string(rec)},
                {"deleted_suffix", a.isDeleted()
                    ? cli::cmdout::message_text(dottalk::helpdata::MessageId::DisplayRecordDeletedSuffixText)
                    : std::string{}}
            });

        const auto& fields = a.fields();

        for (size_t i = 0; i < fields.size(); ++i) {
            const auto& f = fields[i];

            std::string raw;
            try {
                raw = a.get((int)i + 1);
            } catch (...) {
                raw.clear();
            }

            // NULL is decided BEFORE memo resolution: a null memo field has no
            // object id to resolve, and asking the memo layer to render one
            // would either print an empty string (the blank/null ambiguity this
            // whole change exists to remove) or chase a pointer that is not
            // there.
            std::string shown;
            if (cli::nulldisp::is_null_cell(a, (int)i + 1)) {
                shown = cli::nulldisp::kMarker;
            } else {
                shown = cli_memo::resolve_screen_value(a, (int)i + 1, raw);
            }

            cli::cmdout::print_message(
                dottalk::helpdata::MessageId::DisplayFieldLineText,
                {
                    {"field", up(f.name)},
                    {"value", trim(shown)}
                });
        }
    }
}
