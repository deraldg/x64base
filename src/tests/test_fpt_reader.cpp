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

#include "xbase.hpp"
#include "xbase/dbf_create.hpp"
#include "xbase/fpt_reader.hpp"
#include "xbase/ole_unwrap.hpp"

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

// ---- OLE General value builders (layout measured on VFPX samples) ---------
static void le16(std::string& s, std::uint32_t v) { s.push_back(char(v)); s.push_back(char(v >> 8)); }
static void le32(std::string& s, std::uint32_t v) { for (int i = 0; i < 4; ++i) s.push_back(char(v >> (8 * i))); }
static void lpas(std::string& s, const std::string& v) {
    le32(s, std::uint32_t(v.size() + 1)); s += v; s.push_back('\0');
}
static std::string general(const std::string& cls, const std::string& native, std::uint32_t format = 2) {
    std::string hdr;                       // Access-style header, 0x1C15
    le16(hdr, 0x1C15); le16(hdr, 0);       // size patched below
    le16(hdr, 2); le16(hdr, 0); le16(hdr, 0);
    hdr += "Picture"; hdr.push_back('\0');
    hdr[2] = char(hdr.size()); hdr[3] = char(hdr.size() >> 8);
    std::string s = hdr;
    le32(s, 0x00000501); le32(s, format);
    lpas(s, cls); le32(s, 0); le32(s, 0);  // empty topic and item
    le32(s, std::uint32_t(native.size())); s += native;
    s += "PRESENTATION-DATA-IGNORED";
    return s;
}
static std::string bmp(std::size_t total) {
    std::string b = "BM"; le32(b, std::uint32_t(total));
    while (b.size() < total) b.push_back(char(b.size() * 7));
    return b;
}

static void ole_checks() {
    using xbase::ole::unwrap_general;
    // PBrush: BMP by its own size field; trailing native padding is dropped,
    // as measured (10,648-byte BMP in a 10,656-byte native block).
    const std::string pic = bmp(70);
    auto u = unwrap_general(general("PBrush", pic + std::string(8, '\0')));
    CHECK(u.ok && u.bytes == pic && u.kind == "BMP" && u.class_name == "PBrush");

    // Package, with and without a leading size word.
    const std::string payload = std::string("hello\0world", 11);
    std::string pkg; le16(pkg, 2);
    pkg += std::string("notes.txt\0C:\\docs\\notes.txt\0", 28);
    le32(pkg, 0x00030000);
    const std::string temp = std::string("C:\\tmp\\notes.txt\0", 17);
    le32(pkg, std::uint32_t(temp.size())); pkg += temp;
    le32(pkg, std::uint32_t(payload.size())); pkg += payload;
    u = unwrap_general(general("Package", pkg));
    CHECK(u.ok && u.bytes == payload && u.file_name == "notes.txt");
    std::string sized; le32(sized, std::uint32_t(pkg.size())); sized += pkg;
    u = unwrap_general(general("Package", sized));
    CHECK(u.ok && u.bytes == payload);

    // Refusals.
    u = unwrap_general(general("MSGraph", "whatever"));
    CHECK(!u.ok && u.class_name == "MSGraph" && u.error.find("RAW") != std::string::npos);
    CHECK(!unwrap_general(general("PBrush", "notabmp-at-all")).ok);
    CHECK(!unwrap_general(general("PBrush", bmp(70).substr(0, 40))).ok);   // size > native
    CHECK(!unwrap_general(general("PBrush", pic, 1)).ok);                 // linked, not embedded
    CHECK(!unwrap_general("plain bytes").ok);
    const std::string g = general("PBrush", pic);
    CHECK(!unwrap_general(g.substr(0, g.size() / 3)).ok);                  // truncated
    CHECK(!unwrap_general(general("Package", pkg.substr(0, 20))).ok);
}

