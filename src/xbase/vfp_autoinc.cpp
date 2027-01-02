// @dottalk.file v1
// subsystem: xbase
// layer: core
// owns: the VFP and classic autoincrement mark and counter in the field descriptor (read, declare, clear, advance, carry)
// project: project.x64base.runtime
// lane:
// owner: member.derald
// status: supported

// src/xbase/vfp_autoinc.cpp
//
// AUTOINC plan, step A2 (owner 2026-12-25 PT, rulings A-a..A-e). A VFP table
// keeps autoincrement in the field descriptor itself: flags 0x0C at byte 18,
// the NEXT number at 19-22, the STEP at 23. Measured on tables Visual FoxPro 9
// wrote (2026-12-30):
//   - a new row takes NEXT, and NEXT then moves by STEP;
//   - the version byte is 0x31, or 0x32 when the table also has a V/Q field;
//   - only an I field may carry the mark, and never one that allows NULL;
//   - a table may carry it on more than one field;
//   - "Field ID is read-only": VFP refuses a value written to the field.
// Step A3: a dBASE or FoxPro 2.6 table has no such thing of its own, so ours is
// in spare bytes of the same descriptor (kClassicAt below).
// All of it is patched in place at its own offset, never through a rewrite of
// the header, so nothing else in the header moves.

#include "xbase.hpp"
#include "xbase_vfp.hpp"
#include "xbase_64.hpp"
#include "foxpro_header.hpp"
#include "xbase/byte_order.hpp"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <string>
#include <vector>

