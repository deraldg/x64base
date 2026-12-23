// @dottalk.file v1
// subsystem: tests
// layer: test
// owns: dbf header codec byte-order proof
// project: project.x64base.mainframe
// lane: byte_order_boundary
// owner: member.derald
// status: supported
//
// AIF-186 (rulings M-a2, M-b). Proves the generated DBF header codec writes
// LITTLE-ENDIAN bytes and reads them back, by comparing against byte literals
// written out by hand. Because the expected bytes are literals and not the
// host's own memory, this test means the same thing on x86 and on s390x: it is
// the unit-level half of the cross-endian guarantee (the golden-bytes CTest is
// the file-level half).

#include "xbase.hpp"
#include "xbase_vfp.hpp"

#include <cstdio>
#include <cstring>
#include <sstream>
#include <string>

namespace {

int g_fail = 0;

void check(bool ok, const char* what)
{
    if (!ok) {
        std::printf("FAIL: %s\n", what);
        ++g_fail;
    }
}

bool same(const unsigned char* a, const unsigned char* b, std::size_t n, const char* what)
{
    if (std::memcmp(a, b, n) == 0) return true;
    std::printf("FAIL: %s\n  got     :", what);
    for (std::size_t i = 0; i < n; ++i) std::printf(" %02X", a[i]);
    std::printf("\n  expected:");
    for (std::size_t i = 0; i < n; ++i) std::printf(" %02X", b[i]);
    std::printf("\n");
    ++g_fail;
    return false;
}

void test_le_primitives()
{
    unsigned char b[8]{};
    xbase::le::store_u32(b, 0x11223344u);
    const unsigned char e32[4] = {0x44, 0x33, 0x22, 0x11};
    same(b, e32, 4, "store_u32 is little-endian");
    check(xbase::le::load_u32(e32) == 0x11223344u, "load_u32 is little-endian");

    xbase::le::store_u64(b, 0x0102030405060708ull);
    const unsigned char e64[8] = {8, 7, 6, 5, 4, 3, 2, 1};
    same(b, e64, 8, "store_u64 is little-endian");
    check(xbase::le::load_u64(e64) == 0x0102030405060708ull, "load_u64 is little-endian");

    xbase::le::store_i16(b, -2);
    const unsigned char em2[2] = {0xFE, 0xFF};
    same(b, em2, 2, "store_i16(-2)");
    check(xbase::le::load_i16(em2) == -2, "load_i16(-2)");
    check(xbase::le::load_i32(reinterpret_cast<const unsigned char*>("\xFF\xFF\xFF\xFF")) == -1,
          "load_i32(-1)");
}

void test_vfp_header()
{
    xbase::VfpHeader h{};
    h.version = 0x30;
    h.yy = 126; h.mm = 12; h.dd = 9;
    h.num_recs = 0x00010203u;
    h.header_size = 0x0128;
    h.record_size = 0x0041;
    h.table_flags = 0x02;
    h.codepage = 0x03;
    h.reserved3 = 0xBEEF;

    const unsigned char expect[32] = {
        0x30, 126, 12, 9,          // version, yy, mm, dd
        0x03, 0x02, 0x01, 0x00,    // num_recs, LE
        0x28, 0x01,                // header_size, LE
        0x41, 0x00,                // record_size, LE
        0, 0, 0, 0,                // reserved1[2], in_transaction, encrypted
        0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,  // reserved2[12]
        0x02, 0x03,                // table_flags, codepage
        0xEF, 0xBE,                // reserved3, LE
    };
    unsigned char got[32];
    xbase::disk::encode(h, got);
    same(got, expect, 32, "VfpHeader encodes little-endian at the spec offsets");

    xbase::VfpHeader back{};
    xbase::disk::decode(expect, back);
    check(back.num_recs == 0x00010203u && back.header_size == 0x0128 &&
          back.record_size == 0x0041 && back.reserved3 == 0xBEEF &&
          back.yy == 126 && back.codepage == 0x03, "VfpHeader decodes");

    std::stringstream ss;
    check(xbase::disk::write(ss, h), "VfpHeader write to stream");
    const std::string s = ss.str();
    check(s.size() == 32, "VfpHeader writes 32 bytes");
    same(reinterpret_cast<const unsigned char*>(s.data()), expect, 32, "stream bytes");
    xbase::VfpHeader rd{};
    check(xbase::disk::read(ss, rd) && rd.num_recs == h.num_recs, "VfpHeader read from stream");
    std::stringstream shortss(std::string(31, '\0'));
    xbase::VfpHeader sh{};
    check(!xbase::disk::read(shortss, sh), "a 31-byte header is refused");
}

void test_header_rec()
{
    xbase::HeaderRec h{};
    h.version = 0x03;
    h.last_updated[0] = 126; h.last_updated[1] = 12; h.last_updated[2] = 9;
    h.num_of_recs = 1000;
    h.data_start = 0x00A1;
    h.cpr = 0x0020;
    unsigned char got[32];
    xbase::disk::encode(h, got);
    const unsigned char expect[12] = {0x03, 126, 12, 9, 0xE8, 0x03, 0, 0, 0xA1, 0x00, 0x20, 0x00};
    same(got, expect, 12, "HeaderRec encodes little-endian");

    // The two carriers describe the same 32 bytes: a classic header and a VFP
    // header holding the same values encode identically.
    xbase::VfpHeader v{};
    v.version = 0x03; v.yy = 126; v.mm = 12; v.dd = 9;
    v.num_recs = 1000; v.header_size = 0x00A1; v.record_size = 0x0020;
    unsigned char vgot[32];
    xbase::disk::encode(v, vgot);
    same(got, vgot, 32, "HeaderRec and VfpHeader agree byte for byte");
}

void test_field_descriptors()
{
    xbase::VfpField f{};
    std::memcpy(f.name, "AMOUNT", 6);
    f.type = 'B';
    f.displacement = 0x01020304u;
    f.length = 8;
    f.decimals = 2;
    f.flags = 0x02;
    f.autoinc_next = 0xA0B0C0D0u;
    f.autoinc_step = 7;
    const unsigned char expect[32] = {
        'A', 'M', 'O', 'U', 'N', 'T', 0, 0, 0, 0, 0,  // name[11]
        'B',                                          // type
        0x04, 0x03, 0x02, 0x01,                       // displacement, LE
        8, 2, 0x02,                                   // length, decimals, flags
        0xD0, 0xC0, 0xB0, 0xA0,                       // autoinc_next, LE (offset 19, unaligned)
        7,                                            // autoinc_step
        0, 0, 0, 0, 0, 0, 0, 0,                       // reserved[8]
    };
    unsigned char got[32];
    xbase::disk::encode(f, got);
    same(got, expect, 32, "VfpField encodes little-endian at the spec offsets");

    xbase::FieldRec fr{};
    xbase::disk::decode(expect, fr);
    check(fr.field_type == 'B' && fr.field_data_address == 0x01020304u &&
          fr.field_length == 8 && fr.decimal_places == 2 && fr.reserved[0] == 0x02,
          "FieldRec reads the same descriptor (flags at reserved[0] = byte 18)");

    // char is unsigned on s390x and signed on x86: a high-bit type byte must
    // survive both ways.
    xbase::VfpField hi{};
    hi.type = static_cast<char>(0xE9);
    unsigned char hb[32];
    xbase::disk::encode(hi, hb);
    check(hb[11] == 0xE9, "a high-bit type byte encodes unchanged");
    xbase::VfpField hi2{};
    xbase::disk::decode(hb, hi2);
    check(static_cast<unsigned char>(hi2.type) == 0xE9, "a high-bit type byte decodes unchanged");
}

// AIF-212: dBASE II puts 16-bit numbers at odd offsets (1 and 13).
void test_dbase2()
{
    const unsigned char head[8] = {0x02, 0x09, 0x01, 12, 23, 84, 0x7F, 0x00};
    xbase::Dbase2Header h{};
    xbase::disk::decode(head, h);
    check(h.version == 0x02 && h.num_recs == 265 && h.mm == 12 && h.dd == 23 &&
          h.yy == 84 && h.record_size == 127, "Dbase2Header decodes at the spec offsets");
    unsigned char got[16]{};
    xbase::disk::encode(h, got);
    same(got, head, 8, "Dbase2Header round trip");

    const unsigned char desc[16] = {'E', 'M', 'P', ':', 'N', 'M', 'B', 'R', 0, 0, 0,
                                    'N', 8, 0x34, 0x12, 3};
    xbase::Dbase2Field f{};
    xbase::disk::decode(desc, f);
    check(std::string(f.name) == "EMP:NMBR" && f.type == 'N' && f.length == 8 &&
          f.data_address == 0x1234 && f.decimals == 3, "Dbase2Field decodes at the spec offsets");
    xbase::disk::encode(f, got);
    same(got, desc, 16, "Dbase2Field round trip");
}

} // namespace

int main()
{
    test_le_primitives();
    test_vfp_header();
    test_header_rec();
    test_field_descriptors();
    test_dbase2();
    if (g_fail) {
        std::printf("format codec dbf_header: %d failure(s)\n", g_fail);
        return 1;
    }
    std::printf("format codec dbf_header: PASS\n");
    return 0;
}
