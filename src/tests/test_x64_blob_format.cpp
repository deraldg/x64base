// @dottalk.file v1
// subsystem: tests
// layer: smoke
// project: project.x64base.runtime
// lane: AIF-070
// owner: member.derald
// status: experimental
//
// DQ-0084 B0 -- THE x64 NATIVE BLOB FORMAT, CHECKED AT THE BYTE LEVEL.
//
// Design: docs/maintenance/X64_BLOB_TYPE_SCOPING_V1.md, rulings B-a..B-d, B-g
// (approved by the owner 2026-12-17 PT). A BLOB is field type W, always 8 bytes:
// the little-endian id of a Binary object in the table's ordinary .dtx. It is
// NOT a memo: a text value is refused, and text readers never see it.
//
// Arms:
//   A. CREATE: W is accepted on x64 only, always 8 wide; the table carries
//      DBF64_FLAG_HAS_BLOB (and HAS_MEMO, because the store is the memo store);
//      a nullable W mirrors 0x02 in byte 18 and NEVER the VFP 0x04 binary bit.
//   B. The one owner (xbase/x64_memo_slot.hpp): W(8) is a BLOB and an object
//      slot, and is not a text memo.
//   C. Bytes round trip: a Binary object with NUL and 0xFF bytes, its id written
//      through DbArea, read raw from the record and back through the store; the
//      text reader refuses it.
//   D. The write gate: text is refused, "" (no object) is accepted.
//   E. NULL is not the empty BLOB (B-g, R3).
//   F. Reader refusals, one tampered word at a time.
// ---------------------------------------------------------------------------

#include "xbase.hpp"
#include "xbase_64.hpp"
#include "xbase/byte_order.hpp"
#include "xbase/dbf_create.hpp"
#include "xbase/x64_memo_slot.hpp"
#include "memo/memostore.hpp"

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <stdexcept>
#include <string>
#include <vector>

namespace fs = std::filesystem;
namespace dc = xbase::dbf_create;
using xbase::LargeHeaderExtension;

static int g_fail = 0;
static void check(bool ok, const std::string& what)
{
    std::printf("%s %s\n", ok ? "ok  " : "FAIL", what.c_str());
    if (!ok) ++g_fail;
}

static std::vector<unsigned char> slurp(const fs::path& p)
{
    std::ifstream f(p, std::ios::binary);
    return std::vector<unsigned char>((std::istreambuf_iterator<char>(f)),
                                      std::istreambuf_iterator<char>());
}

static void spit(const fs::path& p, const std::vector<unsigned char>& b)
{
    std::ofstream f(p, std::ios::binary | std::ios::trunc);
    f.write(reinterpret_cast<const char*>(b.data()), static_cast<std::streamsize>(b.size()));
}

static LargeHeaderExtension ext_of(const std::vector<unsigned char>& b)
{
    LargeHeaderExtension e{};
    xbase::disk::decode(b.data() + sizeof(xbase::VfpHeader), e);
    return e;
}

// Descriptor `field1` (1-based) starts after the 32-byte header + 64-byte extension.
static std::size_t desc_at(int field1)
{
    return xbase::LARGE_HEADER_SIZE + 32u * static_cast<std::size_t>(field1 - 1);
}

static bool refused(const fs::path& p, std::string& why)
{
    try {
        xbase::DbArea a;
        a.open(p.string());
        a.close();
        return false;
    } catch (const std::exception& e) {
        why = e.what();
        return true;
    }
}

