// @dottalk.file v1
// subsystem: session
// layer: test
// owns: native x64 two-session isolation spike
// project: project.x64base.odbc
// lane: AIF-177
// owner: member.derald
// status: experimental
// @dottalk.contract X64BASE_ODBC_SPIKE_CONTRACT_V1
#include "session/session.hpp"
#include "xbase.hpp"
#include "xbase/dbf_create.hpp"
#include "xbase_locks.hpp"
#ifndef _WIN32
#include <unistd.h>   // geteuid: root ignores permission bits
#endif
#include <chrono>
#include <fstream>
#include <iostream>
#include <iterator>

namespace fs = std::filesystem;
using namespace x64odbc;
void require(bool ok, const char* message) { if (!ok) throw std::runtime_error(message); }
template<class F> void expect(Code code, F fn) {
    try { fn(); } catch (const Error& e) { require(e.code == code, "Wrong diagnostic code"); return; }
    throw std::runtime_error("Expected operation to fail");
}
std::string bytes(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    require(bool(in), "Cannot read fixture snapshot");
    return {std::istreambuf_iterator<char>(in), {}};
}
void fixture(const fs::path& dir, std::int64_t seed) {
    fs::create_directory(dir);
    std::string error;
    require(xbase::dbf_create::create_dbf((dir / "rows.dbf").string(),
        {{"ID", 'N', 18, 0}, {"LABEL", 'C', 24, 0}},
        xbase::dbf_create::Flavor::X64, error), error.c_str());
    xbase::DbArea area;
    area.open((dir / "rows.dbf").string());
    for (int i = 0; i < 3; ++i) {
        require(area.appendBlank(), "append failed");
        require(area.set(1, std::to_string(seed + i)), "ID set failed");
        require(area.set(2, "row" + std::to_string(seed + i)), "LABEL set failed");
        require(area.writeCurrent(), "write failed");
    }
    area.close();
}
void check_row(const Row& r, std::int64_t id, std::uint64_t record) {
    require(r.record == record && r.cells.size() == 2, "Wrong record identity/shape");
    require(std::get<std::int64_t>(r.cells[0]) == id, "Cross-session numeric contamination");
    auto text = std::get<std::string>(r.cells[1]);
    while (!text.empty() && text.back() == ' ') text.pop_back();
    require(text == "row" + std::to_string(id), "Cross-session text contamination");
}
int main() {
    static_assert(sizeof(void*) == 8);
    const auto root = fs::temp_directory_path() / ("x64odbc-spike-" +
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    // Exclusive directory creation: never reuse or delete someone else's data.
    if (!fs::create_directory(root)) return 2;
    try {
        fixture(root / "a", 100);
        constexpr std::int64_t large_id = 4294967296LL;
        fixture(root / "b", large_id);
        std::string error;
        require(xbase::dbf_create::create_dbf((root / "a/unsupported.dbf").string(),
            {{"DAY", 'D', 8, 0}}, xbase::dbf_create::Flavor::X64, error), error.c_str());
        require(xbase::dbf_create::create_dbf((root / "a/blank.dbf").string(),
            {{"ID", 'N', 18, 0}}, xbase::dbf_create::Flavor::X64, error), error.c_str());
        { xbase::DbArea blank; blank.open((root / "a/blank.dbf").string());
          require(blank.appendBlank(), "blank fixture append failed"); blank.close(); }
        auto before_a = bytes(root / "a/rows.dbf");
        const auto before_b = bytes(root / "b/rows.dbf");
        {
            const auto path = root / "a/rows.dbf";
            xbase::DbArea writer;
            writer.open(path.string());
            require(!writer.isReadOnly(), "Legacy open changed access mode");
            require(xbase::locks::try_lock_table(writer), "Writer lock failed");
            {
                xbase::DbArea reader;
                reader.open(path.string(), xbase::DbArea::OpenMode::ReadOnly);
                require(reader.isReadOnly(), "Read-only mode missing");
                require(reader.supports(xbase::AreaCapability::ReadRows), "Reader lost read capability");
                require(!reader.supports(xbase::AreaCapability::WriteRows) &&
                    !reader.supports(xbase::AreaCapability::DeleteRows), "Reader advertises mutations");
                require(!xbase::locks::try_lock_table(reader, &error), "Reader acquired table write lock");
                require(!xbase::locks::try_lock_record(reader, 1, &error), "Reader acquired record write lock");
                const auto count = reader.recCount64();
                const auto initial = reader.get(1);
                require(!reader.appendBlank() && reader.recCount64() == count, "Read-only append changed count");
                require(!reader.deleteCurrent() && !reader.isDeleted(), "Read-only delete changed state");
                require(!reader.replaceFieldStored(1, "123", &error) && error == "table is read-only",
                    "Read-only replacement not rejected");
                require(!reader.replaceFieldNull(1, true, &error), "Read-only null replacement accepted");
                require(reader.get(1) == initial, "Rejected replacement changed buffer");
                require(!reader.setFieldPrimaryDurable(1, true, &error), "Read-only metadata write accepted");
                require(reader.set(1, "123") && !reader.writeCurrent(), "Read-only record write accepted");
                // Even bypassing the high-level methods cannot write this stream.
                reader.io().seekp(0); reader.io().put('X'); reader.io().flush();
                require(bytes(path) == before_a, "Read-only stream changed disk bytes");
                reader.io().clear();
                require(reader.gotoRec64(1) && reader.readCurrent(), "Read failed after rejected write");
                require(reader.get(1) == initial, "Rejected write reached disk");
            }
            require(bytes(path) == before_a, "Read-only close flushed a raw write");
            require(xbase::locks::is_table_locked(writer), "Reader close released writer lock");
            writer.close();
            // An OS read-only file (Windows READONLY attribute, POSIX mode
            // without write bits; std::filesystem sets either) rejects a
            // writable open but admits our input-only stream. AIF-203 L1: one
            // portable path instead of SetFileAttributesW. Restore the
            // permissions even when an assertion fails.
            const auto perms = fs::status(path).permissions();
            fs::permissions(path, fs::perms::owner_write | fs::perms::group_write | fs::perms::others_write,
                fs::perm_options::remove);
            // POSIX root opens a file for writing whatever its mode, so the
            // writable-open control cannot be denied there; said, not hidden.
#ifndef _WIN32
            const bool privileged = ::geteuid() == 0;
#else
            const bool privileged = false;
#endif
            try {
                bool denied = false;
                try { xbase::DbArea rw; rw.open(path.string()); }
                catch (const std::exception&) { denied = true; }
                if (privileged)
                    std::cout << "NOTE: running as root; the writable-open denial control is not checked\n";
                else
                    require(denied, "Writable control unexpectedly opened read-only fixture");
                Session ro(root / "a"); Row row;
                require(ro.fetch(ro.open_table("rows"), row), "Adapter cannot read OS read-only fixture");
                check_row(row, 100, 1);
            } catch (...) { fs::permissions(path, perms); throw; }
            fs::permissions(path, perms);
            xbase::DbArea reopened;
            reopened.open(path.string(), xbase::DbArea::OpenMode::ReadOnly);
            reopened.close();
            reopened.open(path.string());
            require(!reopened.isReadOnly() && reopened.set(1, "100") && reopened.writeCurrent(),
                "Reopen retained read-only state");
            require(reopened.supports(xbase::AreaCapability::WriteRows) &&
                reopened.supports(xbase::AreaCapability::DeleteRows), "Writable reopen lost mutation capabilities");
        }
        // The writable-reopen control above really writes (the same value back),
        // and since DQ-0125 a write session moves the x64 header write
        // generation (file byte 72). Take the reference bytes again here, so
        // the check below is only about the read sessions that follow.
        before_a = bytes(root / "a/rows.dbf");
        {
            Session a(root / "a"), b(root / "b");
            auto ca = a.open_table("rows"), cb = b.open_table("rows");
            Row row;
            require(a.fetch(ca, row), "A row missing"); check_row(row, 100, 1);
            require(b.fetch(cb, row), "B row missing"); check_row(row, large_id, 1);
            require(a.fetch(ca, row), "A second row missing"); check_row(row, 101, 2);
            expect(Code::invalid_handle, [&] { b.fetch(ca, row); });
            expect(Code::invalid_path, [&] { a.open_table("../b/rows"); });
            expect(Code::invalid_path, [&] { a.open_table("missing"); });
            expect(Code::invalid_path, [&] { a.open_table("rows.dbf"); });
            expect(Code::unsupported, [&] { a.open_table("unsupported"); });
            auto blank = a.open_table("blank");
            expect(Code::conversion, [&] { a.fetch(blank, row); });
            require(row.cells.empty(), "Conversion failure exposed partial row");
            expect(Code::conversion, [&] { a.fetch(blank, row); });
            a.close_cursor(blank);
            auto second = b.open_table("rows");
            require(b.fetch(second, row), "Independent cursor missing"); check_row(row, large_id, 1);
            b.close_cursor(second);
            expect(Code::invalid_handle, [&] { b.fetch(second, row); });
            a.disconnect();
            expect(Code::closed, [&] { a.fetch(ca, row); });
            require(b.fetch(cb, row), "Closing A damaged B"); check_row(row, large_id + 1, 2);
            require(b.fetch(cb, row), "B third row missing"); check_row(row, large_id + 2, 3);
            require(!b.fetch(cb, row) && row.cells.empty(), "EOF retained stale row");
            require(!b.fetch(cb, row), "EOF not stable");
        }
        expect(Code::invalid_path, [&] { Session missing(root / "missing"); });
        for (int i = 0; i < 20; ++i) {
            Session repeat(root / "a"); Row row;
            require(repeat.fetch(repeat.open_table("rows"), row), "Repeated open failed");
            check_row(row, 100, 1);
        }
        require(before_a == bytes(root / "a/rows.dbf") && before_b == bytes(root / "b/rows.dbf"),
            "Read adapter changed fixture bytes");
        fs::remove_all(root); // exclusive fixture directory created above only
        std::cout << "PASS: native x64 sessions; OS read-only open; write/append/delete/replace/metadata/raw-stream refusal; reader close preserves writer lock; writable reopen; typed rows; cursor ownership; invalid input; EOF; unchanged DBF bytes\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "FAIL: " << e.what() << "\nFixtures retained at " << root << '\n';
        return 1;
    }
}
