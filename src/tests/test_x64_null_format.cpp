// @dottalk.file v1
// subsystem: tests
// layer: smoke
// project: project.x64base.runtime
// lane: x64-native-null
// owner: member.derald
// status: experimental
//
// AIF-169 P1 -- THE x64 NATIVE NULL FORMAT, CHECKED AT THE BYTE LEVEL.
//
// Design: docs/maintenance/DESIGN_X64_NATIVE_NULL_V1.md sections 3.1-3.4 and
// the section 9 rulings (R1 declared bitmap, R2 blank on APPEND BLANK, R3 blank
// is distinct from NULL).
//
// THERE IS NO FOREIGN WITNESS FOR THIS FORMAT, AND THAT IS SAID UP FRONT. The
// VFP null tests grade our bytes against bytes Visual FoxPro wrote. Nobody else
// writes x64, so this file can only grade our writer against the LAYOUT THE
// DESIGN DOC FIXES -- offsets and bit numbers computed here from the doc's rule,
// not read back through the engine's own decoder. Where an arm reads through
// DbArea it says so.
//
// What a REGRESSION .dts cannot see and this file does:
//   A. A table with no NULL field carries no trace of the feature: flag clear,
//      width 0, record size 1 + sum(lengths), every byte 18 zero, every X64M
//      flag zero. (Byte identity with the pre-P1 writer was also measured once,
//      2026-11-29, by building HEAD's writer beside this one: the only differing
//      bytes were the table names. That comparison needs two builds and is not
//      repeatable here; arm A is the part that is.)
//   B. The header, descriptors and X64M of a nullable table, read raw.
//   C. The bitmap bytes on disk after REPLACE ... WITH NULL, at the offset and
//      bit the rule says, including a bit in the SECOND byte.
//   D. Every refusal the reader owns, by tampering with one word at a time.
// ---------------------------------------------------------------------------

#include "xbase.hpp"
#include "xbase_64.hpp"
#include "xbase/dbf_create.hpp"

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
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

static LargeHeaderExtension ext_of(const std::vector<unsigned char>& b)
{
    LargeHeaderExtension e{};
    xbase::disk::decode(b.data() + sizeof(xbase::VfpHeader), e);
    return e;
}

// Byte 18 of descriptor `field1` (1-based). Descriptors start right after the
// 32-byte base header and the 64-byte extension and are 32 bytes each.
static unsigned char byte18(const std::vector<unsigned char>& b, int field1)
{
    return b[xbase::LARGE_HEADER_SIZE + 32u * static_cast<std::size_t>(field1 - 1) + 18u];
}

// The X64M flags word of every entry, in entry order.
static std::vector<std::uint16_t> meta_flags(const std::vector<unsigned char>& b, int nfields)
{
    const std::size_t meta = xbase::LARGE_HEADER_SIZE + 32u * static_cast<std::size_t>(nfields) + 1u;
    xbase::X64MetaHeader mh{};
    xbase::disk::decode(b.data() + meta, mh);
    std::vector<std::uint16_t> out;
    for (std::uint32_t i = 0; i < mh.field_count; ++i) {
        xbase::X64FieldMetaEntry e{};
        xbase::disk::decode(b.data() + meta + mh.field_entry_offset + i * sizeof(e), e);
        out.push_back(e.flags);
    }
    return out;
}

static std::size_t meta_entry_flags_pos(const std::vector<unsigned char>& b, int nfields, int entry0)
{
    const std::size_t meta = xbase::LARGE_HEADER_SIZE + 32u * static_cast<std::size_t>(nfields) + 1u;
    xbase::X64MetaHeader mh{};
    xbase::disk::decode(b.data() + meta, mh);
    return meta + mh.field_entry_offset + static_cast<std::size_t>(entry0) * sizeof(xbase::X64FieldMetaEntry) +
           offsetof(xbase::X64FieldMetaEntry, flags);
}

static void spit(const fs::path& p, const std::vector<unsigned char>& b)
{
    std::ofstream f(p, std::ios::binary | std::ios::trunc);
    f.write(reinterpret_cast<const char*>(b.data()), static_cast<std::streamsize>(b.size()));
}

