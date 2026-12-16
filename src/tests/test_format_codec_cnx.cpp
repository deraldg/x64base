// @dottalk.file v1
// subsystem: tests
// layer: test
// owns:
// project: project.x64base.runtime
// lane: AIF-186
// owner: member.derald
// status: supported

// AIF-186 (rulings M-a2, M-b): the generated house CNX container codec
// (src/formats/spec/cnx.json -> include/xbase/formats/cnx.gen.hpp).
// Byte literals only, so this proves little-endian output on ANY host.
#include "cnx/cnx.hpp"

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
    cnxfile::CNXHeader h{};
    h.tagdir_offset = 0x1000;
    h.tag_count = 2;
    h.reserved1 = 0x0102030405060708ull;

    const unsigned char expect[56] = {
        'C', 'N', 'X', '1',              // magic 0x31584E43
        1, 0, 0, 0,                      // version
        0x00, 0x10, 0, 0,                // page_size 4096
        0, 0, 0, 0,                      // flags
        0x00, 0x10, 0, 0, 0, 0, 0, 0,    // tagdir_offset 4096
        2, 0, 0, 0,                      // tag_count
        0, 0, 0, 0,                      // reserved0
        8, 7, 6, 5, 4, 3, 2, 1,          // reserved1
        0, 0, 0, 0, 0, 0, 0, 0,          // reserved2
        0, 0, 0, 0, 0, 0, 0, 0,          // reserved3
    };
    unsigned char got[56];
    cnxfile::disk::encode(h, got);
    same(got, expect, 56, "CNXHeader encodes little-endian at the spec offsets");

    cnxfile::CNXHeader back{};
    cnxfile::disk::decode(expect, back);
    check(back.magic == cnxfile::CNX_MAGIC && back.tagdir_offset == 0x1000 && back.tag_count == 2 &&
          back.reserved1 == h.reserved1, "CNXHeader decodes");

    std::stringstream ss;
    check(cnxfile::disk::write(ss, h) && ss.str().size() == 56, "CNXHeader writes 56 bytes");
    cnxfile::CNXHeader rd{};
    check(cnxfile::disk::read(ss, rd) && rd.tag_count == 2, "CNXHeader reads back");
    std::stringstream shortss(std::string(55, '\0'));
    check(!cnxfile::disk::read(shortss, rd), "a 55-byte header is refused");
}

void test_tag_entry()
{
    cnxfile::TagDirEntry e{};
    std::memcpy(e.name, "NAME", 4);
    e.tag_id = 1;
    e.pad0[0] = 0xF9; e.pad0[1] = 0x7F;   // whatever the struct holds, the hole goes out as written
    e.root_page_off = 0x10C0;
    e.key_type = 0;
    e.stats_rec = 3;
    e.updated_ts = 0x000000006B19CA60ull;

    unsigned char got[96];
    cnxfile::disk::encode(e, got);
    check(std::memcmp(got, "NAME", 4) == 0 && got[4] == 0, "name at 0");
    const unsigned char ids[12] = {1, 0, 0, 0,  0, 0, 0, 0,  0, 0, 0, 0};
    same(got + 32, ids, 12, "tag_id, flags, collation_id at 32");
    const unsigned char rp[8] = {0xC0, 0x10, 0, 0, 0, 0, 0, 0};
    same(got + 64, rp, 8, "root_page_off little-endian at 64");
    const unsigned char sr[16] = {3, 0, 0, 0, 0, 0, 0, 0,  0x60, 0xCA, 0x19, 0x6B, 0, 0, 0, 0};
    same(got + 80, sr, 16, "stats_rec, updated_ts at 80");

    cnxfile::TagDirEntry z{};
    unsigned char gz[96];
    cnxfile::disk::encode(z, gz);
    const unsigned char zero4[4] = {0, 0, 0, 0};
    same(gz + 44, zero4, 4, "a default entry writes a zero alignment hole at 44");

    cnxfile::TagDirEntry back{};
    cnxfile::disk::decode(got, back);
    check(std::strcmp(back.name, "NAME") == 0 && back.root_page_off == 0x10C0 &&
          back.stats_rec == 3 && back.updated_ts == e.updated_ts, "TagDirEntry decodes");
}

} // namespace

int main()
{
    test_header();
    test_tag_entry();
    if (g_fail) { std::printf("CNX codec: %d failure(s)\n", g_fail); return 1; }
    std::printf("CNX codec: PASS\n");
    return 0;
}
