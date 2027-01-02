// @dottalk.file v1
// subsystem: bindings
// layer: test
// owns: a cached write table whose file was replaced by a VFP table is refused on reopen
// project: project.x64base.odbc
// lane: AIF-177
// owner: member.derald
// status: experimental
// DQ-0477 (found in the review of PR 1366). A read-write session keeps each
// table it wrote and reopens it in place on its next use. That reopen did not
// check the version byte again, so when the file had been replaced outside the
// session by a VFP table of the same name, DELETE and UPDATE changed the VFP
// rows, although a VFP table opened fresh is read-only over ODBC.
#include "session/session.hpp"
#include "fixture.hpp"
#include "xbase.hpp"
#include "xbase/dbf_create.hpp"
#include <chrono>
#include <filesystem>
#include <iostream>
#include <stdexcept>
namespace fs = std::filesystem;
static int failed = 0;
static void check(const std::string& what, bool ok) {
    std::cout << (ok ? "ok   " : "FAIL ") << what << "\n";
    if (!ok) ++failed;
}
// The number of changed rows, or the refusal.
static std::string run(x64odbc::Session& s, const std::string& sql) {
    const auto r = s.execute_dml(sql);
    std::string out = r.has_error() ? "refused" : std::to_string(r.affected);
    for (const auto& d : r.diagnostics) if (!d.text.empty()) { out += ": " + d.text; break; }
    std::cout << "  " << sql << " => " << out << "\n";
    return out;
}
static bool refused_as_foreign(const std::string& result) {
    return result.rfind("refused", 0) == 0 &&
           result.find("is not an x64 table") != std::string::npos;
}
static void make_x64(const fs::path& root) {
    std::string error;
    if (!xbase::dbf_create::create_dbf((root / "vfpmemo.dbf").string(),
            {{"ID", 'N', 4, 0}, {"NOTES", 'M', 8, 0, "", true}},
            xbase::dbf_create::Flavor::X64, error)) throw std::runtime_error(error);
}
// Write `data` over the file at `p` in place. The session keeps the table it
// wrote open, and on Windows an open file cannot be deleted, so the file is
// rewritten, not removed and copied.
static void overwrite(const fs::path& p, const std::string& data) {
    std::ofstream out(p, std::ios::binary | std::ios::trunc);
    if (!out) throw std::runtime_error("cannot rewrite " + p.string());
    out.write(data.data(), static_cast<std::streamsize>(data.size()));
    if (!out) throw std::runtime_error("cannot write " + p.string());
}
// Replace the table vfpmemo in `root` by the VFP table of `src`: the .dbf is
// rewritten in place, the VFP .fpt is written, and the x64 memo file is left
// as it is.
static void swap_to_vfp(const fs::path& root, const fs::path& src) {
    overwrite(root / "vfpmemo.dbf", sql_bytes(src / "vfpmemo.dbf"));
    overwrite(root / "vfpmemo.fpt", sql_bytes(src / "vfpmemo.fpt"));
}
// Put an x64 table vfpmemo with one row (ID 1) in place of the VFP table.
static void swap_to_x64(const fs::path& root) {
    fs::remove(root / "vfpmemo.fpt");
    make_x64(root);
    xbase::DbArea a; a.open((root / "vfpmemo.dbf").string());
    if (!(a.appendBlank() && a.set(1, "1") && a.writeCurrent())) throw std::runtime_error("x64 row");
    a.close();
}
static bool unchanged(const fs::path& root, const std::string& dbf, const std::string& fpt) {
    return dbf == sql_bytes(root / "vfpmemo.dbf") && fpt == sql_bytes(root / "vfpmemo.fpt");
}
int main() {
    const fs::path base = fs::temp_directory_path() /
        ("odbc-reopen-format-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    const fs::path src = base / "src";
    fs::create_directories(src);
    try {
        vfp_fpt_fixture(src, "legacy", "general");

        // Control: a VFP table the session never wrote is refused.
        {
            const fs::path fresh = base / "fresh";
            fs::create_directories(fresh);
            fs::copy_file(src / "vfpmemo.dbf", fresh / "vfpmemo.dbf");
            fs::copy_file(src / "vfpmemo.fpt", fresh / "vfpmemo.fpt");
            x64odbc::Session s(fresh, true);
            const auto dbf = sql_bytes(fresh / "vfpmemo.dbf"), fpt = sql_bytes(fresh / "vfpmemo.fpt");
            check("fresh VFP table: DELETE refused", refused_as_foreign(run(s, "DELETE FROM vfpmemo WHERE ID >= 1")));
            check("fresh VFP table: files unchanged", unchanged(fresh, dbf, fpt));
        }

        // The defect: the session wrote the x64 table, then the file was
        // replaced by the VFP table. Auto-commit and manual-commit mode.
        for (int manual = 0; manual < 2; ++manual) {
            const std::string mode = manual ? "manual commit" : "auto commit";
            const fs::path dir = base / (manual ? "cached-manual" : "cached-auto");
            fs::create_directories(dir);
            make_x64(dir);
            x64odbc::Session s(dir, true);
            s.set_manual_commit(manual != 0);
            check(mode + ": INSERT into the x64 table", run(s, "INSERT INTO vfpmemo (ID, NOTES) VALUES (1, 'x64 memo')").rfind("1", 0) == 0);
            if (manual) s.end_transaction(true);
            swap_to_vfp(dir, src);
            const auto dbf = sql_bytes(dir / "vfpmemo.dbf"), fpt = sql_bytes(dir / "vfpmemo.fpt");
            check(mode + ": cached table replaced by VFP: UPDATE refused", refused_as_foreign(run(s, "UPDATE vfpmemo SET ID = 9 WHERE ID = 2")));
            check(mode + ": cached table replaced by VFP: DELETE refused", refused_as_foreign(run(s, "DELETE FROM vfpmemo WHERE ID = 1")));
            check(mode + ": cached table replaced by VFP: DELETE all refused", refused_as_foreign(run(s, "DELETE FROM vfpmemo WHERE ID >= 1")));
            if (manual) s.end_transaction(false);
            check(mode + ": cached table replaced by VFP: files unchanged", unchanged(dir, dbf, fpt));

            // Put the x64 table back: the same session writes it again.
            swap_to_x64(dir);
            check(mode + ": x64 table put back: DELETE works again", run(s, "DELETE FROM vfpmemo WHERE ID = 1").rfind("1", 0) == 0);
            if (manual) s.end_transaction(true);
        }

        // Control: an unchanged x64 table is still reopened and written.
        {
            const fs::path dir = base / "same";
            fs::create_directories(dir);
            make_x64(dir);
            x64odbc::Session s(dir, true);
            check("x64 unchanged: INSERT", run(s, "INSERT INTO vfpmemo (ID) VALUES (1), (2)").rfind("2", 0) == 0);
            check("x64 unchanged: UPDATE on reopen", run(s, "UPDATE vfpmemo SET ID = 7 WHERE ID = 2").rfind("1", 0) == 0);
            check("x64 unchanged: DELETE on reopen", run(s, "DELETE FROM vfpmemo WHERE ID = 1").rfind("1", 0) == 0);
        }
    } catch (const std::exception& e) {
        std::cerr << "exception: " << e.what() << "\n";
        ++failed;
    }
    std::error_code ec;
    fs::remove_all(base, ec);
    std::cout << (failed ? "FAILED " : "PASSED ") << failed << " failed\n";
    return failed ? 1 : 0;
}
