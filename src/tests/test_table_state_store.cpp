// @dottalk.file v1
// subsystem: cli
// layer: test
// owns: WM-3d per-connection table-state stores (buffers, journals, lock owner)
// project: project.x64base.runtime
// lane: AIF-177
// owner: member.derald
// status: experimental
//
// WM-3d (AIF-177, OW1 option A). Two SQL connections in one process must not
// share table buffers or journals, and must not borrow each other's journal
// locks. Before WM-3d there was one store of per-area state for the whole
// process. This grades the stores directly, with no shell, on a throwaway
// directory:
//
//   S0  a created store starts empty, whatever the default store holds
//   S1  buffers staged in a created store stay there; the default never sees them
//   S2  a store is current only inside its scope, and scopes nest
//   S3  journal locks are taken as the store's owner, not the process owner
//   S4  two stores cannot write one table's journal: the second is refused as
//       a FOREIGN owner (40001), not let in as the same process
//   S5  destroying a store closes its journal and returns its lock, so the
//       other store can then open it
//
// WM-4a (AIF-177) adds history mode's two counting rules:
//
//   H1  the write sequence does not wrap: 300 writes to one record get 1..300,
//       and the newest write is the one ranked highest (it used to wrap at 255)
//   H2  capacity counts records, not writes: one record takes more writes than
//       the buffer's record limit
//   H3  at the record limit a NEW record is refused and a known one is not
//
// WM-4b (AIF-177) adds the statement savepoint's two halves:
//
//   H4  drop_from(mark) removes exactly the writes made after the mark
//   H5  journal_truncate_to cuts the redo log back to its marked length, and
//       the next redo line lands after the cut
//
// Record-level writers (owner ruling 2026-12-19 PT) add journal slots:
//
//   J1  with allow_slot, a second store takes "<dbf>.tbj2" instead of a refusal
//   J2  a third takes "<dbf>.tbj3"; without allow_slot the refusal is unchanged
//   J3  journal_extra_slots lists the slots on disk, in order
//   J4  a committed log left in a slot with no live owner is NeedsRecovery,
//       seen by inspect and by other_journal_needs_recovery
//   J5  a live writer's own slot is not "another" journal needing recovery
//   J6  recovery on open replays the slot and removes it
//   J7  slot 1, freed, is taken again first

#include "cli/table_state.hpp"
#include "xbase.hpp"
#include "xbase/dbf_create.hpp"
#include "xbase_locks.hpp"

#include <filesystem>
#include <iostream>
#include <string>
#include <vector>

namespace fs = std::filesystem;
namespace tbl = dottalk::table;

namespace {

int g_checks = 0;
int g_failed = 0;
constexpr int kDeclaredMarkers = 27;

void check(bool ok, const std::string& marker, const std::string& detail) {
    ++g_checks;
    std::cout << marker << ":" << (ok ? ".T." : ".F.") << "\n";
    if (!ok) {
        ++g_failed;
        std::cerr << "FAIL: " << marker << " -- " << detail << "\n";
    }
}

bool make_table(const fs::path& path, std::string& err) {
    xbase::dbf_create::FieldSpec id;
    id.name = "ID"; id.type = 'N'; id.len = 6; id.dec = 0;
    return xbase::dbf_create::create_dbf(
        path.string(), std::vector<xbase::dbf_create::FieldSpec>{id},
        xbase::dbf_create::Flavor::X64, err);
}

void stage(int area0, std::uint64_t recno, const std::string& value) {
    tbl::set_enabled(area0, true);
    tbl::get_tb(area0).add_change(recno, tbl::CHANGE_UPDATE, nullptr, 1, value);
}

} // namespace

