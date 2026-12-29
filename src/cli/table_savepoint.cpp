// @dottalk.file v1
// subsystem: cli
// layer: core
// owns: SAVEPOINT and ROLLBACK TO over one area's waiting changes
// project: project.x64base.runtime
// lane: AIF-177
// owner: member.derald
// status: supported

#include "cli/table_savepoint.hpp"

#include <algorithm>
#include <cctype>
#include <iterator>

#include "cli/table_row_locks.hpp"
#include "cli/table_state.hpp"
#include "xbase.hpp"

namespace dottalk::table {

namespace {

auto find(TableBuffer& tb, const std::string& name) {
    return std::find_if(tb.savepoints.begin(), tb.savepoints.end(),
                        [&](const Savepoint& s) { return s.name == name; });
}

} // namespace

bool savepoint_name(std::string& name) {
    if (name.empty() || name.size() > 64 || std::isdigit(static_cast<unsigned char>(name[0]))) return false;
    for (char& ch : name) {
        const auto c = static_cast<unsigned char>(ch);
        if (c >= 0x80 || (!std::isalnum(c) && c != '_')) return false;
        ch = static_cast<char>(std::toupper(c));
    }
    return name != "SAVEPOINT" && name != "TO" && name != "ALL" && name != "USAGE" && name != "HELP";
}

bool set_savepoint(xbase::DbArea& area, int area0, const std::string& name,
                   bool& moved, std::string& err) {
    moved = false;
    if (!in_range(area0) || !is_enabled(area0)) {
        err = "TABLE is OFF here, so changes are saved at once; TABLE ON first";
        return false;
    }
    auto& tb = get_tb(area0);

    // After a COMMIT the journal opens again with the next change. The mark needs
    // it open now. Only while nothing waits: opening a log starts it empty.
    JournalMark journal = journal_mark(area0);
    if (!journal.valid && tb.empty() && journal_note_buffer_on(area0, area.filename()))
        journal = journal_mark(area0);
    if (!journal.valid) {
        err = "the journal is not open, so there would be no way back in it";
        return false;
    }

    // Writes merged so far count as one version, older than everything after.
    std::uint64_t next = std::max<std::uint64_t>(tb.next_priority, 1);
    for (const auto& change : tb.changes) next = std::max(next, change.second.priority + 1);
    tb.next_priority = next;
    if (!tb.history_enabled) {
        tb.history_enabled = true;
        tb.history_for_savepoints = true;
    }

    const auto old = find(tb, name);
    if (old != tb.savepoints.end()) {
        tb.savepoints.erase(old);
        moved = true;
    }
    tb.savepoints.push_back({name, next, journal});
    return true;
}

bool rollback_to_savepoint(xbase::DbArea& area, int area0, const std::string& name,
                           SavepointUndo& undo, std::string& err) {
    undo = {};
    auto& tb = get_tb(area0);
    const auto to = find(tb, name);
    if (to == tb.savepoints.end()) {
        err = "there is no savepoint " + name + " in this area";
        return false;
    }

    // The journal first: if it cannot be cut, the versions it still holds must
    // stay in the buffer too, or a crash during COMMIT would bring them back.
    if (is_persistent_enabled(area0) != to->journal.journaling ||
        !journal_truncate_to(area0, to->journal)) {
        err = "the journal was switched or reopened after savepoint " + name +
              " and cannot go back to it; ROLLBACK drops all waiting changes";
        return false;
    }

    undo.writes_undone = tb.drop_from(to->mark);
    tb.savepoints.erase(std::next(to), tb.savepoints.end());
    undo.records_waiting = tb.record_count();

    settle_row_locks(area0);
    if (tb.empty()) {
        set_dirty(area0, false);
        set_stale(area0, false);
    }

    // A cursor on a new row shows what is staged for it, so show it again.
    settle_new_row(area, area0);
    if (area.onNewRow()) (void)goto_new_row(area, area0, area.newRowKey());
    return true;
}

} // namespace dottalk::table
