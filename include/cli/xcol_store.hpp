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
// FILE LAYOUT (little-endian on every host, version 2; v1 copies read as
// unusable and BUILDCOL rebuilds them):
//   header     128 bytes  magic "XCOL", version, the FRESHNESS STAMPS
//                         (write generation, table modified time, size,
//                         record count), a fingerprint of the field
//                         descriptors, block size, counts and offsets
//   blocks                per block of up to 8,192 rows: one deleted-flag
//                         byte per row, then per column a status byte per row
//                         (0 value, 1 NULL, 2 blank/unparsed) and the values
//   directory             per column: name, type, width, decimals, value size
//   block index           per block: first record, rows, deleted count, and
//                         per column: offset, length, NULL count, blank/
//                         unparsed count (v2), an FNV-1a checksum and a zone
//                         map (min/max key of the values, status 0 only)
//   footer      24 bytes  "XCOLEND1", FNV-1a of the header, FNV-1a of every
//                         byte between the header and the footer
//
// VALUES (plain encoding only in C1b; dictionary/RLE wait for C2's numbers):
//   N, F          8-byte double, exactly what DbArea::fieldNumFromBuffer gives
//                 the FOR evaluator; status 2 when it does not parse (blank)
//   C, D, L, I,   the field's own record bytes, unchanged; a D value that
//   Y, T          is not exactly eight digits is status 2 (v2)
//   M, W, others  not in the copy (BUILDCOL skips them and says so)
//
// FRESH means every stamp matches the table now: write generation (C1a),
// modified time, size, record count and the descriptor fingerprint. A torn
// file (no footer, wrong size) reads as ABSENT, never as fresh.
#pragma once

#include <cstdint>
#include <functional>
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

// Columnar C3a (2026-12-19 PT, owner "Accept all, start C3a", rulings
// C3-a..C3-h): the DELTA beside a copy, <table>.xcold. Each writing session
// in a process that installed the write hooks (xbase/write_hooks.hpp; the CLI
// installs them at start-up unless DOTTALK_XCOL_DELTA=0) records, when the
// table closes, the record numbers it wrote in place (appends need none:
// rows past the copy's end are new). A session that never closes leaves no
// record, so the generation chain breaks and the copy stays stale. C3a
// records and reports; C3b reads it (copy_usable / delta_read_enabled).
std::string delta_path(const xbase::DbArea& area);
bool delta_enabled();

struct DeltaInfo {
    bool present = false;          // a .xcold file or an open session here
    bool valid = true;             // file readable and belongs to this copy
    std::string why;               // when not valid, or the chain is broken
    std::uint32_t sessions = 0;    // closed sessions in the file
    std::uint64_t changed_rows = 0;     // distinct records written in place
    std::uint32_t dirty_blocks = 0;     // copy blocks holding one of them
    std::uint64_t new_rows = 0;         // rows past the copy's end
    std::uint64_t copy_gen = 0, gen_now = 0;
    bool complete = false;         // every generation since the copy has a session
    bool stamps_match = false;     // the last session's size/mtime/count = now
    std::uint64_t open_rows = 0;   // rows written by this process's open session
    bool open_session = false;
    bool open_usable = false;      // C3b (C3-c): that open session may be read too
};
DeltaInfo delta_info(xbase::DbArea& area);
std::string delta_line(xbase::DbArea& area);   // empty when no delta
// BUILDCOL and DROPCOL start the delta over (the copy now holds every row).
void delta_reset(xbase::DbArea& area);

// Columnar C3b (2026-12-19 PT, C3 plan accepted): a STALE copy is still read
// when its delta is complete and its stamps match the table now (the same
// test that makes delta_line say "complete"). The blocks holding a changed
// row are DIRTY: the zone map marks every cell of a dirty block unusable (so
// no WHERE ever passes it over) and the aggregate reads its rows from the
// table, encoded the way BUILDCOL would encode them (encode_rows). Rows past
// the copy's end (appends) are read from the table too. An incomplete or
// unreadable delta keeps the copy stale, exactly as before. This process's
// own open write session on the area is read too (ruling C3-c): its rows are
// dirty, once every earlier generation has a closed session.
// DOTTALK_XCOL_DELTA_READ=0 turns this off (any write = stale again).
bool delta_read_enabled();
inline constexpr std::uint32_t kBlockRowsPublic = 8192;   // rows per copy block (kBlockRows)


// ---- C2a: reading the zones (block skipping) -------------------------------
// One column block as a number range: usable only when EVERY row of the block
// has a value (no NULL, no blank/unparsed) and the type has a number form the
// bound FOR leaves compare: N/F as the stored double, D as YYYYMMDD.
struct ZoneRange {
    bool usable = false;
    double mn = 0.0, mx = 0.0;
};

struct ZoneMap {
    std::uint32_t blocks = 0;
    std::vector<int> field1;                 // per column: 1-based field number
    std::vector<std::uint64_t> first;        // per block: first record
    std::vector<std::uint32_t> rows;         // per block: row count
    std::vector<ZoneRange> cells;            // blocks x columns, row-major
    // C3b: per block, 1 = holds a row changed since the copy was built (every
    // cell unusable). rows_now = the table's record count now; rows past the
    // last block are new (read from the table). Both 0/empty for a fresh copy.
    std::vector<unsigned char> dirty;
    std::uint32_t dirty_blocks = 0;
    std::uint64_t rows_now = 0;
    std::uint64_t copy_rows = 0;
    std::uint64_t new_rows() const { return rows_now > copy_rows ? rows_now - copy_rows : 0; }
    const ZoneRange* cell(std::uint32_t block, int field1_no) const;
};

