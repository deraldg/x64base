// @dottalk.file v1
// subsystem: xbase
// layer: core
// owns: the VFP autoincrement mark and counter in the field descriptor (read, declare, clear, advance, carry)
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
// All of it is patched in place at its own offset, never through a rewrite of
// the header, so nothing else in the header moves.

#include "xbase.hpp"
#include "xbase_vfp.hpp"
#include "xbase_64.hpp"
#include "foxpro_header.hpp"
#include "xbase/autoinc_hooks.hpp"
#include "xbase/byte_order.hpp"

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <string>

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

bool is_classic_version(std::uint8_t v) { return v != DBF_VERSION_64 && !is_vfp_version(v); }

bool same_name(const std::string& a, const std::string& b)
{
    if (a.size() != b.size()) return false;
    for (std::size_t i = 0; i < a.size(); ++i)
        if (std::toupper(static_cast<unsigned char>(a[i])) != std::toupper(static_cast<unsigned char>(b[i]))) return false;
    return true;
}

bool classic_can_number(const FieldDef& f)
{
    return std::toupper(static_cast<unsigned char>(f.type)) == 'N' && f.decimals == 0;
}

long long classic_highest(const FieldDef& f)
{
    long long v = 0;
    for (int i = 0; i < std::min<int>(f.length, 18); ++i) v = v * 10 + 9;
    return v;
}

} // namespace

bool DbArea::isAutoIncField(int field1) const noexcept
{
    if (is_classic_version(_dbf_version_byte)) return field1 >= 1 && field1 == catalog_autoinc_();
    return is_vfp_version(_dbf_version_byte) && field1 >= 1 &&
           static_cast<std::size_t>(field1) <= _fields.size() &&
           static_cast<std::size_t>(field1) <= _extras.size() &&
           _extras[static_cast<std::size_t>(field1 - 1)].autoincrement;
}

// The classic half: one look into the key catalog per open (or refresh).
int DbArea::catalog_autoinc_() const noexcept
{
    if (_catalog_autoinc >= 0) return _catalog_autoinc;
    if (!isOpen()) return 0;
    _catalog_autoinc = 0;
    try {
        autoinc_hooks::Counter c;
        if (autoinc_hooks::find(*this, c)) {
            for (std::size_t i = 0; i < _fields.size(); ++i)
                if (same_name(_fields[i].name, c.field) && classic_can_number(_fields[i]))
                    _catalog_autoinc = static_cast<int>(i) + 1;
        }
    } catch (...) {}
    return _catalog_autoinc;
}

bool DbArea::hasAutoIncField() const noexcept
{
    if (is_classic_version(_dbf_version_byte)) return catalog_autoinc_() > 0;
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
        autoinc_hooks::Counter c;
        if (!autoinc_hooks::find(*this, c) ||
            !same_name(_fields[static_cast<std::size_t>(field1 - 1)].name, c.field)) return false;
        next = c.next;
        step = c.step;
        return true;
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
    if (is_classic_version(_dbf_version_byte))
        return !_read_only && isAutoIncField(field1) && autoinc_hooks::store(*this, next);
    if (_read_only || !isAutoIncField(field1) || next > kMaxNext ||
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

bool DbArea::setAutoIncDurable(int field1, long long next, int step, std::string* err)
{
    if (err) err->clear();
    if (!isOpen()) { say(err, "no table is open"); return false; }
    if (_read_only) { say(err, "table is read-only"); return false; }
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
        autoinc_hooks::Counter c;
        for (const char ch : f.name) c.field.push_back(static_cast<char>(std::toupper(static_cast<unsigned char>(ch))));
        c.next = next;
        c.step = step;
        if (!autoinc_hooks::declare(*this, c, err)) return false;
        _catalog_autoinc = field1;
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
    if (_read_only) { say(err, "table is read-only"); return false; }
    if (is_classic_version(_dbf_version_byte)) {
        if (!autoinc_hooks::retire(filename(), err)) return false;
        _catalog_autoinc = 0;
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
