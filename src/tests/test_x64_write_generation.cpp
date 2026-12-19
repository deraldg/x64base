// @dottalk.file v1
// subsystem: tests
// layer: test
// owns: x64 write generation (columnar C1a)
// project: project.x64base.runtime
// lane: AIF-209
// owner: member.derald
// status: experimental
//
// Columnar C1a (CS-d, owner approved 2026-12-18 PT). The x64 header carries
// LargeHeaderExtension::write_generation (was reserved[0]). A column copy
// (.xcol) built at generation G is stale once the table's number differs from
// G, so the number must move whenever row bytes change and never otherwise:
//
//   A. CREATE writes 0; opening and reading never move it.
//   B. each DbArea write path (writeCurrent via REPLACE/DELETE/RECALL/NULL,
//      appendBlank, bulk append) moves it by exactly 1 per open, however many
//      rows that open writes; a read-only open cannot move it.
//   C. it is bumped BEFORE the row bytes land (checked by reading the header
//      from a second handle right after the first write).
//   D. the whole-file helpers: in a header block, in a file; both leave a
//      classic DBF alone.
//   E. a table written before this field existed (reserved[0] == 0) reads as
//      generation 0 and moves to 1 on its first write.
//
// PACK, ZAP and WORKSPACE WRITEBACK call the helpers in D; the CLI spec covers
// them end to end.

#include "xbase.hpp"
#include "xbase_64.hpp"
#include "xbase/byte_order.hpp"
#include "xbase/bulk_append_scope.hpp"
#include "xbase/dbf_create.hpp"

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;
namespace dc = xbase::dbf_create;

static int g_fail = 0;
static void check(bool ok, const std::string& what)
{
    std::printf("%s  %s\n", ok ? "PASS" : "FAIL", what.c_str());
    if (!ok) ++g_fail;
}

static std::uint64_t gen_on_disk(const fs::path& p)
{
    std::ifstream f(p, std::ios::binary);
    std::vector<unsigned char> b(sizeof(xbase::VfpHeader) + sizeof(xbase::LargeHeaderExtension));
    f.read(reinterpret_cast<char*>(b.data()), static_cast<std::streamsize>(b.size()));
    if (!f) return ~0ull;
    return xbase::le::load_u64(b.data() + sizeof(xbase::VfpHeader) +
                               offsetof(xbase::LargeHeaderExtension, write_generation));
}