// AIF-070 W0: the .fpt seed CREATE writes must match VFP 9's own (measured
// 2026-12-04): 512 bytes, next free 8 at bytes 0-3, bytes 4-5 zero, block
// size 64 at bytes 6-7, all big-endian. The old seed put the block size at
// bytes 4-5 and next free at 1, and VFP 9 refused the table.
static void seed_checks(const fs::path& dir) {
    using namespace xbase::dbf_create;
    for (Flavor fl : {Flavor::VFP, Flavor::FOX26}) {
        const fs::path dbf = dir / (fl == Flavor::VFP ? "seedv.dbf" : "seedf.dbf");
        std::vector<FieldSpec> spec(2);
        spec[0].name = "ID"; spec[0].type = 'N'; spec[0].len = 4;
        spec[1].name = "NOTES"; spec[1].type = 'M'; spec[1].len = (fl == Flavor::VFP) ? 4 : 10;
        std::string err;
        CHECK(create_dbf(dbf.string(), spec, fl, err));
        fs::path fpt = dbf; fpt.replace_extension(".fpt");
        std::ifstream in(fpt, std::ios::binary);
        std::vector<unsigned char> h((std::istreambuf_iterator<char>(in)), {});
        CHECK(h.size() == 512);
        if (h.size() < 8) continue;
        CHECK(h[0] == 0 && h[1] == 0 && h[2] == 0 && h[3] == 8);
        CHECK(h[4] == 0 && h[5] == 0);
        CHECK(h[6] == 0 && h[7] == 64);
        // A NULL pointer reads as NULL against the seed, and the reader
        // accepts the header (block size 64, not 0).
        CHECK(read_memo(fpt.string(), 'M', 4, std::string(4, '\0')).status == ReadStatus::Null);
        // Nothing is allocated yet, so block 8 is past the end.
        const auto r = read_memo(fpt.string(), 'M', 4, ptr4(8));
        CHECK(r.status == ReadStatus::Error && r.error.find("past end") != std::string::npos);
    }
}

// DQ-0242: a new row's empty Blob (W) slot is block 0, four zero bytes, as M, G
// and P already were (AIF-070 W0). Spaces there would be a pointer to block
// 0x20202020. Checked after the append and again after the row is rewritten; a
// slot that holds a pointer keeps it.
static void blank_slot_checks(const fs::path& dir) {
    using namespace xbase::dbf_create;
    const fs::path dbf = dir / "blankw.dbf";
    std::vector<FieldSpec> spec(3);
    spec[0].name = "ID"; spec[0].type = 'N'; spec[0].len = 4;
    spec[1].name = "NOTES"; spec[1].type = 'M'; spec[1].len = 4;
    spec[2].name = "PIC"; spec[2].type = 'C'; spec[2].len = 4;   // retyped below; CREATE has no VFP W
    std::string err;
    CHECK(create_dbf(dbf.string(), spec, Flavor::VFP, err));
    {
        std::fstream f(dbf, std::ios::in | std::ios::out | std::ios::binary);
        f.seekp(32 + 2 * 32 + 11);
        f.put('W');
    }
    const auto slots = [&dbf](int row) {   // NOTES and PIC of a 0-based row
        std::ifstream in(dbf, std::ios::binary);
        const std::string b((std::istreambuf_iterator<char>(in)), {});
        const auto u16 = [&b](std::size_t at) {
            return std::size_t(static_cast<unsigned char>(b.at(at))) |
                   (std::size_t(static_cast<unsigned char>(b.at(at + 1))) << 8);
        };
        return b.substr(u16(8) + std::size_t(row) * u16(10) + 5, 8);
    };
    {
        xbase::DbArea a;
        a.open(dbf.string());
        CHECK(a.fields().at(2).type == 'W');
        CHECK(a.appendBlank());
    }
    CHECK(slots(0) == std::string(8, '\0'));
    {
        xbase::DbArea a;
        a.open(dbf.string());
        CHECK(a.gotoRec(1) && a.readCurrent() && a.set(1, "1") && a.writeCurrent());
        CHECK(a.set(3, std::string()) && a.writeCurrent());
    }
    CHECK(slots(0) == std::string(8, '\0'));
    {
        xbase::DbArea a;
        a.open(dbf.string());
        CHECK(a.gotoRec(1) && a.readCurrent());
        CHECK(a.set(3, std::string("\x08\0\0\0", 4)) && a.writeCurrent());
        CHECK(a.set(1, "2") && a.writeCurrent());
    }
    CHECK(slots(0) == std::string(4, '\0') + std::string("\x08\0\0\0", 4));
}

int main() {
    ole_checks();

    const fs::path dir = fs::temp_directory_path() / "dottalk_fpt_reader_test";
    fs::create_directories(dir);
    seed_checks(dir);
    blank_slot_checks(dir);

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

    // Blob (W): Visual FoxPro stores it in a type 1 block, like a memo. Any
    // other block type refuses.
    CHECK(xbase::fpt::expected_block_type('W') == 1);
    r = read_memo(fpt, 'W', 4, ptr4(8));
    CHECK(r.status == ReadStatus::Ok && r.bytes == text);
    CHECK(read_memo(fpt, 'W', 4, ptr4(12)).status == ReadStatus::Error);
    CHECK(read_memo(fpt, 'W', 4, std::string(4, '\0')).status == ReadStatus::Null);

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
