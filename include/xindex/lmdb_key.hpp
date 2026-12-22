// @dottalk.file v1
// subsystem: xindex
// layer: header
// owns:
// project: project.x64base.runtime
// lane: AIF-177
// owner: member.derald
// status: supported
#pragma once

// THE BYTES OF AN LMDB-BACKED CDX KEY (owner "priorty fix cli index bug",
// 2026-12-06).
//
// LMDB orders keys by comparing bytes. Until this header every builder stored a
// field's get() text, trimmed and padded on the RIGHT, so a numeric tag ordered
// as text: 40, 10, 30, 5 went -3, 10, 100, 2.5, 30, 40, 5. Measured on every
// numeric type (N with and without decimals, F, I, B, Y); CNX and native CDX
// compare parsed numbers and were never affected.
//
// ONE BUILDER, used by every place that stores or probes LMDB key bytes:
// BUILDLMDB, CdxBackend::rebuild, IndexManager's seam keys (per-row
// maintenance, ordered stepping, the SQLSEL join probe) and SEEK's keyed fast
// path. If they disagree, a rebuilt tag and an edited one order differently.
//
// CHARACTER and every other type (D, L, ...): unchanged. C is upper-cased; all
// are cut or padded with spaces to the field length.
//
// DATETIME (T): 8 bytes in time order, built by datetime_key.hpp. See KEY_FORMAT
// 4 below.
//
// NUMERIC (N, F, I, B, Y): a fixed-length decimal form whose byte order is the
// numeric order, built from the decimal TEXT, so there is no floating-point
// rounding and N of any width keys exactly (up to kMantissaDigits significant
// digits):
//
//   byte 0      sign class: '0' negative, '1' zero, '2' positive
//   byte 1      decimal exponent + 128 (the value is 0.d1d2d3... x 10^exp);
//               complemented (255 - it) for a negative
//   bytes 2..   significant digits, padded with '0' to kMantissaDigits;
//               each complemented ('9' - d, padding '9') for a negative
//
// so a larger negative magnitude sorts lower, and 30, 30.0 and 30.00 are the
// same key. A blank or unparseable cell is all spaces, below every value: the
// rule CNX already follows (owner card 2026-11-30, option A: NULL, then blank,
// then values). The null class byte of a nullable field (null_key.hpp) goes in
// front of this, unchanged.
//
// FORMAT STAMP. A numeric tag built before this holds text keys that cannot be
// told from these by their bytes ('1', '2', '0' start both), so BUILDLMDB
// records KEY_FORMAT=2 in the container's .meta sidecar and openCdx refuses an
// unstamped container that has a numeric tag (cdx_meta.hpp).
//
// KEY_FORMAT 3 (AIF-186, owner "yes" 2026-12-09): THE RECORD NUMBER IS
// BIG-ENDIAN. Every stored key is the base key followed by the 8-byte record
// number, and LMDB compares bytes left to right, so the record number is a tie
// breaker. Stored little-endian (formats 1 and 2) it broke ties by its LOW byte:
// measured on a 300-row table with one key value, GO TOP landed on 256, then 1,
// then 257, then 2, and GO BOTTOM on 255. Big-endian bytes compare in numeric
// order, so equal keys come back in record order -- on every CPU, because the
// bytes are built with shifts, never copied from a host integer. The stored
// VALUE (the same record number) uses the same encoding, so a DUPSORT tag's
// duplicates order the same way. A container below format 3 with any built tag
// is refused until BUILDLMDB rebuilds it.
//
// KEY_FORMAT 4 (DQ-0250 step 2, ruling MS-e, 2026-12-22 PT): T KEYS IN TIME
// ORDER. A T tag used to hold the value's text cut to 8 characters, the date
// alone. Only containers of a table WITH a T field are stamped 4
// (cdx_meta.hpp key_format_for); every other container stays at 3 and needs no
// rebuild. openCdx refuses a container below 4 only when it holds a built tag
// on a T field.
//
// LMDB_HOST. The key bytes above are portable; LMDB's own file (data.mdb) is
// not -- its page format is the host's byte order and word size. BUILDLMDB
// stamps host_stamp() into the sidecar, and openCdx refuses an env stamped by a
// different kind of machine with a message to rebuild, rather than letting
// LMDB fail with "not an LMDB file" (ruling M-d: containers are platform-local,
// rebuilt on the target, never converted).

#include "xindex/datetime_key.hpp"
#include "xindex/key_common.hpp"

