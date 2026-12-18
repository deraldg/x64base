// @dottalk.file v1
// subsystem: xbase
// layer: header
// owns: x64 BLOB size limit (SET BLOBMAX), process-wide
// project: project.x64base.runtime
// lane: AIF-070
// owner: member.derald
// status: experimental

#pragma once
// THE ONE OWNER of "how big may one x64 BLOB value be" (DQ-0084, ruling B-f,
// owner approved 2026-12-17 PT; phase B1 2026-12-18 PT).
//
//   hard cap   2,147,483,647 bytes (2^31-1): SQLite's hard maximum, SQL
//              Server's varbinary(max) ceiling, and the column size our ODBC
//              driver already advertises for SQL_LONGVARBINARY.
//   default    1 GiB (1,073,741,824 bytes), like SQLite's default
//              SQLITE_MAX_LENGTH. SET BLOBMAX TO <bytes> lowers or raises it
//              within the hard cap; a larger value is REFUSED, never clamped.
//
// Every BLOB writer asks this header: APPEND MEMO (CLI, B1) now, the ODBC
// binary parameter and SQLSEL X'..' (B2) and IMPORT (B3) later. The first cut
// reads and writes a whole value in memory, which is why the limit exists at
// all; streaming is a later item.
//
// Process-wide, like SET REPROCESS (xbase::locks::write_wait_ms): the value
// lives in a function-local static, one per program.

#include <atomic>
#include <cstdint>

namespace xbase {

inline constexpr std::uint64_t X64_BLOB_HARD_MAX_BYTES    = 2147483647ull;
inline constexpr std::uint64_t X64_BLOB_DEFAULT_MAX_BYTES = 1073741824ull;

inline std::atomic<std::uint64_t>& x64_blob_max_slot_() noexcept
{
    static std::atomic<std::uint64_t> v{X64_BLOB_DEFAULT_MAX_BYTES};
    return v;
}

// The current limit in bytes.
inline std::uint64_t x64_blob_max_bytes() noexcept
{
    return x64_blob_max_slot_().load(std::memory_order_relaxed);
}

// Sets the limit. Returns false, and changes nothing, when n is 0 or above
// the hard cap.
inline bool set_x64_blob_max_bytes(std::uint64_t n) noexcept
{
    if (n == 0 || n > X64_BLOB_HARD_MAX_BYTES) return false;
    x64_blob_max_slot_().store(n, std::memory_order_relaxed);
    return true;
}

inline void reset_x64_blob_max_bytes() noexcept
{
    x64_blob_max_slot_().store(X64_BLOB_DEFAULT_MAX_BYTES, std::memory_order_relaxed);
}

} // namespace xbase
