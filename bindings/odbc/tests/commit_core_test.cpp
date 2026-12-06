// @dottalk.file v1
// subsystem: bindings
// layer: test
// owns: the commit and rollback bodies run without the shell, lines to a sink
// project: project.x64base.odbc
// lane: AIF-177
// owner: member.derald
// status: experimental
//
// WM-3e-2b (AIF-177). The commit protocol and the rollback discard moved out of
// cmd_commit.cpp and cmd_rollback.cpp into files the driver compiles. This is
// the first program with no shell to link and run them:
//
//   C1  a staged update commits through cli::commit::commit_one: verdict
//       Complete, one record applied, the value is on disk
//   C2  every line the commit printed went to the caller's sink, none to stdout
//   R1  a staged update discarded through cli::rollback::rollback_slot: one
//       change discarded, the value on disk unchanged
//   R2  the rollback's line went to the sink
//   G1  commit_group with one member commits through the group log, which
//       lives under the SYS slot this program sets

#include "cli/table_buffer.hpp"
#include "cli/table_state.hpp"
#include "xbase.hpp"
#include "xbase/dbf_create.hpp"
#include "xbase_locks.hpp"
#include "common/path_state.hpp"

#include <chrono>
#include <filesystem>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;
namespace tbl = dottalk::table;

namespace {

int g_failed = 0;

void check(bool ok, const std::string& marker, const std::string& detail) {
    std::cout << marker << ":" << (ok ? ".T." : ".F.") << "\n";
    if (!ok) {
        ++g_failed;
        std::cerr << "FAIL: " << marker << " -- " << detail << "\n";
    }
}

std::string trimmed(std::string s) {
    while (!s.empty() && s.back() == ' ') s.pop_back();
    while (!s.empty() && s.front() == ' ') s.erase(s.begin());
    return s;
}

std::string field1_on_disk(const fs::path& path) {
    xbase::DbArea a;
    a.open(path.string());
    if (!a.gotoRec(1) || !a.readCurrent()) return "<unreadable>";
    return trimmed(a.get(1));
}

} // namespace

int main() {
    std::error_code ec;
    const fs::path root = fs::temp_directory_path(ec) /
        ("odbc_commit_core_" +
         std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::create_directories(root, ec);
    const fs::path table = root / "cc.dbf";

    std::string err;
    xbase::dbf_create::FieldSpec id;
    id.name = "ID"; id.type = 'N'; id.len = 6; id.dec = 0;
    if (!xbase::dbf_create::create_dbf(table.string(),
                                       std::vector<xbase::dbf_create::FieldSpec>{id},
                                       xbase::dbf_create::Flavor::X64, err)) {
        std::cerr << "create failed: " << err << "\n";
        return 2;
    }
    {
        xbase::DbArea a;
        a.open(table.string());
        if (!a.appendBlank() || !a.set(1, "1") || !a.writeCurrent()) {
            std::cerr << "seed row failed\n";
            return 2;
        }
    }

    // The group log is an engine table under the SYS slot. A host with no
    // shell has to name that directory itself: unset, the decision row has
    // nowhere to go and the group aborts at the decision (measured; 3e-3 gives
    // the driver connection its own).
    fs::create_directories(root / "sys", ec);
    dottalk::paths::set_slot(dottalk::paths::Slot::SYS, root / "sys");

    // The rest runs in a store of its own, as a connection would (WM-3d).
    auto store = tbl::create_table_state_store(xbase::locks::new_owner());
    {
        const tbl::TableStateStoreScope scope(store.get());
        xbase::DbArea area;
        area.open(table.string());
        const int slot = 0;

        // ---- C1 / C2: commit_one --------------------------------------------
        tbl::set_enabled(slot, true);
        tbl::get_tb(slot).add_change(1, tbl::CHANGE_UPDATE, nullptr, 1, "42");

        std::ostringstream sink;
        cli::commit::CommitOptions options;
        options.talk = true;
        options.out  = &sink;

        std::ostringstream captured;
        auto* prior = std::cout.rdbuf(captured.rdbuf());
        const cli::commit::Outcome c = cli::commit::commit_one(area, slot, options);
        std::cout.rdbuf(prior);

        check(c.verdict == cli::commit::Verdict::Complete && c.applied_ok == 1,
              "WM3E2B_C1_commit_one_complete",
              "verdict " + std::to_string(static_cast<int>(c.verdict)) +
                  ", applied_ok " + std::to_string(c.applied_ok));
        check(field1_on_disk(table) == "42", "WM3E2B_C1_value_on_disk",
              "record 1 holds '" + field1_on_disk(table) + "'");
        check(sink.str().find("COMMIT") != std::string::npos && captured.str().empty(),
              "WM3E2B_C2_commit_lines_to_sink",
              "sink '" + sink.str() + "', stdout '" + captured.str() + "'");

        // ---- R1 / R2: rollback_slot -----------------------------------------
        tbl::get_tb(slot).add_change(1, tbl::CHANGE_UPDATE, nullptr, 1, "77");
        std::ostringstream rsink;
        cli::rollback::Outcome r;
        prior = std::cout.rdbuf(captured.rdbuf());
        cli::rollback::rollback_slot(slot, r, &rsink);
        std::cout.rdbuf(prior);

        check(r.discarded_changes == 1 && tbl::get_tb_const(slot).empty() &&
                  field1_on_disk(table) == "42",
              "WM3E2B_R1_rollback_discards",
              "discarded " + std::to_string(r.discarded_changes));
        check(rsink.str().find("ROLLBACK") != std::string::npos && captured.str().empty(),
              "WM3E2B_R2_rollback_line_to_sink",
              "sink '" + rsink.str() + "', stdout '" + captured.str() + "'");

        // ---- G1: commit_group, one member -----------------------------------
        tbl::get_tb(slot).add_change(1, tbl::CHANGE_UPDATE, nullptr, 1, "99");
        std::ostringstream gsink;
        cli::commit::CommitOptions goptions;
        goptions.out = &gsink;
        const cli::commit::GroupCommitResult g =
            cli::commit::commit_group({cli::commit::GroupMember{&area, slot}}, goptions);
        check(g.committed && g.members == 1 && g.applied_ok == 1 &&
                  field1_on_disk(table) == "99",
              "WM3E2B_G1_group_commit",
              "committed " + std::to_string(g.committed) + ", error '" + g.error + "'");
    }
    store.reset();
    fs::remove_all(root, ec);

    std::cout << (g_failed == 0 ? "WM3E2B COMMIT CORE: PASS" : "WM3E2B COMMIT CORE: FAIL")
              << "\n";
    return g_failed == 0 ? 0 : 1;
}
