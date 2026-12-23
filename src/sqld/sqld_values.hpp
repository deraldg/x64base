// @dottalk.file v1
// subsystem: sqld
// layer: header
// owns: SQLSEL result columns and cells -> XWP 1.0 columns and values (XWP section 10)
// project: project.x64base.jdbc
// lane: AIF-196
// owner: member.derald
// status: experimental
// @dottalk.contract X64BASE_XWP_V1
//
// Pure functions, no I/O, so they are tested without a socket. The mapping is XWP 10.1,
// which mirrors the ODBC driver's (hand-off 4.4, D5, D7) except where 10.1 says otherwise
// (N(n,0) up to 18 digits is BIGINT; F is DECIMAL).
#pragma once

#include "xbase/code_page.hpp"
#include "xwp/xwp.hpp"

#include <cstdint>
#include <string>

namespace sqld::values {

// x64 storage letter, width and decimals of a result column, as SQLSEL reports them
// ('M' text memo, 'W' binary memo, 'G' general, ' ' or other = computed).
struct SourceType {
    char ftype = ' ';
    int flen = 0;
    int fdec = 0;
    // DQ-0243: how the column's table reads its C and V text. `computed` is an
    // expression, whose text may come from a literal and so stays when it is
    // already UTF-8, whatever the table's override says (cli/text_show.hpp).
    xbase::codepage::TablePage page{};
    bool computed = false;
};

// The ROW_DESC column for a source type. name/table are filled by the caller.
xwp::Column describe(const SourceType& t);

// True when the value goes as LONG_CHUNKs (tag 2): every non-empty M, W or G value.
bool is_long_type(char ftype);

enum class CellOutcome {
    Value,        // `cell` holds tag 1 (or tag 2 for long types)
    Null,         // tag 0
    BlankDate,    // blank D or T under blank_as_null=0 -> ERROR 22007
    BlankLogical, // blank L under blank_as_null=0 -> ERROR 22018
    BlankAsNull,  // blank D/T/L under blank_as_null=1 -> tag 0 plus NOTICE 01000
    Bad           // the stored text is not a valid value of its type -> ERROR 22018 / 22007
};

// One stored cell (SQLSEL's native text, already memo-decoded) to an XWP cell for the
// column's jdbc_type. `present` is false for any SQL NULL kind.
CellOutcome convert(const SourceType& t, const xwp::Column& col, bool present,
                    const std::string& native, bool blank_as_null, xwp::Cell& cell);

// XWP 10.4 canonical decimal text at `scale` digits from an engine number ("  12.5",
// "-0.00", "7"). False when the text is not a number.
bool canonical_decimal(const std::string& native, int scale, std::string& out);

// Stored C or V bytes to UTF-8 by the one reading rule (xbase/code_page.hpp): the
// table decides, never the OS, so a client sees the same text whichever OS serves it.
std::string shown_text(const SourceType& t, std::string bytes);

// Days from 1970-01-01 for a proleptic Gregorian date. False when not a calendar date.
bool days_from_civil(int y, int m, int d, std::int32_t& out);

}  // namespace sqld::values
