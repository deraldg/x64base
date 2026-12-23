// @dottalk.file v1
// subsystem: cli
// layer: header
// owns: the one engine memory budget (SET MEMORY, DOTTALK_MEMORY_MB)
// project: project.x64base.runtime
// lane: DQ-0260
// owner: member.derald
// status: experimental

// include/cli/memory_budget.hpp
#pragma once
//
// Memory budget phase B3 (docs/maintenance/X64BASE_MEMORY_BUDGET_SCOPING_V1.md
// section 6, owner rulings M-a..M-l 2026-12-17 PT, B3 go 2026-12-22 PT).
//
// ONE number per process, the budget B, split into fixed shares (M-d):
// work 60% / staging 20% / buffer 10% / reserve 10%. AUTO (the default, M-c)
// is 25% of physical RAM, at least 128 MB, never more than half of RAM (M-b).
// An explicit size is in MB; outside 128 MB .. physical RAM it is REFUSED,
// never clamped (the SET COMMIT CHUNK rule).
//
// B3 REPORTS ONLY. Nothing reads these numbers to change behaviour yet: the
// table buffer cap, the COMMIT chunk default, sorts and SQLSEL keep their
// current limits until the later phases (B4 refusals, B5 buffer, B6/B7
// spill), each with its own owner go.
//
#include <cstdint>
#include <string>
#include <vector>

namespace cli::membudget {

constexpr std::uint64_t kMinMb = 128;            // AUTO floor and explicit minimum
constexpr unsigned      kAutoPercent = 25;        // M-b
constexpr unsigned      kWorkPct = 60, kStagingPct = 20, kBufferPct = 10, kReservePct = 10;  // M-d

struct Snapshot {
    std::uint64_t ram_bytes    = 0;      // physical RAM (one probe: dottalk::vdisk), 0 = unknown
    std::uint64_t budget_bytes = 0;      // the budget in force
    bool          auto_mode    = true;   // AUTO vs an explicit size
    const char*   source       = "DEFAULT";  // DEFAULT, ENV or SET
    bool          default_auto = true;   // what SET MEMORY DEFAULT restores
    std::uint64_t default_mb   = 0;      // ... when it is not AUTO
    std::string   env_note;              // non-empty when DOTTALK_MEMORY_MB was ignored
};

Snapshot snapshot();
std::uint64_t budget_bytes();
std::uint64_t share_bytes(unsigned pct);

// The size AUTO gives on a machine with this much RAM (0 = unknown -> floor).
std::uint64_t auto_bytes(std::uint64_t ram_bytes);
// Largest explicit size accepted, in MB (physical RAM; a fixed cap if unknown).
std::uint64_t max_mb();

// Setters return false and fill `why` when refused; the setting is unchanged.
bool set_mb(std::uint64_t mb, std::string& why);
void set_auto();
void restore_default();
bool set_default_mb(std::uint64_t mb, std::string& why);
void set_default_auto();

// "<n> MB" with thousands separators.
std::string fmt_mb(std::uint64_t bytes);
// One line: what SET MEMORY prints after a change or with no argument.
std::string summary_line();
// The SET MEMORY STATUS block, one entry per line.
std::vector<std::string> status_lines();

} // namespace cli::membudget
