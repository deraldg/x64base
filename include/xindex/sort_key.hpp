// @dottalk.file v1
// subsystem: index
// layer: header
// owns: the shared typed sort-key rules (CNX order, EDU IDX typed keys)
// project: project.x64base.runtime
// lane: XIDX-TXN-02
// owner: member.derald
// status: supported

#pragma once

// ONE SET OF ORDERING RULES, TWO USERS (2026-12-08, owner ruling "1 typed keys
// for lessons"). These were file-static in src/xindex/cnx_backend.cpp, where
// CNX's REBUILD, realtime upsert and keyed SEEK all derive and compare through
// them. The EDU IDX sort lab now orders TYPED keys by the same rules, so the
// IDXORACLE regression can demand that IDX and CNX agree row for row and the
// two cannot drift: there is no second copy to drift. Moved verbatim; only the
// names lost their file-local underscores.
//
// Header-only on purpose: xindex is a library and EDU IDX lives in the CLI,
// and an inline header is the one thing both can include without a new link
// edge.

#include "xindex/datetime_key.hpp"

#include <cctype>
#include <cstdint>
#include <string>
#include <utility>

namespace xindex::sortkey {

namespace detail {

inline std::string trim(std::string s)
{
    std::size_t b = 0;
    while (b < s.size()) {
        const unsigned char ch = static_cast<unsigned char>(s[b]);
        if (ch != ' ' && ch != '\0' && ch != '\t' && ch != '\r' && ch != '\n') break;
        ++b;
    }

    std::size_t e = s.size();
    while (e > b) {
        const unsigned char ch = static_cast<unsigned char>(s[e - 1]);
        if (ch != ' ' && ch != '\0' && ch != '\t' && ch != '\r' && ch != '\n') break;
        --e;
    }

    return s.substr(b, e - b);
}

inline std::string upper_ascii(std::string s)
{
    for (char& c : s) {
        c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    }
    return s;
}

} // namespace detail

enum class Kind {
    Character,
    Numeric,
    Date,
    DateTime,   // T: the 8-byte time-order key (datetime_key.hpp, DQ-0250)
    Other
};

inline Kind kind_for_field_type(char t)
{
    switch (std::toupper(static_cast<unsigned char>(t))) {
        case 'C': return Kind::Character;
        case 'N':
        case 'F':
        case 'B':
        case 'I':
        case 'Y': return Kind::Numeric;
        case 'D': return Kind::Date;
        case 'T': return Kind::DateTime;
        default:  return Kind::Other;
    }
}

struct Entry {
    bool is_null{false};   // AIF-169 P4: a NULL cell, lowest of all
    bool valid{false};
    std::string s_key{};
    long double n_key{0.0L};
    std::uint32_t recno{};
};

inline bool parse_numeric(const std::string& raw, long double& out)
{
    const std::string t = detail::trim(raw);
    if (t.empty()) return false;

    try {
        std::size_t pos = 0;
        const long double v = std::stold(t, &pos);
        if (pos != t.size()) return false;
        out = v;
        return true;
    } catch (...) {
        return false;
    }
}

inline bool parse_date(const std::string& raw, std::string& out)
{
    const std::string t = detail::trim(raw);
    if (t.size() != 8) return false;

    for (char c : t) {
        if (!std::isdigit(static_cast<unsigned char>(c))) return false;
    }

    out = t; // YYYYMMDD lexical order == chronological order
    return true;
}

// ---- shared key derivation: REBUILD and REALTIME must agree ----------------
//
// A CNX RUN1 payload stores 4 bytes per recno and NO keys (cnx_document.cpp:81
// builds every entry as InxEntry{"", rn}). Order therefore lives in the
// SEQUENCE of entries, and the ordering authority is the live table -- the same
// authority a rebuild uses. Realtime maintenance is only correct if it derives
// and compares keys exactly as a rebuild would, so both paths go through
// derive_sort_entry_ and sort_entry_less_. Neither keeps its own copy of the
// rules: if they drift, a REBUILD reorders differently from an in-session edit
// and every ordering proof flaps.

inline Entry derive(const std::string& raw,
                    Kind kind,
                    std::uint64_t recno,
                    bool is_null)
{
    Entry e{};
    e.recno = static_cast<std::uint32_t>(recno);

    // AIF-169 P4: NULL is its own class, ahead of every value and of every
    // blank (R3: a blank is a value). raw is "" for a NULL and would otherwise
    // land it among the blanks.
    if (is_null) {
        e.is_null = true;
        return e;
    }

    switch (kind) {
        case Kind::Numeric: {
            long double v = 0.0L;
            if (parse_numeric(raw, v)) {
                e.valid = true;
                e.n_key = v;
            }
            break;
        }

        case Kind::Date: {
            std::string t;
            if (parse_date(raw, t)) {
                e.valid = true;
                e.s_key = std::move(t);
            }
            break;
        }

        case Kind::DateTime: {
            // The stored text always reads back in time order, so this changes
            // no stored order; it makes '...12.500' and '...12.5' one probe.
            std::int32_t day = 0;
            std::uint32_t ms = 0;
            bool between = false;
            if (dtkey::parse(raw, day, ms, between)) {
                e.valid = true;
                e.s_key = dtkey::key(raw);
            }
            break;
        }

        case Kind::Character:
        case Kind::Other:
        default: {
            std::string t = detail::trim(raw);
            if (!t.empty()) {
                e.valid = true;
                e.s_key = detail::upper_ascii(std::move(t));
            }
            break;
        }
    }

    return e;
}

inline bool less(const Entry& a, const Entry& b, Kind kind)
{
    // AIF-169 P4 (owner card 2026-11-29): NULL is the lowest value -- first in
    // this ascending sequence, so last when it is walked descending. NULLs tie
    // and keep record order.
    if (a.is_null != b.is_null) return a.is_null;
    if (a.is_null) return a.recno < b.recno;

    // A blank or unparseable key comes next, ahead of every value: the same
    // place the LMDB CDX puts it, where a blank key is all spaces and spaces
    // are the lowest value bytes. Owner card 2026-11-30 (option A): every
    // backend agrees on NULL, then blank, then values.
    if (a.valid != b.valid) return !a.valid && b.valid;

    if (!a.valid && !b.valid) {
        return a.recno < b.recno;
    }

    switch (kind) {
        case Kind::Numeric:
            if (a.n_key < b.n_key) return true;
            if (a.n_key > b.n_key) return false;
            return a.recno < b.recno;

        case Kind::Date:
        case Kind::DateTime:
        case Kind::Character:
        case Kind::Other:
        default:
            if (a.s_key < b.s_key) return true;
            if (a.s_key > b.s_key) return false;
            return a.recno < b.recno;
    }
}

} // namespace xindex::sortkey