namespace xbase {
namespace {

constexpr std::uint8_t kAutoIncFlags = 0x0C;
constexpr long long kMaxNext = std::numeric_limits<std::int32_t>::max();

bool is_vfp_version(std::uint8_t v) noexcept
{
    return v == foxpro_header::VER_VFP_BASE || v == foxpro_header::VER_VFP_AUTOINC ||
           v == foxpro_header::VER_VFP_VARCHAR;
}

// The descriptor of field `field1`. The user fields come first in the file
// (the only field ever taken out of fields() is the trailing _NullFlags), so
// the field number is the descriptor number.
std::streamoff descriptor_at(int field1)
{
    return static_cast<std::streamoff>(sizeof(VfpHeader)) +
           static_cast<std::streamoff>(field1 - 1) * static_cast<std::streamoff>(sizeof(VfpField));
}

bool put_bytes(std::iostream& io, std::streamoff at, const unsigned char* b, std::size_t n)
{
    io.clear();
    io.seekp(at, std::ios::beg);
    io.write(reinterpret_cast<const char*>(b), static_cast<std::streamsize>(n));
    io.flush();
    const bool ok = static_cast<bool>(io);
    io.clear();
    return ok;
}

bool get_bytes(std::iostream& io, std::streamoff at, unsigned char* b, std::size_t n)
{
    io.clear();
    io.seekg(at, std::ios::beg);
    io.read(reinterpret_cast<char*>(b), static_cast<std::streamsize>(n));
    const bool ok = static_cast<bool>(io);
    io.clear();
    return ok;
}

void say(std::string* err, const char* text) { if (err) *err = text; }

// dBASE III to IV and FoxPro 2.x: 32-byte field descriptors. Not dBASE II (0x02) or 7 (0x04).
bool is_classic_version(std::uint8_t v) { return v != DBF_VERSION_64 && v != 0x02 && v != 0x04 && !is_vfp_version(v); }

// Where a classic table keeps its counter: bytes 24..30 of the field's
// descriptor, which dBASE and FoxPro 2.x leave alone (VFP's own place, 18..23,
// holds dBASE III's multi-user bytes, so it is not used here).
//   24  the mark 0x0C, as in VFP   25  step   26..29  next (little endian)
//   30  a check over 24..29, so stray bytes of an old program are no counter
// Another program's structure change may write zeros there; the table then has
// no AUTOINC field until it is declared again.
constexpr std::streamoff kClassicAt = 24;
constexpr std::size_t kClassicSize = 7;
constexpr long long kClassicMaxNext = 0xFFFFFFFFLL;

unsigned char classic_check(const unsigned char* b)
{
    unsigned char x = 0xA5;
    for (std::size_t i = 0; i + 1 < kClassicSize; ++i) x = static_cast<unsigned char>((x << 1 | x >> 7) ^ b[i]);
    return x;
}

void classic_pack(unsigned char* b, long long next, int step)
{
    b[0] = 0x0C;
    b[1] = static_cast<unsigned char>(step);
    le::store_u32(b + 2, static_cast<std::uint32_t>(next));
    b[6] = classic_check(b);
}

bool classic_unpack(const unsigned char* b, long long& next, int& step)
{
    if (b[0] != 0x0C || b[1] == 0 || b[6] != classic_check(b)) return false;
    next = static_cast<long long>(le::load_u32(b + 2));
    step = b[1];
    return next >= 1;
}

bool classic_can_number(const FieldDef& f)
{
    return std::toupper(static_cast<unsigned char>(f.type)) == 'N' && f.decimals == 0;
}

long long classic_highest(const FieldDef& f)
{
    long long v = 0;
    for (int i = 0; i < std::min<int>(f.length, 18); ++i) v = v * 10 + 9;
    return std::min(v, kClassicMaxNext);
}

} // namespace

bool DbArea::isAutoIncField(int field1) const noexcept
{
    if (is_classic_version(_dbf_version_byte)) return field1 >= 1 && field1 == classic_autoinc_();
    return is_vfp_version(_dbf_version_byte) && field1 >= 1 &&
           static_cast<std::size_t>(field1) <= _fields.size() &&
           static_cast<std::size_t>(field1) <= _extras.size() &&
           _extras[static_cast<std::size_t>(field1 - 1)].autoincrement;
}

// The classic half: one look at the descriptors per open (or refresh).
int DbArea::classic_autoinc_() const noexcept
{
    if (_classic_autoinc >= 0) return _classic_autoinc;
    if (!isOpen()) return 0;
    _classic_autoinc = 0;
    try {
        auto& file = const_cast<DbArea*>(this)->io();
        for (std::size_t i = 0; i < _fields.size() && _classic_autoinc == 0; ++i) {
            if (!classic_can_number(_fields[i])) continue;
            const int f1 = static_cast<int>(i) + 1;
            unsigned char c[kClassicSize] = {};
            long long next = 0;
            int step = 0;
            if (!get_bytes(file, descriptor_at(f1) + kClassicAt, c, sizeof(c))) {
                _classic_autoinc = -1;   // ask again next time
                return _classic_autoinc_known;
            }
            if (classic_unpack(c, next, step)) _classic_autoinc = f1;
        }
    } catch (...) { _classic_autoinc = -1; return _classic_autoinc_known; }
    return _classic_autoinc_known = _classic_autoinc;
}

bool DbArea::hasAutoIncField() const noexcept
{
    if (is_classic_version(_dbf_version_byte)) return classic_autoinc_() > 0;
    for (std::size_t i = 0; i < _extras.size(); ++i)
        if (isAutoIncField(static_cast<int>(i) + 1)) return true;
    return false;
}

bool DbArea::readAutoInc(int field1, long long& next, int& step)
{
    next = 0;
    step = 0;
    if (!isAutoIncField(field1)) return false;
    if (is_classic_version(_dbf_version_byte)) {
        unsigned char c[kClassicSize] = {};
        return get_bytes(io(), descriptor_at(field1) + kClassicAt, c, sizeof(c)) && classic_unpack(c, next, step);
    }
    unsigned char b[5] = {};
    if (!get_bytes(io(), descriptor_at(field1) +
                             static_cast<std::streamoff>(offsetof(VfpField, autoinc_next)), b, sizeof(b)))
        return false;
    // The field is a signed 32-bit integer, and so is the counter.
    next = static_cast<std::int32_t>(le::load_u32(b));
    step = b[4] == 0 ? 1 : static_cast<int>(b[4]);
    return true;
}

bool DbArea::storeAutoIncNext(int field1, long long next)
{
    if (is_classic_version(_dbf_version_byte)) {
        long long had = 0;
        int step = 1;
        if (!mayWriteNow() || next < 1 || next > kClassicMaxNext || !readAutoInc(field1, had, step)) return false;
        unsigned char c[kClassicSize];
        classic_pack(c, next, step);
        return put_bytes(io(), descriptor_at(field1) + kClassicAt, c, sizeof(c));
    }
    if (!mayWriteNow() || !isAutoIncField(field1) || next > kMaxNext ||
        next < std::numeric_limits<std::int32_t>::min())
        return false;
    unsigned char b[4];
    le::store_u32(b, static_cast<std::uint32_t>(static_cast<std::int32_t>(next)));
    if (!put_bytes(io(), descriptor_at(field1) +
                             static_cast<std::streamoff>(offsetof(VfpField, autoinc_next)), b, sizeof(b)))
        return false;
    _extras[static_cast<std::size_t>(field1 - 1)].next_autoinc = le::load_u32(b);
    return true;
}

long long DbArea::highestAutoInc(int field1, std::uint64_t upto)
{
    constexpr long long kNone = std::numeric_limits<long long>::min();
    if (!isAutoIncField(field1)) return kNone;
    upto = std::min(upto, recCount64());
    // Fewer rows than were read: PACK or ZAP, here or in another program.
    if (_autoinc_seen.field1 != field1 || _autoinc_seen.rows > upto) _autoinc_seen = AutoIncSeen{field1, 0, kNone};

    std::size_t at = 1;   // the deletion mark
    for (int i = 0; i + 1 < field1; ++i) at += _fields[static_cast<std::size_t>(i)].length;
    const FieldDef& f = _fields[static_cast<std::size_t>(field1 - 1)];
    const bool binary = std::toupper(static_cast<unsigned char>(f.type)) == 'I';

    std::vector<char> block;
    while (_autoinc_seen.rows < upto) {
        const std::uint64_t left = upto - _autoinc_seen.rows;
        const std::size_t ask = static_cast<std::size_t>(std::min<std::uint64_t>(left, 4096));
        const std::size_t got = readRecordBlock(_autoinc_seen.rows + 1, ask, block);
        if (got == 0) break;   // the count promises more than the file holds
        const std::size_t len = block.size() / got;
        if (at + f.length > len) break;
        for (std::size_t r = 0; r < got; ++r) {
            const char* p = block.data() + r * len + at;
            long long n = 0;
            if (binary) {
                n = static_cast<std::int32_t>(le::load_u32(reinterpret_cast<const unsigned char*>(p)));
            } else {
                const char* end = p + f.length;
                while (p < end && *p == ' ') ++p;
                if (std::from_chars(p, end, n).ec != std::errc{}) continue;   // blank, or no number
            }
            _autoinc_seen.highest = std::max(_autoinc_seen.highest, n);
        }
        _autoinc_seen.rows += got;
    }
    return _autoinc_seen.highest;
}

bool DbArea::setAutoIncDurable(int field1, long long next, int step, std::string* err)
{
    if (err) err->clear();
    if (!isOpen()) { say(err, "no table is open"); return false; }
    if (!mayWriteNow()) { say(err, readOnlyReason()); return false; }
    if (is_classic_version(_dbf_version_byte)) {
        if (field1 < 1 || static_cast<std::size_t>(field1) > _fields.size()) {
            say(err, "field index is out of range");
            return false;
        }
        const auto& f = _fields[static_cast<std::size_t>(field1 - 1)];
        if (!classic_can_number(f)) {
            say(err, "an autoincrement field in this table format must be numeric (N) without decimals");
            return false;
        }
        if (next < 1 || next > classic_highest(f)) {
            if (err) *err = "the next number must be 1 to " + std::to_string(classic_highest(f));
            return false;
        }
        if (step < 1 || step > 255) { say(err, "the step must be 1 to 255"); return false; }
        const int had = classic_autoinc_();
        if (had > 0 && had != field1) {
            say(err, "the table already has an autoincrement field");
            return false;
        }
        unsigned char c[kClassicSize];
        classic_pack(c, next, step);
        if (!put_bytes(io(), descriptor_at(field1) + kClassicAt, c, sizeof(c))) {
            say(err, "the autoincrement mark did not reach the file");
            return false;
        }
        _classic_autoinc = field1;
        return true;
    }
    if (!is_vfp_version(_dbf_version_byte)) {
        say(err, "only a VFP table keeps an autoincrement counter in its field descriptor");
        return false;
    }
    if (field1 < 1 || static_cast<std::size_t>(field1) > _fields.size() || _extras.size() != _fields.size()) {
        say(err, "field index is out of range");
        return false;
    }
    const auto& f = _fields[static_cast<std::size_t>(field1 - 1)];
    if (std::toupper(static_cast<unsigned char>(f.type)) != 'I' || f.length != 4) {
        say(err, "a VFP autoincrement field must be an integer (type I)");
        return false;
    }
    VfpFieldExtras& ex = _extras[static_cast<std::size_t>(field1 - 1)];
    if (ex.nullable) {
        say(err, "that field was declared NULL; an autoincrement field may not be nullable");
        return false;
    }
    if (next < 1 || next > kMaxNext) {
        say(err, "the next number must be 1 to 2147483647");
        return false;
    }
    if (step < 1 || step > 255) {
        say(err, "the step must be 1 to 255");
        return false;
    }

    // The counter, then the version byte, then the flags that make both mean
    // something: a crash part way leaves an ordinary integer field.
    unsigned char c[5];
    le::store_u32(c, static_cast<std::uint32_t>(next));
    c[4] = static_cast<unsigned char>(step);
    const std::streamoff at = descriptor_at(field1);
    const unsigned char flags = kAutoIncFlags;
    const unsigned char ver = _dbf_version_byte == foxpro_header::VER_VFP_VARCHAR
                                  ? foxpro_header::VER_VFP_VARCHAR
                                  : foxpro_header::VER_VFP_AUTOINC;
    if (!put_bytes(io(), at + static_cast<std::streamoff>(offsetof(VfpField, autoinc_next)), c, sizeof(c)) ||
        !put_bytes(io(), 0, &ver, 1) ||
        !put_bytes(io(), at + static_cast<std::streamoff>(offsetof(VfpField, flags)), &flags, 1)) {
        say(err, "the autoincrement mark did not reach the file");
        return false;
    }
    setVersionByte(ver);
    ex.autoincrement = true;
    ex.binary = false;
    ex.next_autoinc = static_cast<std::uint32_t>(next);
    ex.step_autoinc = static_cast<std::uint8_t>(step);
    return true;
}

bool DbArea::clearAutoIncDurable(int field1, std::string* err)
{
    if (err) err->clear();
    if (!isAutoIncField(field1)) { say(err, "that field is not an autoincrement field"); return false; }
    if (!mayWriteNow()) { say(err, readOnlyReason()); return false; }
    if (is_classic_version(_dbf_version_byte)) {
        const unsigned char zero[kClassicSize] = {};
        if (!put_bytes(io(), descriptor_at(field1) + kClassicAt, zero, sizeof(zero))) {
            say(err, "the change did not reach the file");
            return false;
        }
        _classic_autoinc = 0;
        return true;
    }
    const std::streamoff at = descriptor_at(field1);
    const unsigned char zero[5] = {};
    if (!put_bytes(io(), at + static_cast<std::streamoff>(offsetof(VfpField, flags)), zero, 1) ||
        !put_bytes(io(), at + static_cast<std::streamoff>(offsetof(VfpField, autoinc_next)), zero, sizeof(zero))) {
        say(err, "the change did not reach the file");
        return false;
    }
    VfpFieldExtras& ex = _extras[static_cast<std::size_t>(field1 - 1)];
    ex.autoincrement = false;
    ex.next_autoinc = 0;
    ex.step_autoinc = 0;
    if (_dbf_version_byte == foxpro_header::VER_VFP_AUTOINC && !hasAutoIncField()) {
        const unsigned char ver = foxpro_header::VER_VFP_BASE;
        if (!put_bytes(io(), 0, &ver, 1)) { say(err, "the version byte did not reach the file"); return false; }
        setVersionByte(ver);
    }
    return true;
}

} // namespace xbase
