// @dottalk.file v1
// subsystem: xbase
// layer: implementation
// owns:
// project: project.x64base.runtime
// lane:
// owner: member.derald
// status: experimental

#include "xbase/fpt_reader.hpp"

#include <cctype>
#include <fstream>
#include <limits>

namespace xbase::fpt {
namespace {

std::uint32_t be32(const unsigned char* p) noexcept {
    return (std::uint32_t(p[0]) << 24) | (std::uint32_t(p[1]) << 16) |
           (std::uint32_t(p[2]) << 8)  |  std::uint32_t(p[3]);
}

MemoRead fail(std::string why) {
    MemoRead r;
    r.status = ReadStatus::Error;
    r.error = std::move(why);
    return r;
}

MemoRead null_value() {
    MemoRead r;
    r.status = ReadStatus::Null;
    return r;
}

} // namespace

int expected_block_type(char field_type) noexcept {
    switch (std::toupper(static_cast<unsigned char>(field_type))) {
        case 'P': return 0;
        case 'M': return 1;
        case 'W': return 1;   // DQ-0242: VFP stores a Blob in a type 1 block
        case 'G': return 2;
        default:  return -1;
    }
}

MemoRead read_memo(const std::string& memo_path,
                   char field_type,
                   std::uint32_t field_width,
                   const std::string& raw_field)
{
    // 1. Block number, by field width.
    std::uint64_t block = 0;
    if (field_width == 4) {
        if (raw_field.size() > 4)
            return fail("4-byte memo pointer decoded to " +
                        std::to_string(raw_field.size()) + " bytes");
        if (raw_field.empty()) return null_value();       // four spaces
        std::string b = raw_field;
        b.resize(4, ' ');                                  // codec stripped trailing 0x20
        const auto* u = reinterpret_cast<const unsigned char*>(b.data());
        block = std::uint32_t(u[0]) | (std::uint32_t(u[1]) << 8) |
                (std::uint32_t(u[2]) << 16) | (std::uint32_t(u[3]) << 24);
    } else if (field_width == 10) {
        std::string s;
        for (char c : raw_field)
            if (c != ' ' && c != '\0') s.push_back(c);
        if (s.empty()) return null_value();
        for (char c : s)
            if (!std::isdigit(static_cast<unsigned char>(c)))
                return fail("non-numeric ASCII memo pointer '" + s + "'");
        if (s.size() > 10) return fail("ASCII memo pointer too long");
        block = std::stoull(s);
    } else {
        return fail("memo pointer width " + std::to_string(field_width) +
                    " is not 4 or 10");
    }
    if (block == 0) return null_value();

    // 2. Header.
    std::ifstream in(memo_path, std::ios::binary);
    if (!in) return fail("cannot open memo file " + memo_path);
    in.seekg(0, std::ios::end);
    const std::streamoff fsize = in.tellg();
    unsigned char hdr[8]{};
    in.seekg(0);
    if (fsize < 512 || !in.read(reinterpret_cast<char*>(hdr), 8))
        return fail("memo file shorter than its 512-byte header");
    const std::uint32_t block_size = (std::uint32_t(hdr[6]) << 8) | hdr[7];
    if (block_size == 0) return fail("memo file declares block size 0");

    // 3. Block header, bounds-checked against the file.
    const std::uint64_t off = block * block_size;
    if (off + 8 > static_cast<std::uint64_t>(fsize))
        return fail("block " + std::to_string(block) + " past end of memo file");
    unsigned char bh[8]{};
    in.seekg(static_cast<std::streamoff>(off));
    if (!in.read(reinterpret_cast<char*>(bh), 8))
        return fail("cannot read block " + std::to_string(block));
    const std::uint32_t type = be32(bh);
    const std::uint32_t len  = be32(bh + 4);
    if (off + 8 + len > static_cast<std::uint64_t>(fsize))
        return fail("block " + std::to_string(block) + " claims " +
                    std::to_string(len) + " bytes, file has " +
                    std::to_string(static_cast<std::uint64_t>(fsize) - off - 8));

    // 4. Block type must match the field (ruling G-f taken as REFUSE).
    const int want = expected_block_type(field_type);
    if (want < 0) return fail("field type is not M, W, G or P");
    if (type != static_cast<std::uint32_t>(want))
        return fail("block " + std::to_string(block) + " has type " +
                    std::to_string(type) + ", field expects " +
                    std::to_string(want));

    MemoRead r;
    r.status = ReadStatus::Ok;
    r.block_type = type;
    r.bytes.resize(len);
    if (len && !in.read(r.bytes.data(), static_cast<std::streamsize>(len)))
        return fail("short read in block " + std::to_string(block));
    return r;
}

std::uint8_t table_language_driver(const std::string& dbf_path)
{
    std::ifstream in(dbf_path, std::ios::binary);
    unsigned char h[32]{};
    if (!in || !in.read(reinterpret_cast<char*>(h), 32)) return 0;
    return h[29];
}

namespace {
// cp1252 0x80-0x9F; 0 marks the five undefined bytes. 0xA0-0xFF are Latin-1.
const std::uint16_t kCp1252High[32] = {
    0x20AC, 0,      0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021,
    0x02C6, 0x2030, 0x0160, 0x2039, 0x0152, 0,      0x017D, 0,
    0,      0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014,
    0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0,      0x017E, 0x0178,
};
void put_utf8(std::string& out, std::uint32_t cp) {
    if (cp < 0x80) { out.push_back(char(cp)); }
    else if (cp < 0x800) { out.push_back(char(0xC0 | (cp >> 6))); out.push_back(char(0x80 | (cp & 0x3F))); }
    else { out.push_back(char(0xE0 | (cp >> 12))); out.push_back(char(0x80 | ((cp >> 6) & 0x3F)));
           out.push_back(char(0x80 | (cp & 0x3F))); }
}
} // namespace

bool text_to_utf8(const std::string& bytes, std::uint8_t language_driver,
                  std::string& out, std::string& err)
{
    out.clear();
    out.reserve(bytes.size());
    for (std::size_t i = 0; i < bytes.size(); ++i) {
        const auto b = static_cast<unsigned char>(bytes[i]);
        if (b < 0x80) { out.push_back(char(b)); continue; }
        if (language_driver != 0x03) {
            err = "non-ASCII memo text under language driver " +
                  std::to_string(language_driver) + " (only 0x03 cp1252 is decoded)";
            return false;
        }
        const std::uint32_t cp = b >= 0xA0 ? b : kCp1252High[b - 0x80];
        if (!cp) {
            err = "byte " + std::to_string(b) + " is undefined in cp1252";
            return false;
        }
        put_utf8(out, cp);
    }
    return true;
}

} // namespace xbase::fpt
