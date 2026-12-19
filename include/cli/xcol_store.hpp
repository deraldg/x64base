// @dottalk.file v1
// subsystem: cli
// layer: header
// owns: .xcol column sidecar (columnar C1b)
// project: project.x64base.runtime
// lane: AIF-209
// owner: member.derald
// status: experimental
//
// COLUMNAR C1b (2026-12-19 PT): a rebuildable column copy of an x64 table,
// <table>.xcol beside the .dbf. The row table is always the truth (CS-c);
// deleting the .xcol loses nothing and BUILDCOL makes it again. NOTHING READS
// IT FOR ANSWERS YET -- that is C2 -- so C1b cannot change a query result.
//
// FILE LAYOUT (little-endian on every host, version 1):
//   header     128 bytes  magic "XCOL", version, the FRESHNESS STAMPS
//                         (write generation, table modified time, size,
//                         record count), a fingerprint of the field
//                         descriptors, block size, counts and offsets
//   blocks                per block of up to 8,192 rows: one deleted-flag
//                         byte per row, then per column a status byte per row
//                         (0 value, 1 NULL, 2 blank/unparsed) and the values
//   directory             per column: name, type, width, decimals, value size
//   block index           per block: first record, rows, deleted count, and
//                         per column: offset, length, NULL count, an FNV-1a
//                         checksum and a zone map (min/max key)
//   footer      24 bytes  "XCOLEND1", FNV-1a of the header, FNV-1a of every
//                         byte between the header and the footer
//
// VALUES (plain encoding only in C1b; dictionary/RLE wait for C2's numbers):
//   N, F          8-byte double, exactly what DbArea::fieldNumFromBuffer gives
//                 the FOR evaluator; status 2 when it does not parse (blank)
//   C, D, L, I,   the field's own record bytes, unchanged
//   Y, T
//   M, W, others  not in the copy (BUILDCOL skips them and says so)
//
// FRESH means every stamp matches the table now: write generation (C1a),
// modified time, size, record count and the descriptor fingerprint. A torn
// file (no footer, wrong size) reads as ABSENT, never as fresh.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace xbase { class DbArea; }

namespace cli::xcol {

constexpr std::uint32_t kBlockRows = 8192;

enum class State { Absent, Fresh, Stale };

struct Status {
    State state = State::Absent;
    std::string why;            // for Stale: which stamp differs; for Absent: why
    std::string path;
    std::uint64_t file_bytes = 0;
    std::uint64_t rows = 0;
    std::uint32_t columns = 0;
    std::int64_t built_unix = 0;
};

struct BuildReport {
    bool ok = false;
    std::string error;
    std::string path;
    std::uint64_t rows = 0;
    std::uint32_t columns = 0;
    std::uint32_t blocks = 0;
    std::uint64_t file_bytes = 0;
    std::vector<std::string> skipped;   // fields left out (memo, BLOB, ...)
    double seconds = 0.0;
};

struct VerifyReport {
    bool ok = false;
    std::string error;          // first mismatch or damage, if any
    std::uint64_t rows = 0;
    std::uint64_t values = 0;   // column values compared
};

// <dir>/<stem>.xcol for the table the area has open.
std::string sidecar_path(const xbase::DbArea& area);

// Build (or rebuild) the column copy of the area's table. `fields` empty =
// every field that has a column form. Writes a temp file, then renames it
// into place, so a crash leaves the old copy or none.
BuildReport build(xbase::DbArea& area, const std::vector<std::string>& fields);

// Fresh / stale / absent, from the header and footer only (cheap).
Status status(xbase::DbArea& area);

// Read every block back, check every checksum, and compare every value with
// the row table. For BUILDCOL ... VERIFY and the tests.
VerifyReport verify(xbase::DbArea& area);

// Remove the sidecar. True when there is none afterwards.
bool drop(xbase::DbArea& area, std::string* err);

// The one-line STATUS / DESCRIBE text, or empty when there is no .xcol.
std::string status_line(xbase::DbArea& area);

} // namespace cli::xcol
