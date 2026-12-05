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
constexpr int kDeclaredMarkers = 12;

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