int main()
{
    const fs::path dir = fs::temp_directory_path() / "dottalkpp_x64_blob_format_test";
    std::error_code ec;
    fs::remove_all(dir, ec);
    fs::create_directories(dir);
    std::string err;

    // ---- A. CREATE --------------------------------------------------------
    check(dc::supports_type_now('W', dc::Flavor::X64), "A W is a type x64 CREATE accepts");
    check(!dc::supports_type_now('W', dc::Flavor::VFP) &&
          !dc::supports_type_now('W', dc::Flavor::FOX26) &&
          !dc::supports_type_now('W', dc::Flavor::MSDOS),
          "A W is refused for VFP, Fox 2.6 and dBASE targets (no FPT BLOB writer, B-m)");
    {
        std::vector<dc::FieldSpec> bad = {{"ID", 'N', 4, 0}, {"PIC", 'W', 10, 0}};
        std::string e2;
        const bool made = dc::create_dbf((dir / "badw.dbf").string(), bad, dc::Flavor::X64, e2);
        check(!made && e2.find("BLOB") != std::string::npos,
              "A a W field that is not 8 wide is refused, naming BLOB  [" + e2 + "]");
    }
    {
        std::vector<dc::FieldSpec> plain = {{"ID", 'N', 4, 0}, {"NOTE", 'M', 8, 0}};
        const fs::path pp = dir / "plain.dbf";
        check(dc::create_dbf(pp.string(), plain, dc::Flavor::X64, err), "A create a memo-only x64 table");
        const auto e = ext_of(slurp(pp));
        check((e.table_flags & xbase::DBF64_FLAG_HAS_BLOB) == 0,
              "A a table with no W field carries no BLOB flag (unchanged bytes for old tables)");
    }

    std::vector<dc::FieldSpec> bf = {{"ID", 'N', 4, 0}, {"PIC", 'W', 8, 0},
                                     {"NOTE", 'M', 8, 0}, {"RAW", 'W', 8, 0}};
    bf[3].nullable = true;
    const fs::path bp = dir / "blobs.dbf";
    check(dc::create_dbf(bp.string(), bf, dc::Flavor::X64, err), "A create a BLOB x64 table");
    {
        const auto b = slurp(bp);
        const auto e = ext_of(b);
        check((e.table_flags & xbase::DBF64_FLAG_HAS_BLOB) != 0, "A BLOB table flag set");
        check((e.table_flags & xbase::DBF64_FLAG_HAS_MEMO) != 0, "A memo flag set (one shared .dtx)");
        check(b[desc_at(2) + 11] == 'W' && b[desc_at(2) + 16] == 8 &&
              b[desc_at(4) + 11] == 'W' && b[desc_at(4) + 16] == 8,
              "A both W descriptors read type 'W', width 8");
        check(b[desc_at(2) + 18] == 0x00 && b[desc_at(4) + 18] == 0x02,
              "A byte 18: 0x02 on the nullable W only, never the VFP 0x04 binary bit");
        check(e.record_size_64 == 1 + 4 + 8 + 8 + 8 + 1, "A record = fields + one null bitmap byte");
    }

    // ---- B. the one owner -------------------------------------------------
    {
        xbase::DbArea a;
        a.open(bp.string());
        check(xbase::is_x64_blob_field(a, 2) && xbase::is_x64_blob_field(a, 4),
              "B W(8) is a BLOB");
        check(xbase::is_x64_object_slot(a, 2) && xbase::is_x64_object_slot(a, 3),
              "B W(8) and M(8) are both DTX object slots");
        check(!xbase::is_x64_memo_field(a, 2) && xbase::is_x64_memo_field(a, 3),
              "B W(8) is NOT a text memo; M(8) still is");
        check(!xbase::is_x64_blob_field(a, 1) && !xbase::is_x64_object_slot(a, 1),
              "B a numeric field is neither");
        check(xbase::type_uses_object_store('W', true) && !xbase::type_uses_object_store('W', false) &&
              xbase::type_uses_object_store('M', false),
              "B W needs the object store on x64 only; M on every flavor");
        a.close();
    }

    // ---- C. bytes round trip ----------------------------------------------
    std::string bytes;
    for (int i = 0; i < 300; ++i) bytes.push_back(static_cast<char>(i & 0xFF));   // NULs, 0xFF, all 256 values
    const fs::path dtx = dir / "blobs.dtx";
    std::uint64_t id = 0;
    {
        dottalk::memo::MemoStore store;
        check(store.open(dtx.string(), dottalk::memo::OpenMode::CreateIfMissing).ok, "C open the .dtx");
        check(store.update_binary_id(0, bytes, id, &err) && id != 0, "C append a Binary object");
        store.close();
    }
    {
        xbase::DbArea a;
        a.open(bp.string());
        check(a.appendBlank(), "C APPEND BLANK");
        a.set(1, "1");
        check(a.set(2, std::to_string(id)), "C set the BLOB slot to the object id");
        check(a.writeCurrent(), "C write the record");
        a.close();

        const auto b = slurp(bp);
        const std::size_t rec1 = static_cast<std::size_t>(ext_of(b).data_start_64);
        const std::uint64_t raw = xbase::le::load_u64(b.data() + rec1 + 1 + 4);
        check(raw == id, "C the 8 raw slot bytes on disk are the little-endian object id");
    }
    {
        xbase::DbArea a;
        a.open(bp.string());
        a.top();
        a.readCurrent();
        check(a.get(2) == std::to_string(id), "C the id reads back through DbArea");
        dottalk::memo::MemoStore store;
        check(store.open_read_only(dtx.string()).ok, "C reopen the .dtx read-only");
        std::string got;
        auto kind = dottalk::memo::MemoPayloadKind::Unknown;
        check(store.get_payload_id(id, got, &kind) && got == bytes &&
              kind == dottalk::memo::MemoPayloadKind::Binary,
              "C the bytes come back exact, as a Binary object");
        std::string txt;
        check(!store.get_text_id(id, txt, nullptr), "C the text reader refuses the BLOB object");
        store.close();

        // ---- D. the write gate ----------------------------------------------
        check(!a.set(2, "hello"), "D text into a BLOB slot is refused");
        check(!a.set(2, "12x"), "D a non-decimal id is refused");
        check(a.get(2) == std::to_string(id), "D a refused set leaves the staged value alone");
        check(a.set(2, ""), "D an empty value (no object) is accepted");

        // ---- E. NULL is not the empty BLOB ------------------------------------
        check(a.writeCurrent(), "E write the cleared BLOB");
        check(!a.fieldIsNullFromBuffer(4), "E RAW starts not NULL");
        check(a.replaceFieldNull(4, true, &err), "E RAW WITH NULL");
        check(!a.replaceFieldNull(2, true, &err), "E NULL refused on the non-nullable PIC");
        a.close();
    }
    {
        xbase::DbArea a;
        a.open(bp.string());
        a.top();
        a.readCurrent();
        check(a.fieldIsNullFromBuffer(4) && a.get(4).empty(), "E RAW is NULL after reopen");
        check(!a.fieldIsNullFromBuffer(2) && a.get(2).empty(), "E PIC is empty and NOT NULL");
        a.close();
    }

    // ---- G. a live BLOB left in row 2, for the CLI PACK / MEMO GC proof --------
    {
        xbase::DbArea a;
        a.open(bp.string());
        check(a.appendBlank(), "G APPEND BLANK row 2");
        a.set(1, "2");
        check(a.set(2, std::to_string(id)) && a.writeCurrent(), "G row 2 PIC names the Binary object");
        a.close();
    }

    // ---- F. reader refusals ---------------------------------------------------
    const auto good = slurp(bp);
    const std::size_t f_at = sizeof(xbase::VfpHeader) + offsetof(LargeHeaderExtension, table_flags);
    auto tamper = [&](const char* name, const std::function<void(std::vector<unsigned char>&)>& f) {
        auto b = good;
        f(b);
        const fs::path p = dir / (std::string("t_") + name + ".dbf");
        spit(p, b);
        std::string why;
        const bool r = refused(p, why);
        check(r, std::string("F refuses: ") + name + (r ? "  [" + why + "]" : ""));
    };
    tamper("blob_flag_clear", [&](auto& b) {
        xbase::le::store_u32(b.data() + f_at, xbase::le::load_u32(b.data() + f_at) & ~xbase::DBF64_FLAG_HAS_BLOB); });
    tamper("blob_width_16", [&](auto& b) { b[desc_at(2) + 16] = 16; });
    {
        auto b = slurp(dir / "plain.dbf");
        xbase::le::store_u32(b.data() + f_at, xbase::le::load_u32(b.data() + f_at) | xbase::DBF64_FLAG_HAS_BLOB);
        const fs::path p = dir / "t_flag_without_w.dbf";
        spit(p, b);
        std::string why;
        const bool r = refused(p, why);
        check(r, std::string("F refuses: blob_flag_without_w") + (r ? "  [" + why + "]" : ""));
    }
    {
        std::string why;
        const bool r = refused(bp, why);
        check(!r, "F the untampered BLOB table still opens" + (r ? "  [" + why + "]" : std::string()));
    }
    check(xbase::DBF64_FLAG_HAS_BLOB == 0x20 && (xbase::DBF64_KNOWN_TABLE_FLAGS & 0x20) != 0,
          "F HAS_BLOB is 0x20 and is known to this binary (an older binary refuses it as unknown bits)");

    // DOTTALK_KEEP_TEST_DIR=1 keeps blobs.dbf/.dtx for a CLI proof (PACK, MEMO GC).
    if (!std::getenv("DOTTALK_KEEP_TEST_DIR")) fs::remove_all(dir, ec);
    else std::printf("kept %s\n", dir.string().c_str());
    std::printf("%s: %d failure(s)\n", g_fail ? "FAIL" : "PASS", g_fail);
    return g_fail ? 1 : 0;
}