#include <cctype>
#include <cstddef>
#include <cstdint>
#include <string>

namespace xindex::lmdbkey {

inline constexpr std::size_t kMantissaDigits = 32;
inline constexpr std::size_t kNumericKeyLen  = 2 + kMantissaDigits;
inline constexpr std::uint32_t kKeyFormat    = 3;   // the .meta KEY_FORMAT value
inline constexpr std::uint32_t kDatetimeKeyFormat = 4;  // the same, for a table with a T field
inline constexpr std::size_t   kRecnoLen     = 8;   // the record-number suffix and value

// The record number as stored in an LMDB key suffix and value: 8 bytes,
// BIG-endian, so byte order is numeric order (KEY_FORMAT 3).
inline void encode_recno(std::uint64_t v, unsigned char out[kRecnoLen]) noexcept
{
    for (std::size_t i = 0; i < kRecnoLen; ++i)
        out[i] = static_cast<unsigned char>(v >> (8 * (kRecnoLen - 1 - i)));
}

inline bool decode_recno(const void* p, std::size_t n, std::uint64_t& out) noexcept
{
    if (!p || n < kRecnoLen) return false;
    const auto* b = static_cast<const unsigned char*>(p);
    std::uint64_t v = 0;
    for (std::size_t i = 0; i < kRecnoLen; ++i) v = (v << 8) | b[i];
    out = v;
    return true;
}

// The kind of machine an LMDB env file belongs to: byte order and pointer width
// ("le64", "be64", ...). Written as LMDB_HOST in the container's sidecar.
inline std::string host_stamp()
{
    const std::uint16_t probe = 1;
    const bool little = *reinterpret_cast<const unsigned char*>(&probe) == 1;
    return std::string(little ? "le" : "be") + std::to_string(sizeof(void*) * 8);
}

inline bool is_numeric_type(char t) noexcept
{
    switch (std::toupper(static_cast<unsigned char>(t))) {
        case 'N': case 'F': case 'I': case 'B': case 'Y': return true;
        default: return false;
    }
}

// The length of a base key (without the null class byte) for a field.
inline std::size_t base_key_length(char type, std::size_t field_length) noexcept
{
    if (is_numeric_type(type)) return kNumericKeyLen;
    return dtkey::is_datetime_type(type) ? dtkey::kKeyLen : field_length;
}

// Parses decimal text: optional sign, digits, optional point and digits,
// optional exponent. On success `digits` holds the significant digits without
// leading or trailing zeros (empty for zero) and the value is
// 0.<digits> x 10^exp10.
inline bool parse_decimal(const std::string& raw, bool& negative, std::string& digits, int& exp10)
{
    std::size_t i = 0, n = raw.size();
    while (i < n && std::isspace(static_cast<unsigned char>(raw[i]))) ++i;
    while (n > i && std::isspace(static_cast<unsigned char>(raw[n - 1]))) --n;
    if (i >= n) return false;

    negative = false;
    if (raw[i] == '+' || raw[i] == '-') { negative = (raw[i] == '-'); ++i; }

    std::string all;
    long point = -1;
    bool any_digit = false;
    for (; i < n; ++i) {
        const char c = raw[i];
        if (c >= '0' && c <= '9') { all.push_back(c); any_digit = true; }
        else if (c == '.' && point < 0) point = static_cast<long>(all.size());
        else break;
    }
    if (!any_digit) return false;
    if (point < 0) point = static_cast<long>(all.size());

    long exp_extra = 0;
    if (i < n && (raw[i] == 'e' || raw[i] == 'E')) {
        ++i;
        bool eneg = false;
        if (i < n && (raw[i] == '+' || raw[i] == '-')) { eneg = (raw[i] == '-'); ++i; }
        bool edig = false;
        for (; i < n && raw[i] >= '0' && raw[i] <= '9'; ++i) {
            edig = true;
            if (exp_extra < 100000) exp_extra = exp_extra * 10 + (raw[i] - '0');
        }
        if (!edig) return false;
        if (eneg) exp_extra = -exp_extra;
    }
    if (i != n) return false;

    std::size_t lead = 0;
    while (lead < all.size() && all[lead] == '0') ++lead;
    if (lead == all.size()) { digits.clear(); exp10 = 0; negative = false; return true; }

    std::size_t end = all.size();
    while (end > lead && all[end - 1] == '0') --end;

    digits = all.substr(lead, end - lead);
    const long e = point - static_cast<long>(lead) + exp_extra;
    exp10 = static_cast<int>(e < -127 ? -127 : (e > 126 ? 126 : e));
    return true;
}

// Binary numeric fields (I, B, Y) have no blank: their bytes always hold a
// number, and get() of a just-appended row reads "" where the same row reads
// 0 once any REPLACE rewrites it. Keying that blank as zero keeps the key a
// later REPLACE erases the same key APPEND inserted (measured 2026-12-06: a Y
// tag kept a stale blank entry beside the row's real key, before this fix too).
inline bool blank_is_zero_type(char t) noexcept
{
    switch (std::toupper(static_cast<unsigned char>(t))) {
        case 'I': case 'B': case 'Y': return true;
        default: return false;
    }
}

// The numeric key for a cell's text. Blank or unparseable: all spaces, or the
// zero key when blank_is_zero.
inline std::string numeric_key(const std::string& raw, bool blank_is_zero = false)
{
    bool neg = false;
    std::string digits;
    int exp10 = 0;
    if (!parse_decimal(raw, neg, digits, exp10)) {
        bool blank = true;
        for (char c : raw) if (!std::isspace(static_cast<unsigned char>(c))) { blank = false; break; }
        if (!(blank && blank_is_zero)) return std::string(kNumericKeyLen, ' ');
        digits.clear();
    }

    std::string out;
    out.reserve(kNumericKeyLen);
    if (digits.empty()) {
        out.push_back('1');
        out.push_back(static_cast<char>(128));
        out.append(kMantissaDigits, '0');
        return out;
    }

    if (digits.size() > kMantissaDigits) digits.resize(kMantissaDigits);
    digits.append(kMantissaDigits - digits.size(), '0');

    const int eb = exp10 + 128;
    if (!neg) {
        out.push_back('2');
        out.push_back(static_cast<char>(static_cast<unsigned char>(eb)));
        out += digits;
    } else {
        out.push_back('0');
        out.push_back(static_cast<char>(static_cast<unsigned char>(255 - eb)));
        for (char d : digits) out.push_back(static_cast<char>('9' - (d - '0')));
    }
    return out;
}

// Reads a numeric key back as plain decimal text, for LMDB DUMP and SCAN.
// Returns false for bytes that are not a numeric key.
inline bool numeric_key_text(const std::string& key, std::string& out)
{
    out.clear();
    if (key.size() < kNumericKeyLen) return false;
    const char cls = key[0];
    if (cls == ' ') return true;   // blank
    if (cls == '1') { out = "0"; return true; }
    if (cls != '0' && cls != '2') return false;

    const bool neg = (cls == '0');
    const int eb = static_cast<unsigned char>(key[1]);
    const int exp10 = (neg ? 255 - eb : eb) - 128;
    std::string d;
    for (std::size_t i = 2; i < kNumericKeyLen; ++i) {
        const char c = key[i];
        if (c < '0' || c > '9') return false;
        d.push_back(neg ? static_cast<char>('9' - (c - '0')) : c);
    }
    while (!d.empty() && d.back() == '0') d.pop_back();
    if (d.empty()) return false;

    std::string s;
    if (exp10 <= 0) {
        s = "0." + std::string(static_cast<std::size_t>(-exp10), '0') + d;
    } else if (static_cast<std::size_t>(exp10) >= d.size()) {
        s = d + std::string(static_cast<std::size_t>(exp10) - d.size(), '0');
    } else {
        s = d.substr(0, static_cast<std::size_t>(exp10)) + "." + d.substr(static_cast<std::size_t>(exp10));
    }
    out = neg ? "-" + s : s;
    return true;
}

// The base key (no null class byte) for a field value as get() reads it.
inline std::string base_key_text(char type, std::size_t field_length, const std::string& raw)
{
    if (is_numeric_type(type)) return numeric_key(raw, blank_is_zero_type(type));
    if (dtkey::is_datetime_type(type)) return dtkey::key(raw);
    std::string s = raw;
    if (type == 'C' || type == 'c') {
        for (char& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    }
    if (s.size() > field_length) s.resize(field_length);
    if (s.size() < field_length) s.append(field_length - s.size(), ' ');
    return s;
}

inline Key base_key(char type, std::size_t field_length, const std::string& raw)
{
    const std::string s = base_key_text(type, field_length, raw);
    return Key(s.begin(), s.end());
}

} // namespace xindex::lmdbkey