int main()
{
    const fs::path dir = fs::temp_directory_path() / "dottalkpp_x64_write_generation_test";
    std::error_code ec;
    fs::remove_all(dir, ec);
    fs::create_directories(dir);
    std::string err;

    static_assert(offsetof(xbase::LargeHeaderExtension, write_generation) == 40,
                  "write_generation takes the old reserved[0] slot");
    static_assert(sizeof(xbase::LargeHeaderExtension) == 64, "extension size unchanged");

    std::vector<dc::FieldSpec> fs1 = {{"ID", 'N', 6, 0}, {"NAME", 'C', 10, 0}, {"AMT", 'N', 8, 2}};
    fs1[2].nullable = true;
    const fs::path tp = dir / "gen.dbf";
    check(dc::create_dbf(tp.string(), fs1, dc::Flavor::X64, err), "A create an x64 table  [" + err + "]");
    check(gen_on_disk(tp) == 0, "A CREATE writes generation 0");

    // ---- A. reads never move it -------------------------------------------
    {
        xbase::DbArea a;
        a.open(tp.string());
        check(a.writeGeneration() == 0, "A writeGeneration() reads 0");
        a.top();
        a.readCurrent();
        a.close();
        check(gen_on_disk(tp) == 0, "A open + read + close leaves 0");
    }

    // ---- B/C. one bump per writing open ------------------------------------
    {
        xbase::DbArea a;
        a.open(tp.string());
        check(a.appendBlank(), "B APPEND BLANK");
        // C: the bump is on disk before (and with) the first row write.
        check(gen_on_disk(tp) == 1, "C after the first append a second handle reads 1");
        a.set(1, "1");
        a.set(2, "ONE");
        check(a.writeCurrent(), "B REPLACE (writeCurrent)");
        for (int i = 2; i <= 5; ++i) {
            check(a.appendBlank(), "B APPEND BLANK " + std::to_string(i));
            a.set(1, std::to_string(i));
            a.writeCurrent();
        }
        check(a.writeGeneration() == 1, "B five appends and six writes in one open move it once (1)");
        a.close();
        check(gen_on_disk(tp) == 1, "B still 1 after close");
    }
    auto one_open = [&](const char* what, auto&& body) {
        const std::uint64_t before = gen_on_disk(tp);
        xbase::DbArea a;
        a.open(tp.string());
        body(a);
        a.close();
        check(gen_on_disk(tp) == before + 1,
              std::string("B ") + what + " moves it by exactly 1 (" + std::to_string(before) + " -> " +
              std::to_string(gen_on_disk(tp)) + ")");
    };
    one_open("REPLACE in place", [](xbase::DbArea& a) { a.gotoRec(2); a.readCurrent(); a.set(2, "TWO"); a.writeCurrent(); });
    one_open("DELETE", [](xbase::DbArea& a) { a.gotoRec(3); a.readCurrent(); a.deleteCurrent(); });
    one_open("RECALL", [](xbase::DbArea& a) { a.gotoRec(3); a.readCurrent(); a.recallCurrent(); });
    one_open("NULL a field", [](xbase::DbArea& a) { a.gotoRec(4); a.readCurrent(); a.setFieldNull(3, true); a.writeCurrent(); });
    one_open("bulk append of 1,000 rows", [](xbase::DbArea& a) {
        xbase::BulkAppendScope bulk(a);
        for (int i = 0; i < 1000; ++i) {
            a.bulkAppendStageRow();
            a.set(1, std::to_string(100 + i));
            a.bulkAppendCommitRow();
        }
        bulk.end();
    });
    {
        const std::uint64_t before = gen_on_disk(tp);
        xbase::DbArea a;
        a.open(tp.string());
        a.gotoRec(1);
        a.readCurrent();
        a.close();
        check(gen_on_disk(tp) == before, "B an open that only reads leaves it alone");
    }
    {
        const std::uint64_t before = gen_on_disk(tp);
        xbase::DbArea a;
        a.open(tp.string(), xbase::DbArea::OpenMode::ReadOnly);
        a.gotoRec(1);
        a.readCurrent();
        check(!a.writeCurrent(), "B a read-only open refuses the write");
        a.close();
        check(gen_on_disk(tp) == before, "B and the read-only open leaves it alone");
    }

    // ---- D. whole-file helpers ---------------------------------------------
    {
        const std::uint64_t before = gen_on_disk(tp);
        check(xbase::bump_write_generation_in_file(tp.string()), "D bump in a file");
        check(gen_on_disk(tp) == before + 1, "D the file helper adds 1");
        std::ifstream f(tp, std::ios::binary);
        std::vector<unsigned char> hdr(sizeof(xbase::VfpHeader) + sizeof(xbase::LargeHeaderExtension));
        f.read(reinterpret_cast<char*>(hdr.data()), static_cast<std::streamsize>(hdr.size()));
        xbase::bump_write_generation_in_header(hdr.data(), hdr.size());
        check(xbase::le::load_u64(hdr.data() + 40 + sizeof(xbase::VfpHeader)) == before + 2,
              "D the header-block helper adds 1");
        std::vector<unsigned char> tiny(10, 0x64);
        xbase::bump_write_generation_in_header(tiny.data(), tiny.size());
        check(tiny == std::vector<unsigned char>(10, 0x64), "D a block too short is left alone");
    }
    {
        std::vector<dc::FieldSpec> cf = {{"ID", 'N', 6, 0}};
        const fs::path cp = dir / "classic.dbf";
        check(dc::create_dbf(cp.string(), cf, dc::Flavor::MSDOS, err), "D create a classic dBASE table");
        std::ifstream f0(cp, std::ios::binary);
        const std::vector<char> before((std::istreambuf_iterator<char>(f0)), std::istreambuf_iterator<char>());
        f0.close();
        check(xbase::bump_write_generation_in_file(cp.string()), "D the file helper accepts a classic table");
        {
            xbase::DbArea a;
            a.open(cp.string());
            check(a.writeGeneration() == 0, "D a classic table has generation 0");
            a.close();
        }
        std::ifstream f1(cp, std::ios::binary);
        const std::vector<char> after((std::istreambuf_iterator<char>(f1)), std::istreambuf_iterator<char>());
        check(before == after, "D and leaves its bytes unchanged");
    }

    // ---- E. an older table (slot was reserved[0] == 0) ---------------------
    {
        const fs::path op = dir / "older.dbf";
        check(dc::create_dbf(op.string(), fs1, dc::Flavor::X64, err), "E create");
        check(gen_on_disk(op) == 0, "E an older table reads as 0 (the slot was always written 0)");
        xbase::DbArea a;
        a.open(op.string());
        a.appendBlank();
        a.close();
        check(gen_on_disk(op) == 1, "E its first write moves it to 1");
    }

    fs::remove_all(dir, ec);
    std::printf("%s: %d failure(s)\n", g_fail ? "FAIL" : "PASS", g_fail);
    return g_fail ? 1 : 0;
}
