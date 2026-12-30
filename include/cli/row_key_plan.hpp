// @dottalk.file v1
// subsystem: cli
// layer: header
// owns: the keys a new row is given (declared PRIMARY / registered unique, SID), reported back as generated keys (XWP 1.3)
// project: project.x64base.runtime
// lane: AIF-177
// owner: member.derald
// status: supported

#pragma once

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace xbase { class DbArea; }

namespace dottalk::rowkeys {

// The keys the file mints for the new, blank row `A` is on, as (field,
// value) pairs: each declared PRIMARY or registered unique field that is
// blank, and a blank SID, each the column's highest value plus one. Planned
// and not set; the buffer is re-read before return. `trace` prints the
// [APPEND TRACE] lines APPEND has always printed.
std::vector<std::pair<int, std::string>> plan_new_row_keys(xbase::DbArea& A, bool trace);

// The names of the fields an append numbers when it finds them blank: the
// one-field PRIMARY key (ruling K-h: only the identity key mints; every
// registered unique field with DOTTALK_UNIQUE_MINT=1), a VFP field declared
// AUTOINC, and SID (by name, DQ-0261). Upper case.
std::vector<std::string> minted_field_names(xbase::DbArea& A);

// AUTOINC plan, x64 step (2026-12-25 PT): a path that writes a one-field
// PRIMARY key number it did not draw from plan_new_row_keys (APPEND n and
// COMMIT count forward from the first row) reports the number here, and the
// x64 header counter is raised past it. The same for a VFP AUTOINC field and
// the counter in its descriptor. Does nothing for other fields, or a table
// whose counter is not in use yet.
void identity_written(xbase::DbArea& A, int field1, long long value);

// True when the table has a field with a counter: an x64 one-field PRIMARY key
// or an AUTOINC field.
bool has_counter(xbase::DbArea& A);

// False, with the reason, when a counter of the table cannot be read and written.
// Call it with the table lock held and BEFORE the row is added: a row whose
// number could not be stored would leave a number to be handed out twice.
bool counter_ready(xbase::DbArea& A, std::string& why);

// False, with the reason, when the numbers for `rows` new rows no longer fit
// in `field1`. Until 2026-12-30 such a number was cut to the field's width, so
// an N(1) key held 1 again after 9. Always true for a field with no counter.
bool numbers_fit(xbase::DbArea& A, int field1, std::uint64_t rows, std::string& why);

// For a path that appends one row itself (legacy INSERT): give the current new
// row its numbers -- the x64 one-field key and a VFP AUTOINC field, where
// blank. Nothing by the name SID. The caller holds the table lock, calls
// this BEFORE it sets any value (drawing a number reloads the record buffer),
// and writes the row.
void number_current_row(xbase::DbArea& A);

// How far apart the numbers of this field are: the STEP of a VFP AUTOINC
// field, 1 for every other field. For a path that counts keys forward.
long long identity_step(xbase::DbArea& A, int field1);

// One more than the highest number the field holds, deleted rows included,
// and at least 1: where a counter declared now starts (ruling A-c).
long long identity_first_free(xbase::DbArea& A, int field1);

// The number the next row's one-field PRIMARY key (or VFP AUTOINC field) would get, read and not
// taken: the counter does not move. For a check that runs before COMMIT
// appends (a child staged with its new parent, AIF-184 FK2).
long long identity_peek(xbase::DbArea& A, int field1);

// Before PACK or ZAP removes rows: raise the counter past every number the
// table holds, deleted rows included, and put it in use. The rewrite copies
// the header block, so the numbers of removed rows are never handed out again.
void identity_secure(xbase::DbArea& A);

// AIF-196 XWP 1.3 (owner choice 2026-12-17 PT, "Server returns the new key"):
// what COMMIT minted, read back by a caller that asked. JDBC getGeneratedKeys
// and ODBC's SQL_DESC_AUTO_UNIQUE_VALUE readers need the key a new row was
// given, and only COMMIT knows it (a staged insert has none yet; table_commit_core
// apply_one_recno mints it under the append fence). An OBSERVER: it writes
// nothing and changes no decision. Per thread, and off unless armed, so the
// CLI and the ODBC driver pay one flag test per appended row.
struct MintedRow {
    std::string table;                                      // the area's logical name
    std::uint64_t recno = 0;                                // where the row landed
    std::vector<std::pair<std::string, std::string>> keys;  // field name -> minted value
};
// Start recording on this thread (clears anything recorded before).
void minted_rows_arm();
// The rows appended since minted_rows_arm(), in commit order; stops recording.
std::vector<MintedRow> minted_rows_take();
// Called by COMMIT for each appended row; does nothing unless armed.
void minted_rows_note(MintedRow row);
bool minted_rows_armed() noexcept;

// DQ-0261 (owner card "Warn now, stop later", 2026-12-22 PT): a blank field
// that is numbered only because it is NAMED SID -- no PRIMARY or UNIQUE
// declaration asked for it -- is reported once per table per process, through
// this sink. With no sink installed (the ODBC driver, the GUI, the tests) the
// numbering is silent, as before. The CLI installs one in main(). Numbering by
// name ends once the IDENTITY mark exists (composite keys plan, K1/K3).
using NoticeSink = void (*)(const std::string& line);
void set_notice_sink(NoticeSink sink) noexcept;

} // namespace dottalk::rowkeys