int main() {
    std::error_code ec;
    const fs::path root = fs::temp_directory_path(ec) / "dottalkpp_wm3d_store";
    fs::remove_all(root, ec);
    fs::create_directories(root, ec);

    // The CLI's store holds something in area 0 before any connection exists.
    stage(0, 1, "CLI");

    auto a = tbl::create_table_state_store(xbase::locks::new_owner());
    auto b = tbl::create_table_state_store(xbase::locks::new_owner());

    {
        tbl::TableStateStoreScope in_a(a.get());
        check(!tbl::is_enabled(0) && tbl::get_tb_const(0).empty(),
              "WM3D_S0_new_store_is_empty", "a created store saw the CLI's area 0");
        stage(0, 7, "A");
    }
    check(tbl::get_tb_const(0).changes.size() == 1 &&
              tbl::get_tb_const(0).changes.begin()->first == 1,
          "WM3D_S1_default_store_unchanged", "the CLI's area 0 changed while A staged");
    {
        tbl::TableStateStoreScope in_a(a.get());
        check(tbl::get_tb_const(0).changes.size() == 1 &&
                  tbl::get_tb_const(0).changes.begin()->first == 7,
              "WM3D_S1_store_keeps_its_own_buffer", "A lost or mixed its area 0 buffer");
        {
            tbl::TableStateStoreScope in_b(b.get());
            check(tbl::get_tb_const(0).empty(), "WM3D_S2_nested_scope_switches",
                  "B saw A's buffer");
        }
        check(tbl::get_tb_const(0).changes.size() == 1,
              "WM3D_S2_inner_scope_restores_outer", "leaving B did not restore A");
    }

    {
        tbl::TableStateStoreScope in_a(a.get());
        check(tbl::store_lock_owner().id != xbase::locks::current_owner().id,
              "WM3D_S3_store_has_its_own_owner", "A locks as the process owner");
    }
    check(tbl::store_lock_owner().id == xbase::locks::current_owner().id,
          "WM3D_S3_default_store_is_the_process", "the CLI's store changed owner");

    // S4/S5: one table, one journal; A writes it, B must be refused.
    const fs::path dbf = root / "WM3D.dbf";
    std::string err;
    if (!make_table(dbf, err)) {
        std::cerr << "FAIL: fixture table could not be built (" << err << ")\n";
        return 1;
    }
    bool a_opened = false;
    {
        tbl::TableStateStoreScope in_a(a.get());
        tbl::set_persistence_mode(1, tbl::BufferPersistenceMode::RamJournal);
        a_opened = tbl::journal_note_buffer_on(1, dbf.string());
    }
    check(a_opened, "WM3D_S4_first_store_opens_the_journal", "A could not open its journal");
    {
        tbl::TableStateStoreScope in_b(b.get());
        tbl::set_persistence_mode(1, tbl::BufferPersistenceMode::RamJournal);
        tbl::JournalOpenRefusal refusal;
        const bool b_opened = tbl::journal_note_buffer_on(1, dbf.string(), &refusal);
        check(!b_opened, "WM3D_S4_second_store_is_refused", "B opened the journal A is writing");
        check(refusal.cause == tbl::JournalOpenCause::ForeignOwner,
              "WM3D_S4_refused_as_foreign_owner",
              "cause was " + std::to_string(static_cast<int>(refusal.cause)) + ": " + refusal.reason);
    }
    {
        // The CLI's own store is a third party to A's journal too.
        tbl::set_persistence_mode(2, tbl::BufferPersistenceMode::RamJournal);
        tbl::JournalOpenRefusal refusal;
        const bool cli_opened = tbl::journal_note_buffer_on(2, dbf.string(), &refusal);
        check(!cli_opened && refusal.cause == tbl::JournalOpenCause::ForeignOwner,
              "WM3D_S4_cli_store_is_refused_too", "the CLI's store borrowed A's journal");
        tbl::set_persistence_mode(2, tbl::BufferPersistenceMode::RamOnly);
    }

    a.reset();   // S5: closing a connection returns what it held
    {
        tbl::TableStateStoreScope in_b(b.get());
        const bool b_opened = tbl::journal_note_buffer_on(1, dbf.string());
        check(b_opened, "WM3D_S5_freed_journal_opens_for_another_store",
              "B still refused after A was destroyed");
        (void)tbl::journal_note_rollback(1);
    }
    b.reset();

    // ---- J1..J7: one journal per writer (record-level writers) -------------
    {
        const fs::path jdbf = root / "WMJS.dbf";
        if (!make_table(jdbf, err)) {
            std::cerr << "FAIL: slot fixture table could not be built (" << err << ")\n";
            return 1;
        }
        {
            xbase::DbArea fill; fill.open(jdbf.string());
            fill.appendBlank(); fill.appendBlank(); fill.close();
        }
        const std::string slot2 = tbl::journal_slot_path(jdbf.string(), 2);
        const std::string slot3 = tbl::journal_slot_path(jdbf.string(), 3);
        auto w1 = tbl::create_table_state_store(xbase::locks::new_owner());
        auto w2 = tbl::create_table_state_store(xbase::locks::new_owner());
        auto w3 = tbl::create_table_state_store(xbase::locks::new_owner());
        auto open_in = [&](tbl::TableStateStore* st, bool allow, tbl::JournalOpenRefusal* r) {
            tbl::TableStateStoreScope in(st);
            tbl::set_persistence_mode(0, tbl::BufferPersistenceMode::RamJournal);
            return tbl::journal_note_buffer_on(0, jdbf.string(), r, allow);
        };
        tbl::JournalOpenRefusal r;
        const bool o1 = open_in(w1.get(), true, &r);
        const bool o2 = open_in(w2.get(), true, &r);
        check(o1 && o2 && fs::exists(jdbf.string() + ".tbj") && fs::exists(slot2),
              "RLJ_J1_second_writer_takes_slot_2", "slot 2 not taken: " + r.reason);
        const bool plain = open_in(w3.get(), false, &r);
        const bool plain_refused = !plain && r.cause == tbl::JournalOpenCause::ForeignOwner;
        const bool o3 = open_in(w3.get(), true, &r);
        check(plain_refused && o3 && fs::exists(slot3), "RLJ_J2_third_takes_slot_3_plain_refused",
              "plain refused " + std::to_string(plain_refused) + ", slot 3 " + std::to_string(o3));
        const auto extra = tbl::journal_extra_slots(jdbf.string());
        check(extra.size() == 2 && extra[0] == slot2 && extra[1] == slot3,
              "RLJ_J3_extra_slots_listed_in_order", "listed " + std::to_string(extra.size()));
        // w3 commits a change to record 2 and "crashes": its store goes away
        // with the C marker on disk.
        bool w3_ok = false;
        {
            tbl::TableStateStoreScope in(w3.get());
            tbl::set_enabled(0, true);
            tbl::ChangeEntry e;
            e.recno = 2;
            e.dirty_flags = tbl::CHANGE_UPDATE;
            e.priority = tbl::get_tb(0).add_change(2, tbl::CHANGE_UPDATE, nullptr, 1, "77");
            e.new_values[1] = "77";
            w3_ok = tbl::journal_note_change(0, e) && tbl::journal_begin_commit(0);
        }
        w3.reset();
        const bool needs = fs::exists(slot3) &&
            tbl::inspect_table_buffer_journal(jdbf.string()) == tbl::JournalOnOpen::NeedsRecovery &&
            tbl::other_journal_needs_recovery(jdbf.string(), jdbf.string() + ".tbj");
        check(w3_ok && needs, "RLJ_J4_crashed_slot_needs_recovery",
              std::string("commit ") + (w3_ok ? "ok" : "failed") + ", slot 3 " +
                  (fs::exists(slot3) ? "kept" : "gone"));
        check(tbl::other_journal_needs_recovery(jdbf.string(), slot3) == false,
              "RLJ_J5_own_slot_is_not_another", "the crashed slot counted against itself");
        w1.reset();
        w2.reset();
        bool replayed = false;
        std::string val;
        {
            xbase::DbArea rec; rec.open(jdbf.string());
            tbl::RecoverStats st;
            replayed = tbl::recover_table_buffer_journal(rec, &st) && st.applied == 1;
            rec.gotoRec64(2); rec.readCurrent();
            val = rec.get(1);
            rec.close();
        }
        const bool trimmed = val.find("77") != std::string::npos;
        check(replayed && trimmed && !fs::exists(slot3) && !fs::exists(slot3 + ".lock"),
              "RLJ_J6_recovery_replays_the_slot",
              "replayed " + std::to_string(replayed) + ", value '" + val + "'");
        auto w4 = tbl::create_table_state_store(xbase::locks::new_owner());
        const bool o4 = open_in(w4.get(), true, &r);
        bool slot1 = false;
        {
            tbl::TableStateStoreScope in(w4.get());
            slot1 = o4 && fs::exists(jdbf.string() + ".tbj.lock");
            (void)tbl::journal_note_rollback(0);
        }
        w4.reset();
        check(slot1, "RLJ_J7_freed_slot_1_taken_first", "slot 1 not reused: " + r.reason);
    }

    // ---- H1..H3: history mode's sequence and capacity (WM-4a) ---------------
    auto h = tbl::create_table_state_store(xbase::locks::new_owner());
    {
        tbl::TableStateStoreScope in_h(h.get());
        tbl::set_enabled(0, true);
        auto& tb = tbl::get_tb(0);
        tb.history_enabled = true;

        std::uint64_t last = 0;
        bool rising = true;
        for (int i = 1; i <= 300; ++i) {
            const std::uint64_t seq =
                tb.add_change(1, tbl::CHANGE_UPDATE, nullptr, 1, std::to_string(i));
            if (seq <= last) rising = false;
            last = seq;
        }
        const tbl::ChangeEntry* newest = nullptr;
        for (const auto& kv : tb.changes) {
            if (!newest || kv.second.priority > newest->priority) newest = &kv.second;
        }
        const std::string newest_value =
            newest && newest->new_values.count(1) ? newest->new_values.at(1) : "<none>";
        check(rising && last == 300 && newest_value == "300", "WM4A_H1_sequence_does_not_wrap",
              "last sequence " + std::to_string(last) + ", newest value '" + newest_value + "'");

        const std::size_t limit = tbl::TableBuffer::kMaxChanges;
        bool all_taken = true;
        for (std::size_t i = 300; i < limit + 5; ++i) {
            if (tb.add_change(1, tbl::CHANGE_UPDATE, nullptr, 1, "x") == 0) { all_taken = false; break; }
        }
        check(all_taken && tb.changes.size() == limit + 5, "WM4A_H2_capacity_counts_records",
              "one record took " + std::to_string(tb.changes.size()) + " writes of " +
                  std::to_string(limit + 5));

        for (std::uint64_t r = 2; r <= limit; ++r) {
            (void)tb.add_change(r, tbl::CHANGE_UPDATE, nullptr, 1, "y");
        }
        const bool new_refused = tb.add_change(limit + 1, tbl::CHANGE_UPDATE, nullptr, 1, "z") == 0;
        const bool known_taken = tb.add_change(2, tbl::CHANGE_UPDATE, nullptr, 1, "w") != 0;
        std::cout << "\n";   // the refusal warning ends without one
        check(new_refused && known_taken, "WM4A_H3_limit_refuses_only_new_records",
              std::string("new refused ") + (new_refused ? "yes" : "no") + ", known taken " +
                  (known_taken ? "yes" : "no"));
    }
    h.reset();

    // ---- H4/H5: the statement savepoint (WM-4b) ------------------------------
    const fs::path dbf2 = root / "WM4B.dbf";
    if (!make_table(dbf2, err)) {
        std::cerr << "FAIL: second fixture table could not be built (" << err << ")\n";
        return 1;
    }
    auto sp = tbl::create_table_state_store(xbase::locks::new_owner());
    {
        tbl::TableStateStoreScope in_sp(sp.get());
        tbl::set_enabled(0, true);
        tbl::set_history_enabled(0, true);
        tbl::set_persistence_mode(0, tbl::BufferPersistenceMode::RamJournal);
        const bool opened = tbl::journal_note_buffer_on(0, dbf2.string());
        auto& tb = tbl::get_tb(0);
        auto write = [&](std::uint64_t recno, const std::string& v) {
            tbl::ChangeEntry e;
            e.recno = recno;
            e.dirty_flags = tbl::CHANGE_UPDATE;
            e.priority = tb.add_change(recno, tbl::CHANGE_UPDATE, nullptr, 1, v);
            e.new_values[1] = v;
            return tbl::journal_note_change(0, e);
        };
        const fs::path log = dbf2.string() + ".tbj";
        bool ok = opened && write(1, "A") && write(2, "B");
        const std::uint64_t mark = tb.next_priority;
        const tbl::JournalMark jm = tbl::journal_mark(0);   // flushes the log
        const auto size_at_mark = fs::file_size(log, ec);
        ok = ok && write(1, "C") && write(3, "D");
        const std::size_t dropped = tb.drop_from(mark);
        tbl::ChangeEntry folded;
        const bool r1 = tb.fold_record(1, folded);
        check(ok && dropped == 2 && tb.changes.size() == 2 && r1 && folded.new_values[1] == "A" &&
                  tb.changes.find(3) == tb.changes.end(),
              "WM4B_H4_drop_from_removes_the_statement",
              "dropped " + std::to_string(dropped) + ", left " + std::to_string(tb.changes.size()));

        const bool cut = jm.valid && jm.journaling && tbl::journal_truncate_to(0, jm);
        const auto size_after_cut = fs::file_size(log, ec);
        const bool rewritten = write(4, "E");
        (void)tbl::journal_mark(0);                         // flush the new line
        const auto size_after_write = fs::file_size(log, ec);
        (void)tbl::journal_note_rollback(0);
        check(cut && size_at_mark > 0 && size_after_cut == size_at_mark && rewritten &&
                  size_after_write > size_at_mark,
              "WM4B_H5_journal_cut_to_its_mark",
              "size at mark " + std::to_string(size_at_mark) + ", after cut " +
                  std::to_string(size_after_cut) + ", after write " +
                  std::to_string(size_after_write));

        // H6: a mark belongs to the log it was taken in, not to a later one.
        tbl::set_enabled(0, true);
        const bool again = tbl::journal_note_buffer_on(0, dbf2.string()) && write(1, "F");
        check(again && jm.valid && !tbl::journal_truncate_to(0, jm),
              "SVPT_H6_mark_of_an_older_log_is_refused", "a cut used an offset from a closed log");
        const tbl::JournalMark decided = tbl::journal_mark(0);
        const bool marked = tbl::journal_begin_commit(0);
        check(marked && !tbl::journal_truncate_to(0, decided),
              "SVPT_H7_a_decided_log_is_not_cut", "the COMMIT marker could be cut away");
        (void)tbl::journal_note_rollback(0);
    }
    sp.reset();

    // ---- H8: history turned off while versions wait ---------------------------
    {
        tbl::TableBuffer tb;
        tb.history_enabled = true;
        (void)tb.add_change(1, tbl::CHANGE_UPDATE, nullptr, 1, "10");
        (void)tb.add_change(1, tbl::CHANGE_UPDATE, nullptr, 1, "11");
        tb.history_enabled = false;
        (void)tb.add_change(1, tbl::CHANGE_UPDATE, nullptr, 1, "12");
        const std::string got = tb.changes.size() == 1 ? tb.changes.begin()->second.new_values[1] : "<several>";
        check(got == "12", "SVPT_H8_the_newest_write_wins_after_history_off", "kept '" + got + "'");
    }

    tbl::reset_all();
    fs::remove_all(root, ec);

    if (g_checks != kDeclaredMarkers) {
        std::cerr << "FAIL: WM3D_MARKER_COUNT -- ran " << g_checks << " of "
                  << kDeclaredMarkers << " declared markers\n";
        return 1;
    }
    std::cout << "TABLE STATE STORE: " << (g_failed ? "FAIL" : "PASS") << " -- "
              << (g_checks - g_failed) << " of " << g_checks << " marker(s)\n";
    return g_failed ? 1 : 0;
}
