// @dottalk.file v1
// subsystem: tests
// layer: test
// owns:
// project: project.x64base.runtime
// lane:
// owner: member.derald
// status: experimental

// test_fpt_reader.cpp -- read-only FoxPro/VFP .fpt reader (xbase::fpt).
// Builds small .fpt files byte by byte, so the expected bytes are known
// without VFP. Real-file proof (VFPX Northwind/employee) is recorded in
// docs/maintenance/GENERAL_FIELD_FPT_READS_SCOPING_V1.md.

#include "xbase/fpt_reader.hpp"

#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

namespace fs = std::filesystem;
using xbase::fpt::ReadStatus;
using xbase::fpt::read_memo;

static int g_fail = 0;
#define CHECK(cond) do { if (!(cond)) { ++g_fail; \
    std::cerr << "FAIL line " << __LINE__ << ": " #cond "\n"; } } while (0)

static void put_be32(std::vector<unsigned char>& b, std::size_t at, std::uint32_t v) {
    b[at] = (unsigned char)(v >> 24); b[at + 1] = (unsigned char)(v >> 16);
    b[at + 2] = (unsigned char)(v >> 8); b[at + 3] = (unsigned char)v;
}

static void put_block(std::vector<unsigned char>& b, std::uint32_t block, std::uint32_t bs,
                      std::uint32_t type, const std::string& payload) {
    const std::size_t off = std::size_t(block) * bs;
    if (b.size() < off + 8 + payload.size()) b.resize(off + 8 + payload.size(), 0);
    put_be32(b, off, type);
    put_be32(b, off + 4, (std::uint32_t)payload.size());
    for (std::size_t i = 0; i < payload.size(); ++i) b[off + 8 + i] = (unsigned char)payload[i];
}

static std::string ptr4(std::uint32_t block) {
    std::string s(4, '\0');
    for (int i = 0; i < 4; ++i) s[i] = char((block >> (8 * i)) & 0xFF);
    // Mirror the text codec: trailing SPACES only are stripped.
    while (!s.empty() && s.back() == ' ') s.pop_back();
    return s;
}

static fs::path write_file(const fs::path& p, const std::vector<unsigned char>& b) {
    std::ofstream o(p, std::ios::binary | std::ios::trunc);
    o.write(reinterpret_cast<const char*>(b.data()), (std::streamsize)b.size());
    return p;
}

int main() {
    const fs::path dir = fs::temp_directory_path() / "dottalk_fpt_reader_test";
    fs::create_directories(dir);

    const std::uint32_t bs = 64;
    std::vector<unsigned char> b(512, 0);
    b[6] = 0; b[7] = (unsigned char)bs;                       // block size 64, BE
    const std::string text = "Soft drinks, coffees, teas";
    std::string obj = std::string("\x15\x1c", 2) + std::string(40, 'x') + std::string(3, '\0');
    put_block(b, 8, bs, 1, text);                             // M
    put_block(b, 10, bs, 2, obj);                             // G (NULs inside)
    put_block(b, 0x20, bs, 1, "block-thirty-two");            // pointer bytes 20 00 00 00
    put_block(b, 12, bs, 0, "pic");                           // P
    put_be32(b, 0, 0x30);                                     // next free (unused by reader)
    const std::string fpt = write_file(dir / "t.fpt", b).string();

    // Text memo, width 4.
    auto r = read_memo(fpt, 'M', 4, ptr4(8));
    CHECK(r.status == ReadStatus::Ok && r.bytes == text && r.block_type == 1);

    // General: byte-exact, embedded NULs kept.
    r = read_memo(fpt, 'G', 4, ptr4(10));
    CHECK(r.status == ReadStatus::Ok && r.bytes == obj && r.block_type == 2);

    // Picture.
    r = read_memo(fpt, 'P', 4, ptr4(12));
    CHECK(r.status == ReadStatus::Ok && r.bytes == "pic");

    // The text codec strips TRAILING SPACES, which for a 4-byte LE pointer are
    // its HIGH bytes. Block 0x20000008 decodes to "\x08\0\0"; padding that
    // back with zeros would silently read block 8's text. It must be restored
    // with 0x20 and refuse as past EOF.
    CHECK(ptr4(0x20000008u).size() == 3);
    r = read_memo(fpt, 'M', 4, ptr4(0x20000008u));
    CHECK(r.status == ReadStatus::Error && r.error.find("past end") != std::string::npos);

    // Low byte 0x20 is not stripped (block 0x20 = 32).
    r = read_memo(fpt, 'M', 4, ptr4(0x20));
    CHECK(r.status == ReadStatus::Ok && r.bytes == "block-thirty-two");

    // NULL: zero pointer, and four spaces (stripped to empty).
    CHECK(read_memo(fpt, 'M', 4, std::string(4, '\0')).status == ReadStatus::Null);
    CHECK(read_memo(fpt, 'M', 4, std::string()).status == ReadStatus::Null);

    // dBASE/Fox 2.x ASCII pointer, width 10.
    r = read_memo(fpt, 'M', 10, "         8");
    CHECK(r.status == ReadStatus::Ok && r.bytes == text);
    CHECK(read_memo(fpt, 'M', 10, "          ").status == ReadStatus::Null);
    CHECK(read_memo(fpt, 'M', 10, "      12a4").status == ReadStatus::Error);

    // Width decides, never sniffing: "1234" as a 4-byte pointer is block
    // 0x34333231, far past EOF -- an error, never block 1234.
    r = read_memo(fpt, 'M', 4, "1234");
    CHECK(r.status == ReadStatus::Error && r.error.find("past end") != std::string::npos);

    // Block-type mismatch refuses (ruling G-f).
    r = read_memo(fpt, 'G', 4, ptr4(8));
    CHECK(r.status == ReadStatus::Error && r.error.find("expects 2") != std::string::npos);

    // Other widths refuse.
    CHECK(read_memo(fpt, 'M', 8, ptr4(8)).status == ReadStatus::Error);

    // Length past EOF.
    {
        auto c = b;
        put_be32(c, std::size_t(8) * bs + 4, 1u << 20);
        const std::string p = write_file(dir / "len.fpt", c).string();
        r = read_memo(p, 'M', 4, ptr4(8));
        CHECK(r.status == ReadStatus::Error && r.error.find("claims") != std::string::npos);
    }
    // Block size 0.
    {
        auto c = b; c[6] = 0; c[7] = 0;
        const std::string p = write_file(dir / "bs0.fpt", c).string();
        CHECK(read_memo(p, 'M', 4, ptr4(8)).status == ReadStatus::Error);
    }
    // Short / missing file.
    {
        const std::string p = write_file(dir / "short.fpt", std::vector<unsigned char>(100, 0)).string();
        CHECK(read_memo(p, 'M', 4, ptr4(8)).status == ReadStatus::Error);
        CHECK(read_memo((dir / "missing.fpt").string(), 'M', 4, ptr4(8)).status == ReadStatus::Error);
    }

    // The reader must not write: file bytes unchanged.
    {
        std::ifstream in(fpt, std::ios::binary);
        std::vector<unsigned char> after((std::istreambuf_iterator<char>(in)), {});
        CHECK(after == b);
    }

    std::error_code ec;
    fs::remove_all(dir, ec);
    if (g_fail) { std::cerr << g_fail << " check(s) failed\n"; return 1; }
    std::cout << "fpt_reader: all checks passed\n";
    return 0;
}
