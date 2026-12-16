// @dottalk.file v1
// subsystem: tests
// layer: test
// owns: test_format_codec_dtx
// project: project.x64base.runtime
// lane: AIF-186
// owner: member.derald
// status: supported

// AIF-186 (rulings M-a2, M-b): the generated DTX memo-store codec
// (src/formats/spec/dtx.json -> include/xbase/formats/dtx.gen.hpp).
// Byte literals only, so this proves little-endian output on ANY host.
#include "memo/dtx_format.hpp"

#include <cstdio>
#include <cstring>
#include <sstream>
#include <string>
#include <vector>

namespace {

namespace dtx = dottalk::memo::dtx;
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

void test_file_header()
{
    dtx::DtxHeader h = dtx::make_default_header();
    h.next_object_id = 0x0102030405060708ull;
    h.append_offset  = 0x0000000000011230ull;
    h.header_crc32   = 0xCAFEBABEu;

    std::vector<unsigned char> got(4096, 0xEE);
    dtx::disk::encode(h, got.data());
    const unsigned char expect[96] = {
        'D', 'T', 'X', '1',
        1, 0,  0, 0,                        // version 1.0
        0x00, 0x10, 0, 0,                   // header_bytes 4096
        16, 0, 0, 0,                        // object_align
        0, 0, 0, 0,                         // file_flags
        8, 7, 6, 5, 4, 3, 2, 1,             // next_object_id
        0, 0, 0, 0, 0, 0, 0, 0,             // live
        0, 0, 0, 0, 0, 0, 0, 0,             // dead
        0x00, 0x10, 0, 0, 0, 0, 0, 0,       // first_object_offset 4096
        0x30, 0x12, 0x01, 0, 0, 0, 0, 0,    // append_offset
        0, 0, 0, 0, 0, 0, 0, 0,             // root1
        0, 0, 0, 0, 0, 0, 0, 0,             // root2
        0, 0, 0, 0, 0, 0, 0, 0,             // root3
        0xBE, 0xBA, 0xFE, 0xCA,             // header_crc32
        0, 0, 0, 0,                         // reserved32
        0, 0, 0, 0,                         // first 4 pad bytes
    };
    same(got.data(), expect, 96, "DtxHeader encodes little-endian at the spec offsets");
    bool pad_zero = true;
    for (std::size_t i = 92; i < 4096; ++i) pad_zero = pad_zero && got[i] == 0;
    check(pad_zero, "DtxHeader pad is written (zero), every byte of 4096");

    dtx::DtxHeader back{};
    dtx::disk::decode(got.data(), back);
    check(std::memcmp(back.magic, "DTX1", 4) == 0 && back.next_object_id == h.next_object_id &&
          back.append_offset == h.append_offset && back.header_crc32 == 0xCAFEBABEu &&
          back.header_bytes == 4096, "DtxHeader decodes");

    std::stringstream ss;
    check(dtx::disk::write(ss, h) && ss.str().size() == 4096, "DtxHeader writes 4096 bytes");
    dtx::DtxHeader rd{};
    check(dtx::disk::read(ss, rd) && rd.append_offset == h.append_offset, "DtxHeader reads back");
}

void test_object_header()
{
    dtx::DtxObjectHeader o = dtx::make_object_header(0x00000000DEADBEEFull, 0x0102);
    o.logical_bytes = 0x0102;
    o.previous_version_of = 7;

    unsigned char got[56];
    dtx::disk::encode(o, got);
    check(std::memcmp(got, "OBJ1", 4) == 0, "object tag");
    const unsigned char id[8] = {0xEF, 0xBE, 0xAD, 0xDE, 0, 0, 0, 0};
    same(got + 8, id, 8, "object_id little-endian at offset 8");
    const unsigned char pb[8] = {0x02, 0x01, 0, 0, 0, 0, 0, 0};
    same(got + 16, pb, 8, "payload_bytes little-endian at offset 16");
    const unsigned char pv[8] = {7, 0, 0, 0, 0, 0, 0, 0};
    same(got + 40, pv, 8, "previous_version_of at offset 40");

    dtx::DtxObjectHeader back{};
    dtx::disk::decode(got, back);
    check(back.object_id == 0xDEADBEEFull && back.payload_bytes == 0x0102 &&
          back.previous_version_of == 7 && back.state == o.state && back.kind == o.kind,
          "DtxObjectHeader decodes");
}

} // namespace

int main()
{
    test_file_header();
    test_object_header();
    if (g_fail) { std::printf("DTX codec: %d failure(s)\n", g_fail); return 1; }
    std::printf("DTX codec: PASS\n");
    return 0;
}
