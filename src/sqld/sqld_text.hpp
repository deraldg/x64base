// @dottalk.file v1
// subsystem: sqld
// layer: header
// owns: text above U+007F in a statement's comparisons -> the bytes the statement's tables hold
// project: project.x64base.jdbc
// lane: AIF-196
// owner: member.derald
// status: experimental
//
// XWP carries SQL as UTF-8 and the engine compares stored bytes, so NAME = 'Zo\u00eb'
// found no row in a Windows-1252 or DOS 850 table. A memo is
// UTF-8, and so may be a table with no .cpg override (xbase/code_page.hpp, rule 2), so
// both forms are asked for:
//   NAME = 'Zo\u00eb'       -> NAME IN (page bytes, UTF-8 bytes); <> and != -> NOT IN
//   NAME IN ('Zo\u00eb')    -> both forms in the list
//   NAME LIKE 'Zo%\u00eb'   -> (NAME LIKE page OR NAME LIKE UTF-8); NOT LIKE with AND
// The column list, GROUP BY and ORDER BY stay as sent: the client gets that text back.
// Anywhere else in a search ('Zo\u00eb' = NAME, <, BETWEEN, a function's argument, ||) one form has to
// do: the page's bytes, except in a Windows-1252 table without an override, where the
// UTF-8 stays as sent, because that is the stamp our own UTF-8 tables carry. A character
// the page does not have is compared as UTF-8 only.
//
// Pure: text in, text out. The ODBC driver does the same for a bound parameter
// (bind_markers, DQ-0243).
#pragma once

#include "xbase/code_page.hpp"

#include <cstddef>
#include <string>

namespace sqld::text {

// Rewrites the literals of `sql` from offset `from` on. The caller leaves out what an
// INSERT or an UPDATE's SET list stores.
std::string for_tables(const std::string& sql, const xbase::codepage::TablePage& page, std::size_t from = 0);

// The first WHERE outside quotes, or npos.
std::size_t where_at(const std::string& sql);

}  // namespace sqld::text
