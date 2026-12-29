// @dottalk.file v1
// subsystem: cli
// layer: core
// owns: discarding one area's buffered changes
// project: project.x64base.runtime
// lane: AIF-177
// owner: member.derald
// status: supported
//
// WM-3e-2b (AIF-177). The body of ROLLBACK, moved out of cmd_rollback.cpp
// unchanged so the ODBC driver can compile it (cmake/X64baseSqlselCore.cmake).
// The work-area lookup and the command's own parsing stay in cmd_rollback.cpp;
// the catalogue line goes through cli::coreout, which the CLI points at cmdout.

#include <cstddef>
#include <string>

#include "xbase.hpp"
#include "cli/table_state.hpp"
#include "cli/table_row_locks.hpp"
#include "cli/table_buffer.hpp"
#include "cli/table_core_output.hpp"

namespace cli { namespace rollback {

// Renamed from cmd_rollback.cpp's rollback_area_impl (AIF-159 s7.6) and, since
// WM-3e-2b, exported: ROLLBACK ALL loops it over every slot.
void discard_slot(int area0, std::size_t& total_changes, int& areas_touched) {
    // We consider an area "touched" if it had buffered changes OR flags set.
    bool touched = false;

    auto& tb = dottalk::table::get_tb(area0);
    if (!tb.empty()) {
        // RECORDS, NOT ENTRIES (WM-4b, AIF-177). SQL transactions now run
        // history ON, where one row written in three fields holds three
        // entries; counting entries turned "discarded 3 change(s)" for three
        // staged rows into 7. A changed record is the unit the user staged,
        // and the unit capacity counts (WM-4a). In snapshot mode the two
        // counts are the same number.
        total_changes += tb.record_count();

        // Persistent TABLE BUFFER stub hook. Future implementation should
        // append/mark ROLLBACK or delete the uncommitted journal here.
        (void)dottalk::table::journal_note_rollback(area0);

        touched = true;
    }
    tb.clear();   // also when it is empty: ROLLBACK ends the savepoints

    dottalk::table::settle_row_locks(area0);   // nothing waits: let the records go

    // If TABLE is enabled, clear state flags (even if buffer was empty).
    // Contract: rollback means clean/fresh.
    if (dottalk::table::is_enabled(area0)) {
        if (dottalk::table::is_dirty(area0) || dottalk::table::is_stale(area0)) touched = true;

        dottalk::table::set_dirty(area0, false);
        dottalk::table::set_stale(area0, false);   // should clear stale bitset internally if implemented that way
        dottalk::table::clear_stale_fields(area0); // explicit/defensive
    }

    if (touched) ++areas_touched;
}

void rollback_slot(int area0, Outcome& out, std::ostream* sink)
{
    out = Outcome{};
    discard_slot(area0, out.discarded_changes, out.areas_touched);

    cli::coreout::prefixed_message(
        sink, "ROLLBACK",
        dottalk::helpdata::MessageId::RollbackDiscardedText,
        {{"changes", std::to_string(out.discarded_changes)}});
}

}} // namespace cli::rollback