// Loads the block index of a FRESH copy (header, footer and the index's own
// range checked). False, with why, when there is no copy, it is stale or
// unusable, or the area is not open. Reads only the index, not the values.
bool load_zone_map(xbase::DbArea& area, ZoneMap& zm, std::string* why);

// Block skipping switches for this process. Start from the environment
// (DOTTALK_XCOL_SKIP=0 off, DOTTALK_XCOL_TRACE=1 on); BUILDCOL SKIP ON|OFF and
// BUILDCOL TRACE ON|OFF change them, so one session (or a spec) can compare.
// The trace prints one "XCOL: ..." line per FOR scan that could use a copy.
bool skip_enabled();
void set_skip(bool on);
bool trace_enabled();
void set_trace(bool on);

// ---- C2b-1: SET COLUMNAR AUTO | ON | OFF (ruling CS-g / C2b-b) -------------
// AUTO (default): a FRESH copy is used where it can be, without a word.
// ON: the same, and every scan that could not use a copy says why (one
//     "XCOL: ..." line). OFF: copies are never read; rows only.
// DOTTALK_COLUMNAR=0|OFF (or the C2a DOTTALK_XCOL_SKIP=0) starts a process
// OFF, DOTTALK_COLUMNAR=ON starts it ON. BUILDCOL SKIP ON|OFF is a synonym
// (ON -> AUTO unless already ON, OFF -> OFF). skip_enabled() == mode != OFF.
enum class Mode { Auto, On, Off };
Mode columnar_mode();
void set_columnar_mode(Mode m);
const char* mode_name(Mode m);
// Whether a scan prints its "XCOL: ..." line: always under trace; under ON
// only when no copy was used.
bool report_line(bool used);

// The record ranges [first, end) of the blocks block_false(b) answers true
// for, adjacent blocks merged, ascending. A walk that meets record `first`
// of a range continues at `end` (C2b-1: SQLSEL's serial and parallel walks).
struct SkipRange { std::uint64_t first = 0, end = 0; };
std::vector<SkipRange> false_ranges(const ZoneMap& zm,
                                    const std::function<bool(std::uint32_t)>& block_false,
                                    std::uint32_t* blocks_skipped = nullptr);


// ---- C2b-2: reading column VALUES (SQLSEL plain aggregates) ---------------
// The rows of one block as the copy holds them: one deleted flag per row, and
// per requested column one status byte per row (0 value, 1 NULL, 2 blank or
// not plain text) and the values (N/F: 8-byte double; D: the 8 date bytes).
struct BlockValues {
    std::uint64_t first = 0;
    std::uint32_t rows = 0;
    std::vector<unsigned char> deleted;
    std::vector<std::vector<unsigned char>> status;   // per requested column
    std::vector<std::vector<unsigned char>> values;   // per requested column
};

// Reads the values of a FRESH copy, block by block, for the requested fields
// (1-based numbers, in the order given). open() fails, with why, when the
// copy is not fresh or lacks a field; read() checks each column block's
// checksum.
class ColumnReader {
public:
    bool open(xbase::DbArea& area, const std::vector<int>& field1s, std::string* why);
    std::uint32_t blocks() const { return static_cast<std::uint32_t>(blocks_.size()); }
    std::uint32_t nulls(std::uint32_t b, std::size_t col) const { return blocks_[b].cells[col].nulls; }
    std::uint32_t blanks(std::uint32_t b, std::size_t col) const { return blocks_[b].cells[col].blanks; }
    std::uint32_t value_bytes(std::size_t col) const { return vb_[col]; }
    std::uint64_t block_first(std::uint32_t b) const { return blocks_[b].first; }
    std::uint32_t block_rows(std::uint32_t b) const { return blocks_[b].rows; }
    bool read(std::uint32_t b, BlockValues& out, std::string* why);
private:
    struct Cell { std::uint64_t at = 0, len = 0, check = 0; std::uint32_t nulls = 0, blanks = 0; };
    struct Block { std::uint64_t first = 0, deleted_at = 0; std::uint32_t rows = 0; std::vector<Cell> cells; };
    std::string path_;
    std::size_t cols_ = 0;
    std::vector<std::uint32_t> vb_;
    std::vector<Block> blocks_;
};

// The rows [first, first + rows) of the table, encoded as a copy block would
// hold them (same status bytes and values as BUILDCOL writes), for the
// requested fields (1-based). Moves the area's record buffer; the caller
// puts its cursor back. False, with why, on a read error or a field with no
// column form.
bool encode_rows(xbase::DbArea& area, const std::vector<int>& field1s,
                 std::uint64_t first, std::uint32_t rows, BlockValues& out, std::string* why);

// Columnar C3c (2026-12-19 PT, ruling C3-e): MERGECOL folds the delta into the
// copy. Only when the copy is fresh or the delta covers every write (the same
// test reads use, copy_usable): blocks holding a changed row and the rows past
// the copy's end are encoded from the table, every other block is taken from
// the old copy's values, and the new file is written and renamed into place
// exactly as BUILDCOL does (same layout, zones and checksums, so VERIFY and a
// fresh BUILDCOL agree byte for byte but for the build time). The delta is
// removed only after the rename. A copy whose delta does not cover the writes
// is refused: run BUILDCOL.
struct MergeReport {
    BuildReport build;              // ok, error, path, rows, columns, blocks, bytes, seconds
    bool already_fresh = false;     // nothing to merge (fresh, no delta)
    std::uint32_t dirty_blocks = 0; // blocks with a changed row
    std::uint64_t new_rows = 0;     // rows past the old copy's end
    std::uint32_t kept = 0;         // blocks taken from the old copy
    std::uint32_t encoded = 0;      // blocks encoded from the table
};
MergeReport merge(xbase::DbArea& area);

} // namespace cli::xcol
