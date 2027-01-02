// @dottalk.file v1
// subsystem: cli
// layer: source
// owns: the record locks behind TABLE ON changes, from the change to COMMIT or ROLLBACK
// project: project.x64base.runtime
// lane: AIF-162
// owner: member.derald
// status: supported

#include "cli/table_row_locks.hpp"

#include <functional>
#include <string_view>

#include "cli/table_state.hpp"
#include "xbase.hpp"
#include "xbase_locks.hpp"

namespace dottalk::table {

namespace {

std::size_t contents(const xbase::DbArea& area) {
    return std::hash<std::string_view>{}(area.recordBytes());
}

// The slot's locks, or null when there are none or they belong to a table that
// has since been closed (closing released them).
RowLocks* live_locks(int area0) {
    if (!in_range(area0)) return nullptr;
    RowLocks& s = row_locks(area0);
    if (s.area && s.area->filename() != s.path) s = RowLocks{};
    return s.area ? &s : nullptr;
}

bool is_new_row(const xbase::DbArea& area, int area0, std::uint64_t recno) {
    return recno > area.recCount64() || holds_new_row(area0, recno);
}

// Where does the table lock stand? Held by the user's LOCK TABLE it already
// refuses every other writer, so records need no lock files of their own.
bool table_lock_covers(xbase::DbArea& area, RowLocks& s) {
    if (s.table != RowLocks::Table::None && xbase::locks::holds_table_lock(area)) return true;
    xbase::locks::LockHolder h;
    const bool mine = xbase::locks::table_lock_holder(area, &h) &&
                      h.owner_id == xbase::locks::current_owner().id;
    if (!mine) return false;
    if (s.table == RowLocks::Table::None) {
        if (h.intent) return false;   // a SQL transaction's, not ours to lean on
        s.table = RowLocks::Table::User;
        xbase::locks::table_lock_waits(area, true);
    }
    return true;
}

// Big jobs: one table lock instead of a lock file per record (SET LOCKESCALATE).
bool escalate(xbase::DbArea& area, RowLocks& s, std::size_t wanted) {
    const std::size_t limit = xbase::locks::row_lock_escalation();
    if (limit == 0) return false;
    // The user's own LOCK TABLE covers the records already, and stays his.
    if (table_lock_covers(area, s)) return true;
    const std::size_t total = s.rows.size() + wanted;
    if (total < limit || total < s.ask_again_at) return false;
    const auto& me = xbase::locks::current_owner();
    if (!xbase::locks::try_lock_table_intent(area, me)) {
        s.ask_again_at = total * 2;   // others hold records: carry on record by record
        return false;
    }
    (void)xbase::locks::release_staged_records(area, me);
    s.table = RowLocks::Table::Changes;
    xbase::locks::table_lock_waits(area, true);
    return true;
}

bool lock_one(xbase::DbArea& area, RowLocks& s, std::uint64_t recno, std::string* err) {
    if (table_lock_covers(area, s)) return true;
    std::string why;
    if (xbase::locks::wait_lock_record_staged(area, recno, xbase::locks::current_owner(), &why)) return true;
    if (err) *err = why.empty() ? "record is locked" : "record is locked (" + why + ")";
    return false;
}

void let_go(RowLocks& s, std::uint64_t recno) {
    if (xbase::locks::holds_record_staged(*s.area, recno, xbase::locks::current_owner()))
        (void)xbase::locks::unlock_record_staged(*s.area, recno, xbase::locks::current_owner());
}

RowLocks& open_locks(xbase::DbArea& area, int area0) {
    if (RowLocks* s = live_locks(area0)) return *s;
    RowLocks& s = row_locks(area0);
    s.area = &area;
    s.path = area.filename();
    return s;
}

// The table lock goes when nothing leans on it any more.
void drop_if_empty(RowLocks& s) {
    if (!s.rows.empty()) return;
    if (s.table != RowLocks::Table::None) xbase::locks::table_lock_waits(*s.area, false);
    if (s.table == RowLocks::Table::Changes)
        (void)xbase::locks::unlock_table(*s.area, xbase::locks::current_owner());
    s = RowLocks{};
}

} // namespace

bool lock_row_for_change(xbase::DbArea& area, int area0, std::string* err) {
    if (!in_range(area0) || area.onNewRow() || area.isReadOnly()) return true;
    const std::uint64_t recno = area.recno64();
    if (recno == 0 || is_new_row(area, area0, recno)) return true;

    RowLocks& s = open_locks(area, area0);
    if (s.rows.count(recno)) return true;
    if (s.table == RowLocks::Table::None) (void)escalate(area, s, 1);
    if (!lock_one(area, s, recno, err)) {
        drop_if_empty(s);
        return false;
    }
    if (!area.refreshLockedRecord()) {
        let_go(s, recno);
        drop_if_empty(s);
        if (err) *err = "the record could not be read";
        return false;
    }
    s.rows[recno] = contents(area);
    return true;
}

bool lock_rows_for_change(xbase::DbArea& area, int area0,
                          const std::vector<std::uint64_t>& recnos,
                          std::uint64_t& refused, std::string* err) {
    refused = 0;
    if (!in_range(area0) || area.isReadOnly() || recnos.empty()) return true;
    RowLocks& s = open_locks(area, area0);
    std::vector<std::uint64_t> wanted;
    for (const auto rn : recnos)
        if (rn != 0 && !is_new_row(area, area0, rn) && !s.rows.count(rn)) wanted.push_back(rn);
    if (!wanted.empty() && s.table == RowLocks::Table::None) (void)escalate(area, s, wanted.size());

    const std::uint64_t here = area.onNewRow() ? 0 : area.recno64();
    std::vector<std::uint64_t> taken;
    for (const auto rn : wanted) {
        bool ok = lock_one(area, s, rn, err);
        if (ok) {
            taken.push_back(rn);
            ok = area.gotoRec64Raw(rn);
            if (!ok && err) *err = "the record could not be read";
        }
        if (ok) {
            s.rows[rn] = contents(area);
            continue;
        }
        refused = rn;
        for (const auto t : taken) {
            let_go(s, t);
            s.rows.erase(t);
        }
        break;
    }
    if (here != 0 && !wanted.empty()) (void)area.gotoRec64(here);
    drop_if_empty(s);
    return refused == 0;
}

void release_row_if_unchanged(int area0, std::uint64_t recno) {
    RowLocks* s = live_locks(area0);
    if (!s || !s->rows.count(recno) || get_tb_const(area0).changes.count(recno)) return;
    let_go(*s, recno);
    s->rows.erase(recno);
    drop_if_empty(*s);
}

void settle_row_locks(int area0) {
    RowLocks* s = live_locks(area0);
    if (!s || journal_rows_uncovered(area0)) return;
    const auto& changes = get_tb_const(area0).changes;
    for (auto it = s->rows.begin(); it != s->rows.end();) {
        if (changes.count(it->first)) { ++it; continue; }
        let_go(*s, it->first);
        it = s->rows.erase(it);
    }
    drop_if_empty(*s);
}

bool waiting_rows_are_locked(int area0) {
    const auto& changes = get_tb_const(area0).changes;
    const RowLocks* s = live_locks(area0);
    for (auto it = changes.begin(); it != changes.end(); it = changes.upper_bound(it->first)) {
        if ((it->second.dirty_flags & CHANGE_INSERT) || holds_new_row(area0, it->first)) continue;
        if (!s || !s->rows.count(it->first)) return false;
    }
    return true;
}

bool hold_waiting_rows(xbase::DbArea& area, int area0, bool table_is_ours, bool beside_others,
                       std::uint64_t& recno, std::string* err) {
    const RowLocks* s = live_locks(area0);
    if (!s || (s->table != RowLocks::Table::None && table_is_ours && !beside_others)) return true;
    const auto& me = xbase::locks::current_owner();
    const auto& changes = get_tb_const(area0).changes;
    for (auto it = changes.begin(); it != changes.end(); it = changes.upper_bound(it->first)) {
        if (!s->rows.count(it->first)) continue;
        if (table_is_ours) {
            // Nobody can take a record now, so one look at its file is enough.
            xbase::locks::LockHolder h;
            if (xbase::locks::record_lock_holder(area, it->first, &h)) {
                if (h.owner_id == me.id) continue;
            } else if (xbase::locks::try_lock_record_staged(area, it->first, me, err) ==
                       xbase::locks::StageLockResult::Locked) {
                continue;   // it had gone missing
            }
            if (err && !h.owner_id.empty()) *err = "held by " + (h.has_member ? h.member + ", " : std::string()) + h.owner_id;
        } else if (xbase::locks::wait_lock_record_staged(area, it->first, me, err)) {
            continue;
        }
        recno = it->first;
        return false;
    }
    return true;
}

bool waiting_rows_unchanged(xbase::DbArea& area, int area0, std::uint64_t& recno) {
    const RowLocks* s = live_locks(area0);
    if (!s || !s->compare) return true;
    const auto& changes = get_tb_const(area0).changes;
    for (auto it = changes.begin(); it != changes.end(); it = changes.upper_bound(it->first)) {
        const auto row = s->rows.find(it->first);
        if (row == s->rows.end()) continue;
        if (area.gotoRec64Raw(it->first) && contents(area) == row->second) continue;
        recno = it->first;
        return false;
    }
    return true;
}

bool current_row_unchanged(xbase::DbArea& area, int area0) {
    const RowLocks* s = live_locks(area0);
    if (!s || !s->compare) return true;
    const auto row = s->rows.find(area.recno64());
    return row == s->rows.end() || contents(area) == row->second;
}

bool table_lock_was_lost(int area0, bool fresh) {
    const RowLocks* s = live_locks(area0);
    return fresh && s && s->table != RowLocks::Table::None;
}

void note_row_written(xbase::DbArea& area, int area0) {
    RowLocks* s = live_locks(area0);
    if (!s) return;
    const auto row = s->rows.find(area.recno64());
    if (row != s->rows.end() && area.readCurrent()) row->second = contents(area);
}

void forget_row_contents(int area0) {
    if (RowLocks* s = live_locks(area0)) s->compare = false;
}

bool keep_table_lock_for_changes(int area0) {
    RowLocks* s = live_locks(area0);
    if (!s || s->table == RowLocks::Table::None) return false;
    s->table = RowLocks::Table::Changes;
    return true;
}

bool note_user_table_lock(int area0) {
    RowLocks* s = live_locks(area0);
    if (!s || s->table != RowLocks::Table::Changes) return true;
    xbase::locks::LockHolder h;
    if (xbase::locks::table_lock_holder(*s->area, &h) && h.intent) return false;
    s->table = RowLocks::Table::User;
    xbase::locks::table_lock_waits(*s->area, true);   // no longer owed a release
    return true;
}

RowChange::~RowChange() {
    if (recno_ == 0) return;
    try { release_row_if_unchanged(area0_, recno_); } catch (...) {}
}

bool RowChange::lock(std::string* err) {
    if (!is_enabled(area0_)) return true;
    if (!lock_row_for_change(area_, area0_, err)) return false;
    recno_ = area_.recno64();
    return true;
}

} // namespace dottalk::table
