// @dottalk.file v1
// subsystem: tests
// layer: test
// owns:
// project: project.x64base.runtime
// lane: OI-088
// owner: member.derald
// status: supported

// OI-088 (2026-12-12): the bulk append must write the bytes the per-row path writes.
//
// For each fixture table (x64, dBase/x32, VFP with NULLs and Varchar) this makes
// two working copies, appends the same rows to both -- one through the per-row
// path IMPORTSQL used before (appendBlank, readCurrent, set/setFieldNull,
// writeCurrent), one through bulkAppendBegin/StageRow/CommitRow/End with a small
// chunk so several chunks and a remainder are written -- and requires the two
// files to be byte-identical, RECCOUNT() included. The fixtures are never opened
// writable; the copies live in the temp directory and are removed.
//
// Bulk-write lane (owner rulings B-a/B-b, 2026-12-14 PT) widened it to what every
// multi-row writer will need from the one bulk path:
//   - deleted rows: CommitRow(true) against the per-row writeCurrent() +
//     deleteCurrent() that COPY TO AS, SORT TO and the field rewrite used;
//   - memo SLOTS copied as field bytes (x64 object ids, FoxPro 2.6, dBASE III
//     and VFP block pointers), the way the rewrite paths copy them;
//   - every x64 field type (X64_ALL_TYPES) and the VFP school tables;
//   - BulkAppendScope: leaving the scope without end() writes the same bytes.
#include "xbase.hpp"
#include "xbase/bulk_append_scope.hpp"

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#ifndef BULK_FIXTURE_ROOT
#error "BULK_FIXTURE_ROOT must be defined by the build"
#endif

