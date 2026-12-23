// @dottalk.file v1
// subsystem: cli
// layer: header
// owns: stored text -> UTF-8 for rows on their way to a screen or a text file
// project: project.x64base.runtime
// lane: AIF-206 (DQ-0243)
// owner: member.derald
// status: experimental
//
// The rule itself is xbase/code_page.hpp. This header applies it where a value
// is shown, for the two shapes the CLI prints: a field straight from an area,
// and a cell of a TupleRow, whose column remembers the table it came from.
// Never call it on a value that will be compared or written back.
#pragma once

#include <cctype>
#include <string>
#include <utility>

#include "sqlsel/tuple_types.hpp"
#include "xbase.hpp"
#include "xbase/code_page.hpp"

namespace cli {

// A value from DbArea::get() or decodeFieldFromBuffer(). A memo field's stored
// value is a pointer, not text, so only C and V are converted.
inline std::string shown_field(const xbase::DbArea& area, int field1, std::string value)
{
    const auto& fields = area.fields();
    if (field1 < 1 || field1 > static_cast<int>(fields.size())) return value;
    const char t = fields[static_cast<std::size_t>(field1 - 1)].type;
    if (t == 'M' || t == 'm') return value;
    return xbase::codepage::field_text(area, field1, std::move(value));
}

// A TupleRow cell. An expression has no one table: its value is read in the
// page of `other_table` (a table of the same statement; empty: Windows-1252),
// and text that is already UTF-8 stays, because a literal typed in the command
// is UTF-8 whatever the tables hold. So does a memo: an x64 memo is UTF-8.
inline std::string shown_cell(const dottalk::TupleColumn& column, std::string value,
                              const std::string& other_table = {})
{
    const char t = static_cast<char>(std::toupper(static_cast<unsigned char>(column.ftype)));
    if (t != 'C' && t != 'V' && t != 'M' && t != ' ') return value;
    const dottalk::ColumnSource* from = dottalk::column_source(column.source);
    if ((!from || t == 'M') && xbase::codepage::is_utf8(value)) return value;
    const std::string& path = from ? from->path : other_table;
    const auto page = path.empty() ? xbase::codepage::TablePage{} : xbase::codepage::table_page(path);
    return xbase::codepage::to_utf8(page, std::move(value));
}

} // namespace cli
