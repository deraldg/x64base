// @dottalk.file v1
// subsystem: tests
// layer: test
// owns:
// project: project.x64base.runtime
// lane: AIF-186
// owner: member.derald
// status: supported

// AIF-186 (rulings M-a2, M-b): the generated house CDX container codec
// (src/formats/spec/cdx.json -> include/xbase/formats/cdx.gen.hpp).
// Byte literals only, so this proves little-endian output on ANY host.
#include "cdx/cdx.hpp"

#include <cstdio>
#include <cstring>
#include <sstream>
#include <string>

namespace {

int g_fail = 0;

void check(bool ok, const char* what)
{
    if (!ok) { std::printf("FAIL: %s\n", what); ++g_fail; }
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

void test_header()
{
    cdxfile::CDXHeader h{};
    h.flags = cdxfile::CDX_HDRF_DIRTY;
    h.tagdir_offset = 0x00000001000000C8ull;
    h.tag_count = 3;
    h.reserved3 = 0x0102030405060708ull;

    const unsigned char expect[56] = {
        'C', 'D', 'X', '1',              // magic 0x31584443
        1, 0, 0, 0,                      // version
        0x00, 0x10, 0, 0,                // page_size 4096
        1, 0, 0, 0,                      // flags (dirty)
        0xC8, 0, 0, 0, 1, 0, 0, 0,       // tagdir_offset
        3, 0, 0, 0,                      // tag_count
        0, 0, 0, 0,                      // reserved0
        0, 0, 0, 0, 0, 0, 0, 0,          // reserved1
        0, 0, 0, 0, 0, 0, 0, 0,          // reserved2
        8, 7, 6, 5, 4, 3, 2, 1,          // reserved3
    };
    unsigned char got[56];
    cdxfile::disk::encode(h, got);
    same(got, expect, 56, "CDXHeader encodes little-endian at the spec offsets");

    cdxfile::CDXHeader back{};
    cdxfile::disk::decode(expect, back);
    check(back.magic == cdxfile::CDX_MAGIC && back.tagdir_offset == h.tagdir_offset &&
          back.tag_count == 3 && back.reserved3 == h.reserved3, "CDXHeader decodes");

    std::stringstream ss;
    check(cdxfile::disk::write(ss, h) && ss.str().size() == 56, "CDXHeader writes 56 bytes");
    cdxfile::CDXHeader rd{};
    check(cdxfile::disk::read(ss, rd) && rd.tagdir_offset == h.tagdir_offset, "CDXHeader reads back");
    std::stringstream shortss(std::string(55, '\0'));
    check(!cdxfile::disk::read(shortss, rd), "a 55-byte header is refused");
}

void test_bind()
{
    cdxfile::TableBind b{};
    for (int i = 0; i < 16; ++i) b.table_uuid[i] = static_cast<std::uint8_t>(0xA0 + i);
    b.schema_hash64 = 0x1122334455667788ull;
    b.record_len = 0x41;
    b.field_count = 5;
    std::memcpy(b.table_basename, "STUDENTS", 8);
    b.build_dbftime = 0x0000000065A1B2C3ull;

    unsigned char got[144];
    cdxfile::disk::encode(b, got);
    check(got[0] == 0xA0 && got[15] == 0xAF, "table_uuid bytes in order");
    const unsigned char sh[8] = {0x88, 0x77, 0x66, 0x55, 0x44, 0x33, 0x22, 0x11};
    same(got + 16, sh, 8, "schema_hash64 little-endian at 16");
    const unsigned char rl[8] = {0x41, 0, 0, 0, 5, 0, 0, 0};
    same(got + 24, rl, 8, "record_len, field_count at 24");
    check(std::memcmp(got + 32, "STUDENTS", 8) == 0 && got[40] == 0, "table_basename at 32");
    const unsigned char bt[8] = {0xC3, 0xB2, 0xA1, 0x65, 0, 0, 0, 0};
    same(got + 72, bt, 8, "build_dbftime little-endian at 72");

    cdxfile::TableBind back{};
    cdxfile::disk::decode(got, back);
    check(back.schema_hash64 == b.schema_hash64 && back.field_count == 5 &&
          std::strcmp(back.table_basename, "STUDENTS") == 0, "TableBind decodes");
}

void test_tag_entry()
{
    cdxfile::TagDirEntry e{};
    std::memcpy(e.name, "LNAME", 5);
    e.tag_id = 2;
    e.flags = 0x10;
    e.collation_id = 0;
    e.expr_hash64 = 0xDEADBEEFCAFEF00Dull;
    e.root_page_off = 0x0128;
    e.key_type = 1;
    e.key_len = 20;
    e.stats_rec = 200;
    e.updated_ts = 0x0000000065A1B2C3ull;

    unsigned char got[96];
    cdxfile::disk::encode(e, got);
    check(std::memcmp(got, "LNAME", 5) == 0 && got[5] == 0, "name at 0");
    const unsigned char ids[16] = {2, 0, 0, 0,  0x10, 0, 0, 0,  0, 0, 0, 0,  0, 0, 0, 0};
    same(got + 32, ids, 16, "tag_id, flags, collation_id, zero pad at 32");
    const unsigned char eh[8] = {0x0D, 0xF0, 0xFE, 0xCA, 0xEF, 0xBE, 0xAD, 0xDE};
    same(got + 48, eh, 8, "expr_hash64 little-endian at 48");
    const unsigned char rp[8] = {0x28, 0x01, 0, 0, 0, 0, 0, 0};
    same(got + 64, rp, 8, "root_page_off at 64");
    const unsigned char kt[16] = {1, 0, 0, 0,  20, 0, 0, 0,  200, 0, 0, 0, 0, 0, 0, 0};
    same(got + 72, kt, 16, "key_type, key_len, stats_rec at 72");

    cdxfile::TagDirEntry back{};
    cdxfile::disk::decode(got, back);
    check(std::strcmp(back.name, "LNAME") == 0 && back.expr_hash64 == e.expr_hash64 &&
          back.root_page_off == 0x128 && back.stats_rec == 200 && back.updated_ts == e.updated_ts,
          "TagDirEntry decodes");
}

} // namespace

int main()
{
    test_header();
    test_bind();
    test_tag_entry();
    if (g_fail) { std::printf("CDX codec: %d failure(s)\n", g_fail); return 1; }
    std::printf("CDX codec: PASS\n");
    return 0;
}
