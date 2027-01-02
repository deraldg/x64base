// @dottalk.file v1
// subsystem: tests
// layer: test
// owns: test_format_codec_x64_header
// project: project.x64base.runtime
// lane: AIF-186
// owner: member.derald
// status: supported

// AIF-186 (rulings M-a2, M-b): the generated x64 header codec
// (src/formats/spec/x64_header.json -> include/xbase/formats/x64_header.gen.hpp).
//
// Every expectation is a byte literal, so this proves little-endian output on
// ANY host: green on x86 today, and the same bytes under QEMU s390x later. The
// structs are in-memory carriers only; these tests never memcpy them.
#include "xbase.hpp"
#include "xbase_64.hpp"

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

void test_extension()
{
    xbase::LargeHeaderExtension e{};
    e.record_count      = 0x0102030405060708ull;
    e.data_start_64     = 0x00000000000001E0ull;
    e.record_size_64    = 0x0000000000000041ull;
    e.autoq_next        = 1;
    e.table_flags       = 0x0000000Du;
    e.null_bitmap_bytes = 0x00000002u;
    e.write_generation = 0x1122334455667788ull;
    e.protect_change = 0x0807060504030201ull;
    e.protect_read = 0xA1ull;

    const unsigned char expect[64] = {
        8, 7, 6, 5, 4, 3, 2, 1,                    // record_count
        0xE0, 0x01, 0, 0, 0, 0, 0, 0,              // data_start_64
        0x41, 0, 0, 0, 0, 0, 0, 0,                 // record_size_64
        1, 0, 0, 0, 0, 0, 0, 0,                    // autoq_next
        0x0D, 0, 0, 0,                             // table_flags
        2, 0, 0, 0,                                // null_bitmap_bytes
        0x88, 0x77, 0x66, 0x55, 0x44, 0x33, 0x22, 0x11,  // write_generation
        1, 2, 3, 4, 5, 6, 7, 8,                    // protect_change
        0xA1, 0, 0, 0, 0, 0, 0, 0,                 // protect_read
    };
    unsigned char got[64];
    xbase::disk::encode(e, got);
    same(got, expect, 64, "LargeHeaderExtension encodes little-endian at the spec offsets");

    xbase::LargeHeaderExtension back{};
    xbase::disk::decode(expect, back);
    check(back.record_count == e.record_count && back.data_start_64 == e.data_start_64 &&
          back.record_size_64 == e.record_size_64 && back.autoq_next == 1 &&
          back.table_flags == 0x0D && back.null_bitmap_bytes == 2 &&
          back.write_generation == 0x1122334455667788ull && back.protect_change == e.protect_change && back.protect_read == 0xA1,
          "LargeHeaderExtension decodes");

    std::stringstream ss;
    check(xbase::disk::write(ss, e), "extension write to stream");
    check(ss.str().size() == 64, "extension writes 64 bytes");
    xbase::LargeHeaderExtension rd{};
    check(xbase::disk::read(ss, rd) && rd.record_count == e.record_count, "extension read from stream");
    std::stringstream shortss(std::string(63, '\0'));
    check(!xbase::disk::read(shortss, rd), "a 63-byte extension is refused");
}

void test_meta_header_and_entries()
{
    xbase::X64MetaHeader mh{};
    std::memcpy(mh.magic, "X64M", 4);
    mh.version = 2;
    mh.flags = 0;
    mh.total_length = 0x00000102u;
    mh.table_name_offset = 0;
    mh.table_name_length = 0x0007;
    mh.field_entry_offset = 44;
    mh.field_count = 3;
    mh.string_pool_offset = 0x5C;
    mh.string_pool_length = 0xA6;
    mh.checksum = 0xA1B2C3D4u;

    const unsigned char expect[44] = {
        'X', '6', '4', 'M',
        2, 0,  0, 0,                 // version, flags
        0x02, 0x01, 0, 0,            // total_length
        0, 0, 0, 0,                  // table_name_offset
        7, 0,  0, 0,                 // table_name_length, reserved0
        44, 0, 0, 0,                 // field_entry_offset
        3, 0, 0, 0,                  // field_count
        0x5C, 0, 0, 0,               // string_pool_offset
        0xA6, 0, 0, 0,               // string_pool_length
        0xD4, 0xC3, 0xB2, 0xA1,      // checksum
        0, 0, 0, 0,                  // reserved1
    };
    unsigned char got[44];
    xbase::disk::encode(mh, got);
    same(got, expect, 44, "X64MetaHeader encodes little-endian");
    xbase::X64MetaHeader mb{};
    xbase::disk::decode(expect, mb);
    check(std::memcmp(mb.magic, "X64M", 4) == 0 && mb.total_length == 0x102 &&
          mb.checksum == 0xA1B2C3D4u && mb.field_count == 3, "X64MetaHeader decodes");

    xbase::X64FieldMetaEntry fe{};
    fe.field_index = 2;
    fe.name_offset = 0x0107;
    fe.name_length = 17;
    fe.flags = 0x8001;
    fe.field_length = 0x00012345u;
    const unsigned char efe[16] = {2, 0, 0, 0,  0x07, 0x01, 0, 0,  17, 0,  0x01, 0x80,
                                   0x45, 0x23, 0x01, 0};
    unsigned char gfe[16];
    xbase::disk::encode(fe, gfe);
    same(gfe, efe, 16, "X64FieldMetaEntry encodes little-endian");
    xbase::X64FieldMetaEntry fb{};
    xbase::disk::decode(efe, fb);
    check(fb.flags == 0x8001 && fb.field_length == 0x12345u && fb.name_offset == 0x107,
          "X64FieldMetaEntry decodes");

    xbase::X64FieldNameEntry ne{};
    ne.field_index = 1; ne.name_offset = 9; ne.name_length = 0x0102; ne.flags = 0;
    const unsigned char ene[12] = {1, 0, 0, 0,  9, 0, 0, 0,  0x02, 0x01,  0, 0};
    unsigned char gne[12];
    xbase::disk::encode(ne, gne);
    same(gne, ene, 12, "X64FieldNameEntry encodes little-endian");

    xbase::X64MetaLocator loc{};
    loc.meta_offset = 0x0000000100000200ull; loc.meta_length = 0x40; loc.meta_version = 2; loc.meta_flags = 0;
    const unsigned char eloc[16] = {0x00, 0x02, 0, 0, 1, 0, 0, 0,  0x40, 0, 0, 0,  2, 0,  0, 0};
    unsigned char gloc[16];
    xbase::disk::encode(loc, gloc);
    same(gloc, eloc, 16, "X64MetaLocator encodes little-endian");
}

} // namespace

int main()
{
    test_extension();
    test_meta_header_and_entries();
    if (g_fail) {
        std::printf("x64 header codec: %d failure(s)\n", g_fail);
        return 1;
    }
    std::printf("x64 header codec: PASS\n");
    return 0;
}