namespace {

int g_failures = 0;

void check(bool ok, const std::string& what)
{
    if (ok) return;
    std::printf("  FAIL: %s\n", what.c_str());
    ++g_failures;
}

std::vector<char> slurp(const std::filesystem::path& p)
{
    std::ifstream f(p, std::ios::binary);
    return std::vector<char>((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
}

bool stage_copy(const std::filesystem::path& src, const std::filesystem::path& dst)
{
    namespace fs = std::filesystem;
    std::error_code ec;
    fs::permissions(dst, fs::perms::owner_write, fs::perm_options::add, ec); ec.clear();
    fs::remove(dst, ec); ec.clear();
    fs::copy_file(src, dst, fs::copy_options::overwrite_existing, ec);
    if (ec) return false;
    fs::permissions(dst, fs::perms::owner_write, fs::perm_options::add, ec);
    return !ec;
}

struct Row { std::vector<std::string> v; std::vector<bool> null; };

enum class Close { End, ScopeEnd, ScopeDtor };

void run_case(const std::string& rel, std::size_t rounds, std::size_t chunk_records,
              std::size_t delete_every = 0, Close close = Close::End)
{
    namespace fs = std::filesystem;
    std::error_code ec;
    const fs::path src = fs::path(BULK_FIXTURE_ROOT) / rel;
    std::printf("CASE %s (delete every %zu, close %d)\n", rel.c_str(), delete_every,
                static_cast<int>(close));
    if (!fs::exists(src)) { check(false, "fixture missing: " + src.string()); return; }

    const fs::path tmp = fs::temp_directory_path(ec);
    const std::string stem = fs::path(rel).stem().string();
    const fs::path a = tmp / ("x64base_bulk_rowwise_" + stem + src.extension().string());
    const fs::path b = tmp / ("x64base_bulk_chunked_" + stem + src.extension().string());
    if (!stage_copy(src, a) || !stage_copy(src, b)) { check(false, "stage copies"); return; }

    std::vector<Row> rows;
    std::size_t nf = 0, reclen = 0;
    try {
        xbase::DbArea s;
        s.open(src.string(), xbase::DbArea::OpenMode::ReadOnly);
        nf = static_cast<std::size_t>(s.fieldCount());
        reclen = static_cast<std::size_t>(s.recLength());
        for (std::uint64_t r = 1; r <= s.recCount64(); ++r) {
            if (!s.gotoRec64(r) || !s.readCurrent()) { check(false, "read source row"); return; }
            Row row;
            for (std::size_t i = 1; i <= nf; ++i) {
                const bool isnull = s.fieldIsNullFromBuffer(static_cast<int>(i));
                row.null.push_back(isnull);
                row.v.push_back(isnull ? std::string() : s.get(static_cast<int>(i)));
            }
            rows.push_back(std::move(row));
        }
    } catch (const std::exception& e) { check(false, std::string("read source: ") + e.what()); return; }
    if (rows.empty()) { check(false, "source has no rows"); return; }

    auto apply = [&](xbase::DbArea& t, const Row& row) {
        for (std::size_t i = 0; i < nf; ++i) {
            if (row.null[i]) check(t.setFieldNull(static_cast<int>(i + 1), true), "setFieldNull");
            else             check(t.set(static_cast<int>(i + 1), row.v[i]), "set");
        }
    };

    std::size_t appended = 0;
    try {
        xbase::DbArea t;
        t.open(a.string());
        for (std::size_t k = 0; k < rounds; ++k)
            for (const Row& row : rows) {
                check(t.appendBlank(), "appendBlank");
                check(t.readCurrent(), "readCurrent");
                apply(t, row);
                check(t.writeCurrent(), "writeCurrent");
                ++appended;
                if (delete_every && appended % delete_every == 0)
                    check(t.deleteCurrent(), "deleteCurrent");
            }
    } catch (const std::exception& e) { check(false, std::string("row-wise: ") + e.what()); }

    std::uint64_t last_recno = 0;
    std::string last_first_field;
    try {
        xbase::DbArea t;
        t.open(b.string());
        std::size_t committed = 0;
        auto stage_all = [&]() {
            for (std::size_t k = 0; k < rounds; ++k)
                for (const Row& row : rows) {
                    check(t.bulkAppendStageRow(), "bulkAppendStageRow");
                    apply(t, row);
                    ++committed;
                    const bool del = delete_every && committed % delete_every == 0;
                    check(t.bulkAppendCommitRow(del), "bulkAppendCommitRow");
                }
        };
        if (close == Close::End) {
            check(t.bulkAppendBegin(reclen * chunk_records), "bulkAppendBegin");
            check(t.bulkAppendActive(), "bulkAppendActive after Begin");
            stage_all();
            check(t.bulkAppendEnd(), "bulkAppendEnd");
        } else {
            xbase::BulkAppendScope scope(t, reclen * chunk_records);
            check(scope.ok(), "BulkAppendScope ok");
            check(t.bulkAppendActive(), "bulkAppendActive inside the scope");
            stage_all();
            if (close == Close::ScopeEnd) {
                check(scope.end(), "BulkAppendScope end");
                check(scope.end(), "BulkAppendScope end, second call");
            }
        }
        check(!t.bulkAppendActive(), "bulkAppendActive after End");
        last_recno = t.recno64();
        if (close != Close::ScopeDtor) {
            last_first_field = t.get(1);
            check(last_recno == t.recCount64(), "End leaves the cursor on the last row");
        } else {
            check(t.gotoRec64(t.recCount64()) && t.readCurrent(), "read last row after scope");
            last_first_field = t.get(1);
        }
    } catch (const std::exception& e) { check(false, std::string("bulk: ") + e.what()); }

    const std::vector<char> ba = slurp(a), bb = slurp(b);
    std::size_t first_diff = 0;
    bool same = ba.size() == bb.size();
    for (std::size_t i = 0; same && i < ba.size(); ++i)
        if (ba[i] != bb[i]) { same = false; first_diff = i; }
    std::printf("  %zu source rows x %zu = %zu appended, record %zu bytes, chunk %zu records;"
                " files %zu / %zu bytes: %s\n",
                rows.size(), rounds, appended, reclen, chunk_records, ba.size(), bb.size(),
                same ? "IDENTICAL" : "DIFFERENT");
    if (!same && ba.size() == bb.size())
        std::printf("  first differing byte at offset %zu\n", first_diff);
    check(same, rel + ": bulk and row-wise files must be byte-identical");
    check(last_first_field == rows.back().v[0] || rows.back().null[0],
          "the cursor's row after End is the last row appended");

    fs::remove(a, ec); ec.clear();
    fs::remove(b, ec);
}

} // namespace

int main()
{
    std::printf("OI-088 -- bulk append writes the bytes the per-row append writes\n");
    run_case("dottalkpp/data/dbf/x64/ENROLL.dbf", 3, 7);
    run_case("dottalkpp/data/dbf/x32/ENROLL.dbf", 3, 7);
    run_case("tools/vfp/fixtures/nullfix.DBF", 9, 4);
    run_case("dottalkpp/data/dbf/x64/ENROLL.dbf", 1, 100000);   // one partial chunk
    // Deleted rows, every flavor the rewrite paths write.
    run_case("dottalkpp/data/dbf/x64/ENROLL.dbf", 2, 7, 3);
    run_case("dottalkpp/data/dbf/x32/ENROLL.dbf", 2, 7, 3);
    run_case("dottalkpp/data/dbf/vfp/STUDENTS.dbf", 2, 13, 5);
    run_case("tools/vfp/fixtures/nullfix.DBF", 9, 4, 2);
    run_case("dottalkpp/data/dbf/dev/X64_ALL_TYPES.dbf", 7, 3, 4);
    // Memo slots copied as field bytes (the store travels separately).
    run_case("dottalkpp/data/dbf/memo/MEMO_X64.dbf", 9, 2, 3);
    run_case("dottalkpp/data/dbf/memo/MEMO_MAINT.dbf", 5, 2, 2);
    run_case("dottalkpp/data/dbf/memo/MEMO_VFP.dbf", 9, 2, 3);
    run_case("dottalkpp/data/dbf/memo/MEMO_FOX26.dbf", 9, 2, 3);
    run_case("dottalkpp/data/dbf/memo/MEMO_MSDOS.dbf", 9, 2, 3);
    // BulkAppendScope: explicit end(), and the destructor's end().
    run_case("dottalkpp/data/dbf/x64/ENROLL.dbf", 2, 7, 4, Close::ScopeEnd);
    run_case("dottalkpp/data/dbf/x32/ENROLL.dbf", 2, 7, 4, Close::ScopeDtor);
    std::printf(g_failures ? "RESULT: FAIL (%d)\n" : "RESULT: PASS\n", g_failures);
    return g_failures ? 1 : 0;
}