// Opens `p` and reports whether the reader refused it.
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
    const fs::path dir = fs::temp_directory_path() / "dottalkpp_x64_null_format_test";
    std::error_code ec;
    fs::remove_all(dir, ec);
    fs::create_directories(dir);
    std::string err;

    // ---- A. no NULL field: no trace of the feature ------------------------
    {
        std::vector<dc::FieldSpec> f = {{"ID", 'N', 4, 0}, {"NAME", 'C', 10, 0}, {"DUE", 'D', 8, 0}};
        const fs::path p = dir / "plain.dbf";
        check(dc::create_dbf(p.string(), f, dc::Flavor::X64, err), "A create plain x64 table");
        const auto b = slurp(p);
        const auto e = ext_of(b);
        check((e.table_flags & xbase::DBF64_FLAG_HAS_NULL_BITMAP) == 0, "A null bitmap flag clear");
        check(e.null_bitmap_bytes == 0, "A null_bitmap_bytes is 0");
        check(e.record_size_64 == 1 + 4 + 10 + 8, "A record size is 1 + sum(lengths)");
        bool all0 = true;
        for (int i = 1; i <= 3; ++i) all0 = all0 && byte18(b, i) == 0;
        check(all0, "A every descriptor byte 18 is 0");
        bool m0 = true;
        for (auto v : meta_flags(b, 3)) m0 = m0 && v == 0;
        check(m0, "A every X64M flags word is 0");
        xbase::DbArea a;
        a.open(p.string());
        check(!a.nullFlagsColumn().present && !a.fieldIsNullable(1) && !a.fieldIsNullable(2),
              "A reader installs no bitmap and reports nothing nullable");
        a.close();
    }

    // ---- B. a nullable table, read raw ------------------------------------
    // 11 nullable fields: NAME, DUE and F3..F11. 11 bits need 2 bytes, so the
    // second byte is exercised. Bit k is the k-th nullable field in field order.
    std::vector<dc::FieldSpec> nf = {{"ID", 'N', 4, 0}, {"NAME", 'C', 10, 0},
                                     {"DUE", 'D', 8, 0}, {"AMT", 'N', 8, 2}};
    nf[1].nullable = true;
    nf[2].nullable = true;
    for (int i = 3; i <= 11; ++i) {
        dc::FieldSpec s{"F" + std::to_string(i), 'C', 2, 0};
        s.nullable = true;
        nf.push_back(s);
    }
    const int nfields = static_cast<int>(nf.size());            // 13
    std::uint64_t width = 1;
    for (const auto& s : nf) width += s.len;                    // fields only
    const fs::path np = dir / "nulls.dbf";
    check(dc::create_dbf(np.string(), nf, dc::Flavor::X64, err), "B create nullable x64 table");
    {
        const auto b = slurp(np);
        const auto e = ext_of(b);
        check((e.table_flags & xbase::DBF64_FLAG_HAS_NULL_BITMAP) != 0, "B null bitmap flag set");
        check(e.null_bitmap_bytes == 2, "B null_bitmap_bytes is ceil(11/8) = 2");
        check(e.record_size_64 == width + 2, "B record size is fields + bitmap");
        check(byte18(b, 1) == 0 && byte18(b, 2) == 0x02 && byte18(b, 3) == 0x02 &&
              byte18(b, 4) == 0 && byte18(b, 13) == 0x02,
              "B byte 18 mirrors NULL (0x02) on exactly the declared fields");
        const auto mf = meta_flags(b, nfields);
        check(mf.size() == static_cast<std::size_t>(nfields) &&
              mf[0] == 0 && mf[1] == xbase::X64_FIELD_FLAG_NULLABLE &&
              mf[3] == 0 && mf[12] == xbase::X64_FIELD_FLAG_NULLABLE,
              "B X64M carries NULLABLE on exactly the declared fields");
    }

    // ---- C. writes, read raw ----------------------------------------------
    {
        xbase::DbArea a;
        a.open(np.string());
        check(a.nullFlagsColumn().present && a.nullFlagsColumn().offset == width &&
              a.nullFlagsColumn().length == 2,
              "C reader installs the bitmap after the last field (through DbArea)");
        check(a.appendBlank(), "C APPEND BLANK");
        check(!a.fieldIsNullFromBuffer(2) && !a.fieldIsNullFromBuffer(3),
              "C APPEND BLANK writes blank, not NULL (R2)");
        a.set(1, "7");
        a.set(2, "x");
        a.set(4, "12.50");
        check(a.writeCurrent(), "C write values");
        check(a.replaceFieldNull(2, true, &err), "C NAME WITH NULL");     // bit 0
        check(a.replaceFieldNull(13, true, &err), "C F11 WITH NULL");     // bit 10
        check(!a.replaceFieldNull(1, true, &err), "C NULL refused on non-nullable ID");
        a.close();

        const auto b = slurp(np);
        const auto e = ext_of(b);
        const std::size_t rec1 = static_cast<std::size_t>(e.data_start_64);
        const std::size_t bm = rec1 + static_cast<std::size_t>(width);
        check(b[bm] == 0x01 && b[bm + 1] == 0x04,
              "C bitmap bytes on disk are 01 04 (bit 0 and bit 10, LSB first)");
        bool blank = true;
        for (std::size_t i = 0; i < 10; ++i) blank = blank && b[rec1 + 1 + 4 + i] == ' ';
        check(blank, "C a NULL cell's field bytes are written blank");
        // set() stages raw text and this test bypasses the shell's numeric
        // normalisation, so the stored form is "7" padded -- compare trimmed.
        std::string idb(reinterpret_cast<const char*>(&b[rec1 + 1]), 4);
        while (!idb.empty() && idb.back() == ' ') idb.pop_back();
        while (!idb.empty() && idb.front() == ' ') idb.erase(idb.begin());
        check(idb == "7", "C nulling NAME left ID's bytes alone");
    }
    {
        xbase::DbArea a;
        a.open(np.string());
        a.top();
        a.readCurrent();
        check(a.fieldIsNullFromBuffer(2) && a.fieldIsNullFromBuffer(13) && !a.fieldIsNullFromBuffer(3),
              "C nulls survive close and reopen");
        check(a.replaceFieldNull(2, false, &err), "C clear NAME's null");
        std::string pe;
        check(!a.setFieldPrimaryDurable(3, true, &pe), "C PRIMARY refused on a NULL field");
        check(a.setFieldPrimaryDurable(1, true, &pe), "C PRIMARY accepted on a NOT NULL field");
        a.close();
        const auto b = slurp(np);
        const std::size_t bm = static_cast<std::size_t>(ext_of(b).data_start_64 + width);
        check(b[bm] == 0x00 && b[bm + 1] == 0x04, "C cleared bit is cleared on disk, neighbour kept");
        const auto mf = meta_flags(b, nfields);
        check(mf[2] == xbase::X64_FIELD_FLAG_NULLABLE, "C refused PRIMARY left DUE's X64M flags alone");
        std::string why;
        check(!refused(np, why), "C table still opens after the PRIMARY stamp");
    }

    // ---- D. reader refusals, one tampered word at a time ------------------
    const auto good = slurp(np);
    const std::size_t ext0 = sizeof(xbase::VfpHeader);
    auto tamper = [&](const char* name, const std::function<void(std::vector<unsigned char>&)>& f) {
        auto b = good;
        f(b);
        const fs::path p = dir / (std::string("t_") + name + ".dbf");
        spit(p, b);
        std::string why;
        const bool r = refused(p, why);
        check(r, std::string("D refuses: ") + name + (r ? "  [" + why + "]" : ""));
    };
    // The header is little-endian on every host (AIF-186 M-b): a host-order
    // memcpy here tampered the wrong byte on s390x, found by the first R1 run.
    auto put32 = [](std::vector<unsigned char>& b, std::size_t at, std::uint32_t v) {
        xbase::le::store_u32(b.data() + at, v);
    };
    auto get32 = [](const std::vector<unsigned char>& b, std::size_t at) {
        return xbase::le::load_u32(b.data() + at);
    };
    const std::size_t w_at = ext0 + offsetof(LargeHeaderExtension, null_bitmap_bytes);
    const std::size_t f_at = ext0 + offsetof(LargeHeaderExtension, table_flags);

    tamper("width_wrong", [&](auto& b) { put32(b, w_at, 3); });
    tamper("width_zero_flag_set", [&](auto& b) { put32(b, w_at, 0); });
    tamper("flag_clear_width_set", [&](auto& b) {
        put32(b, f_at, get32(b, f_at) & ~xbase::DBF64_FLAG_HAS_NULL_BITMAP); });
    tamper("flag_clear_fields_nullable", [&](auto& b) {
        put32(b, f_at, get32(b, f_at) & ~xbase::DBF64_FLAG_HAS_NULL_BITMAP); put32(b, w_at, 0); });
    tamper("byte18_disagrees", [&](auto& b) {
        b[xbase::LARGE_HEADER_SIZE + 32u * 1u + 18u] = 0; });            // NAME
    tamper("primary_and_nullable", [&](auto& b) {
        const std::size_t at = meta_entry_flags_pos(b, nfields, 1);       // NAME
        b[at] = static_cast<unsigned char>(xbase::X64_FIELD_FLAG_NULLABLE | xbase::X64_FIELD_FLAG_PRIMARY); });
    tamper("unknown_field_flag", [&](auto& b) {
        const std::size_t at = meta_entry_flags_pos(b, nfields, 3);       // AMT
        b[at + 1] = 0x01; });   // 0x0100: bits 4..7 now carry a key position (DQ-0149 K1)
    // Stands in for an OLDER binary meeting 0x10: a table flag this binary does
    // not know must refuse, exactly as a pre-P1 binary refuses HAS_NULL_BITMAP.
    tamper("unknown_table_flag", [&](auto& b) { put32(b, f_at, get32(b, f_at) | 0x80000000u); });

    check(xbase::DBF64_FLAG_HAS_NULL_BITMAP == 0x10 &&
          (xbase::DBF64_KNOWN_TABLE_FLAGS & 0x10) != 0,
          "D HAS_NULL_BITMAP is 0x10 and is known to this binary");

    // ---- E. DQ-0149 K1: a composite primary key ----------------------------
    {
        using xbase::X64_FIELD_FLAG_PRIMARY;
        using xbase::X64_FIELD_FLAG_NULLABLE;
        const fs::path kp = dir / "kp.dbf";
        std::vector<dc::FieldSpec> kf = {{"PL", 'N', 6, 0}, {"TR", 'N', 6, 0}, {"NOTE", 'C', 10, 0}};
        kf[2].nullable = true;
        check(dc::create_dbf(kp.string(), kf, dc::Flavor::X64, err), "E create keyed x64 table");
        const std::uint16_t P = X64_FIELD_FLAG_PRIMARY;
        {
            xbase::DbArea a;
            a.open(kp.string());
            std::string pe;
            check(a.setPrimaryKeyDurable({2, 1}, &pe), "E two-field key stamped (TR, PL)");
            check(a.primaryFieldIndex() == 0, "E composite parts are not the one-field key");
            check(a.primaryKeyFields() == std::vector<int>({2, 1}), "E key order kept in memory");
            check(!a.setPrimaryKeyDurable({1, 3}, &pe), "E nullable part refused");
            check(!a.setPrimaryKeyDurable({1, 1}, &pe), "E repeated part refused");
            check(a.primaryKeyFields() == std::vector<int>({2, 1}), "E refusals changed nothing");
            a.close();
        }
        {
            const auto b = slurp(kp);
            const auto mf = meta_flags(b, 3);
            check(mf[0] == (P | (2u << 4)) && mf[1] == (P | (1u << 4)) && mf[2] == X64_FIELD_FLAG_NULLABLE,
                  "E X64M flags on disk: PL = PRIMARY|pos 2, TR = PRIMARY|pos 1");
            std::string why;
            check(!refused(kp, why), "E table with a composite key opens");
        }
        {
            xbase::DbArea a;
            a.open(kp.string());
            check(a.primaryKeyFields() == std::vector<int>({2, 1}), "E key survives close and reopen");
            std::string pe;
            check(a.setFieldPrimaryDurable(1, true, &pe), "E one-field stamp replaces the composite key");
            check(a.primaryFieldIndex() == 1 && a.primaryKeyFields() == std::vector<int>({1}),
                  "E one-field key reads as before");
            a.close();
            const auto b = slurp(kp);
            const auto mf = meta_flags(b, 3);
            check(mf[0] == P && mf[1] == 0, "E positions cleared; one-field key written as before");
        }
        {
            xbase::DbArea a;
            a.open(kp.string());
            std::string pe;
            check(a.setPrimaryKeyDurable({1, 2}, &pe), "E restamp (PL, TR)");
            a.close();
        }
        const auto kgood = slurp(kp);
        auto ktamper = [&](const char* name, const std::function<void(std::vector<unsigned char>&)>& f) {
            auto b = kgood;
            f(b);
            const fs::path p = dir / (std::string("k_") + name + ".dbf");
            spit(p, b);
            std::string why;
            const bool r = refused(p, why);
            check(r, std::string("E refuses: ") + name + (r ? "  [" + why + "]" : ""));
        };
        auto setf = [&](std::vector<unsigned char>& b, int entry0, std::uint16_t v) {
            const std::size_t at = meta_entry_flags_pos(b, 3, entry0);
            b[at] = static_cast<unsigned char>(v & 0xFF);
            b[at + 1] = static_cast<unsigned char>(v >> 8);
        };
        ktamper("position_without_primary", [&](auto& b) { setf(b, 2, static_cast<std::uint16_t>(X64_FIELD_FLAG_NULLABLE | (3u << 4))); });
        ktamper("same_position_twice", [&](auto& b) { setf(b, 1, static_cast<std::uint16_t>(P | (1u << 4))); });
        ktamper("one_part_composite", [&](auto& b) { setf(b, 1, 0); });
        ktamper("one_field_mark_beside_parts", [&](auto& b) { setf(b, 1, P); });
        ktamper("positions_with_a_gap", [&](auto& b) { setf(b, 1, static_cast<std::uint16_t>(P | (3u << 4))); });
    }

    fs::remove_all(dir, ec);
    std::printf("%s: %d failure(s)\n", g_fail ? "FAIL" : "PASS", g_fail);
    return g_fail ? 1 : 0;
}
