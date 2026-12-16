// @dottalk.file v1
// subsystem: tests
// layer: test
// owns:
// project: project.x64base.runtime
// lane: AIF-186
// owner: member.derald
// status: supported

// AIF-186 (rulings M-a2, M-b): the generated local index stub codec, SCX and
// SIX (src/formats/spec/local_index.json -> include/xbase/formats/local_index.gen.hpp).
// Byte literals only, so this proves little-endian output on ANY host.
#include "xindex/local_index_stub.hpp"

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
    xindex::LocalIndexHeader h{};
    std::memcpy(h.family, "IDX", 4);
    h.format = static_cast<std::uint32_t>(xindex::LocalIndexFormat::SCX);
    h.version = 1;
    h.fp.codec_version = 1;
    h.fp.cpr = 0x0123;
    h.fp.field_count = 2;
    h.fp.key_hash = 0xA1B2C3D4u;
    h.tag_count = 3;
    h.tag_dir_offset = 56;
    h.reserved1 = 0x0102030405060708ull;

    const unsigned char expect[56] = {
        'I', 'D', 'X', 0,                // family
        2, 0, 0, 0,                      // format SCX
        1, 0, 0, 0,                      // version
        1, 0, 0, 0,                      // fp.codec_version
        0x23, 0x01, 0, 0,                // fp.cpr
        2, 0, 0, 0,                      // fp.field_count
        0xD4, 0xC3, 0xB2, 0xA1,          // fp.key_hash
        3, 0, 0, 0,                      // tag_count
        56, 0, 0, 0, 0, 0, 0, 0,         // tag_dir_offset
        0, 0, 0, 0, 0, 0, 0, 0,          // reserved0
        8, 7, 6, 5, 4, 3, 2, 1,          // reserved1
    };
    unsigned char got[56];
    xindex::disk::encode(h, got);
    same(got, expect, 56, "LocalIndexHeader encodes little-endian at the spec offsets");

    xindex::LocalIndexHeader back{};
    xindex::disk::decode(expect, back);
    check(std::memcmp(back.family, "IDX", 4) == 0 && back.format == 2 && back.fp.cpr == 0x0123 &&
          back.fp.key_hash == 0xA1B2C3D4u && back.tag_count == 3 && back.tag_dir_offset == 56 &&
          back.reserved1 == h.reserved1, "LocalIndexHeader decodes");

    std::stringstream ss;
    check(xindex::disk::write(ss, h) && ss.str().size() == 56, "LocalIndexHeader writes 56 bytes");
    xindex::LocalIndexHeader rd{};
    check(xindex::disk::read(ss, rd) && rd.tag_count == 3, "LocalIndexHeader reads back");
    std::stringstream shortss(std::string(55, '\0'));
    check(!xindex::disk::read(shortss, rd), "a 55-byte header is refused");
}

void test_tag_desc()
{
    xindex::TagDesc d{};
    std::memcpy(d.name, "LASTNAME", 8);
    d.field_index1 = 4;
    d.flags = xindex::LIF_DESC;
    d.root_offset = 0x10A0;
    d.entry_count = 0x0000000100000002ull;

    unsigned char got[56];
    xindex::disk::encode(d, got);
    check(std::memcmp(got, "LASTNAME", 8) == 0 && got[8] == 0, "name at 0");
    const unsigned char tail[24] = {
        4, 0, 0, 0,                          // field_index1
        1, 0, 0, 0,                          // flags: descending
        0xA0, 0x10, 0, 0, 0, 0, 0, 0,        // root_offset
        2, 0, 0, 0, 1, 0, 0, 0,              // entry_count
    };
    same(got + 32, tail, 24, "field_index1, flags, root_offset, entry_count at 32");

    xindex::TagDesc back{};
    xindex::disk::decode(got, back);
    check(std::strcmp(back.name, "LASTNAME") == 0 && back.field_index1 == 4 &&
          back.flags == xindex::LIF_DESC && back.root_offset == 0x10A0 &&
          back.entry_count == d.entry_count, "TagDesc decodes");
}

} // namespace

int main()
{
    test_header();
    test_tag_desc();
    if (g_fail) { std::printf("local index codec: %d failure(s)\n", g_fail); return 1; }
    std::printf("local index codec: PASS\n");
    return 0;
}
