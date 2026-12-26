// @dottalk.file v1
// subsystem: cli
// layer: header
// owns: 
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

#pragma once
#include <atomic>
#include <cstdlib>
#include <string>
#include <cstdint>

namespace cli {

namespace detail {

inline bool default_passive_dev_diagnostics_enabled() {
#if DOTTALK_EXTRA_DIAGNOSTICS
    const char* v = std::getenv("DOTTALK_DEV_DIAGNOSTICS");
    if (!v || !*v) return false;
    const char c = static_cast<char>(*v);
    return !(c == '0' || c == 'n' || c == 'N' || c == 'f' || c == 'F');
#else
    return false;
#endif
}

// SET INDEXTXN default. ON since 2026-12-11 (owner ruling "Default ON, OFF still
// available"): COMMIT keeps CDX/LMDB tags current, which SQLSEL's index-driven WHERE
// relies on. DOTTALK_INDEX_TXN=0 (or N/F) seeds OFF; runtime `SET INDEXTXN` always
// overrides.
inline bool default_index_txn_enabled() {
    const char* v = std::getenv("DOTTALK_INDEX_TXN");
    if (!v || !*v) return true;
    const char c = static_cast<char>(*v);
    return !(c == '0' || c == 'n' || c == 'N' || c == 'f' || c == 'F');
}

// SET TXNABORT default (owner 2026-12-25 PT, card "Refuse the save"). ON: in a
// script, COMMIT refuses a SQL transaction that had a failed line and rolls it
// back. DOTTALK_TXN_ABORT=0 (or N/F, or OFF) seeds OFF.
inline bool default_txn_abort_enabled() {
    const char* v = std::getenv("DOTTALK_TXN_ABORT");
    if (!v || !*v) return true;
    const std::string s(v);
    const char c = s[0];
    if (s == "OFF" || s == "off" || s == "Off") return false;
    return !(c == '0' || c == 'n' || c == 'N' || c == 'f' || c == 'F');
}

// SET PARALLEL default (AIF-168 PERF-2). 0 = OFF unless DOTTALK_PARALLEL env
// seeds a worker count (CI/regression can opt in without editing scripts).
// Runtime `SET PARALLEL` always overrides. Clamped to [0, 64].
inline int default_parallel_workers() {
    const char* v = std::getenv("DOTTALK_PARALLEL");
    if (!v || !*v) return 0;
    int n = 0;
    for (const char* p = v; *p; ++p) {
        if (*p < '0' || *p > '9') return 0;
        n = n * 10 + (*p - '0');
        if (n > 64) return 64;
    }
    return n;
}

// What `SET PARALLEL ON` means (AIF-168 PERF-4, owner ruling 2026-09-22:
// the ON width is CONFIGURABLE, not baked). Compiled default 8 -- the
// OQ-P1 ruling stands until the owner moves it. DOTTALK_PARALLEL_ON env
// seeds a different width (2..64); runtime `SET PARALLEL DEFAULT <n>`
// always overrides. Context for the chooser: the post-PERF-4 curve
// (PIN-PERF4-001) measured 12 beating 8 on BOTH probe statements with
// no degradation through 22 on the reference 185H.
inline int default_parallel_on_workers() {
    const char* v = std::getenv("DOTTALK_PARALLEL_ON");
    if (!v || !*v) return 8;
    int n = 0;
    for (const char* p = v; *p; ++p) {
        if (*p < '0' || *p > '9') return 8;
        n = n * 10 + (*p - '0');
        if (n > 64) return 64;
    }
    return (n >= 2) ? n : 8;
}

// SET COMMIT CHUNK (chunked COMMIT phase 1, owner rulings C-a/C-b
// 2026-12-17 PT). Rows per chunk for a buffered update/delete COMMIT; 0 = OFF
// (one chunk, the pre-chunking behaviour). The compiled default 10,000 is the
// Grimwood measurement (a118fafb1: ~22 us per applied row, so a chunk holds
// the table lock ~0.2 s) and equals the table buffer cap, so a session that
// never sets it commits exactly as before. Env DOTTALK_COMMIT_CHUNK seeds it
// (0 or 1,000..10,000,000); a malformed or out-of-range value is ignored.
constexpr long kCommitChunkMinRows = 1000;
constexpr long kCommitChunkMaxRows = 10000000;
constexpr long kCommitChunkDefaultRows = 10000;
constexpr long kCommitChunkMaxMb = 4096;

inline long parse_commit_chunk_env(const char* name, long lo, long hi, long fallback) {
    const char* v = std::getenv(name);
    if (!v || !*v) return fallback;
    long n = 0;
    for (const char* p = v; *p; ++p) {
        if (*p < '0' || *p > '9') return fallback;
        n = n * 10 + (*p - '0');
        if (n > hi) return fallback;
    }
    if (n != 0 && n < lo) return fallback;
    return n;
}
// THE ONE PLACE THE DEFAULT IS DERIVED. The engine memory budget (thread
// "Scope one memory budget for the engine") will replace this body with
// clamp(commit share / bytes per staged row, floor, ceiling) and report source
// BUDGET; an explicit SET COMMIT CHUNK always wins over it.
inline long default_commit_chunk_rows() {
    return parse_commit_chunk_env("DOTTALK_COMMIT_CHUNK", kCommitChunkMinRows,
                                  kCommitChunkMaxRows, kCommitChunkDefaultRows);
}
// Which source the startup value came from, for SET COMMIT CHUNK STATUS.
inline const char* default_commit_chunk_source() {
    return parse_commit_chunk_env("DOTTALK_COMMIT_CHUNK", kCommitChunkMinRows,
                                  kCommitChunkMaxRows, -1) >= 0 ? "ENV" : "DEFAULT";
}
// SET COMMIT CHUNK MB: a second cap, on the bytes of row images a chunk
// writes; 0 = no byte cap (the default). Env DOTTALK_COMMIT_CHUNK_MB (1..4096).
inline long default_commit_chunk_mb() {
    return parse_commit_chunk_env("DOTTALK_COMMIT_CHUNK_MB", 1, kCommitChunkMaxMb, 0);
}

} // namespace detail

enum class EditorMode {
    Default,
    Custom,
    Off
};

struct EditorSettings {
    EditorMode mode{EditorMode::Default};
    std::string command;
};

// Process-wide runtime settings for CLI / shell behavior.
// Defaults are FoxPro-ish where it makes sense.
struct Settings {
    // ---- Display / Console ----
    std::atomic<bool> talk_on{true};          // SET TALK
    // SET VERBOSE: print notes a command records but keeps quiet by default
    // (today: SQLSEL's 01S07 rounding notes). OFF, and nothing turns it on
    // for --script, so script transcripts never change (Derald 2026-12-09).
    std::atomic<bool> verbose_on{false};      // SET VERBOSE
    // SET OPTIMIZE REPORT (DQ-0212, ruling R-e, 2026-12-21): one line after each
    // FOR / WHERE naming the path it took and why. OFF by default.
    std::atomic<bool> optimize_report_on{false};
    // SET OPTIMIZE ON|OFF (step 4a, DQ-0213, 2026-12-21): FOR commands on the
    // shared selector narrow their rows with a tag first. OFF by default
    // until the Grimwood run; answers never change (every row is re-checked).
    std::atomic<bool> optimize_on{false};
    std::atomic<bool> status_on{false};       // SET STATUS
    std::atomic<bool> time_on{false};         // SET TIME
    std::atomic<bool> passive_dev_diagnostics_on{detail::default_passive_dev_diagnostics_enabled()}; // SET DEVDIAG
    std::atomic<bool> timer_on{false};        // SET TIMER
    std::atomic<bool> polling_on{false};      // SET POLLING
    std::atomic<bool> clock_on{false};        // SET CLOCK

    std::atomic<bool> console_on{true};       // SET CONSOLE
    std::atomic<bool> bell_on{false};         // SET BELL

    // ---- Data handling ----
    std::atomic<bool> safety_on{true};        // SET SAFETY
    std::atomic<bool> deleted_on{true};       // SET DELETED (ON => hide deleted)
    std::atomic<bool> exact_on{false};        // SET EXACT
    std::atomic<bool> escape_on{true};        // SET ESCAPE
    std::atomic<bool> carry_on{false};        // SET CARRY
    std::atomic<bool> confirm_on{false};      // SET CONFIRM
    std::atomic<bool> exclusive_on{false};    // SET EXCLUSIVE
    std::atomic<bool> multilocks_on{false};   // SET MULTILOCKS

    // Transactional in-COMMIT index maintenance (SET INDEXTXN). OFF (default) keeps
    // the legacy batch behavior (BUILDLMDB / REBUILD / REINDEX); ON is opt-in.
    std::atomic<bool> index_txn_on{detail::default_index_txn_enabled()}; // SET INDEXTXN

    // A failed line in a script's SQL transaction makes its COMMIT refuse.
    std::atomic<bool> txn_abort_on{detail::default_txn_abort_enabled()}; // SET TXNABORT

    // Parallel read-only SQLSEL scans (SET PARALLEL, AIF-168 PERF-2). 0 = OFF
    // (default): every statement runs exactly as before. n >= 2 partitions
    // eligible single-table scans across n workers, each with a PRIVATE DbArea
    // (AIF-120 R21: workers never share a cursor). Writes never enter the pool.
    std::atomic<int> parallel_workers{detail::default_parallel_workers()}; // SET PARALLEL

    // What `SET PARALLEL ON` resolves to (SET PARALLEL DEFAULT <n>, AIF-168
    // PERF-4). Session-only like every other SET; env-seedable via
    // DOTTALK_PARALLEL_ON. Never read by the scan itself -- only by the ON
    // spelling in cmd_set.cpp, so an explicit `SET PARALLEL <n>` is untouched.
    std::atomic<int> parallel_on_workers{detail::default_parallel_on_workers()}; // SET PARALLEL DEFAULT

    // SET COMMIT CHUNK (chunked COMMIT, rulings C-a/C-b). rows 0 = OFF. The
    // *_default pair is what SET COMMIT CHUNK DEFAULT restores, and what
    // SET COMMIT CHUNK DEFAULT <rows> moves (session only).
    std::atomic<long> commit_chunk_rows{detail::default_commit_chunk_rows()};
    std::atomic<long> commit_chunk_rows_default{detail::default_commit_chunk_rows()};
    std::atomic<long> commit_chunk_mb{detail::default_commit_chunk_mb()};
    std::atomic<const char*> commit_chunk_source{detail::default_commit_chunk_source()};

    // ---- Formatting ----
    std::atomic<bool> century_on{false};      // SET CENTURY
    std::string       date_format = "MDY";    // SET DATE TO ...
    std::uint32_t     decimals{2};            // SET DECIMALS TO n
    std::atomic<bool> fixed_on{false};        // SET FIXED
    std::uint32_t     memo_width{50};         // SET MEMOWIDTH TO n
    std::atomic<bool> memo_error_on{true};    // SET MEMOERROR

    // ---- Search / Relations (stubs for now) ----
    std::string       filter_expr;            // SET FILTER TO <expr>

    // ---- File / Pathing ----
    std::string       default_dir;            // SET DEFAULT TO ...
    std::string       path_list;              // SET PATH TO dir1;dir2;...

    // ---- Printing / Device (stubs) ----
    std::atomic<bool> print_on{false};        // SET PRINT
    std::string       printer_target;         // SET PRINTER TO ...
    std::string       device_target = "SCREEN"; // SET DEVICE TO SCREEN|PRINTER
    std::string       format_file;            // SET FORMAT TO ...
    int               report_behavior{90};    // SET REPORTBEHAVIOR 80|90

    // ---- External editor ----
    EditorSettings    editor;                 // SET EDITOR TO ...

    // ---- Message presentation ----
    std::string       message_locale = "en-US"; // SET LANGUAGE / SET LOCALE

    // ---- Misc ----
    std::uint32_t     typeahead{128};         // SET TYPEAHEAD TO n
    // NOT the live value: SET REPROCESS (ruling C-k, 2026-12-17 PT) sets
    // xbase::locks::write_wait_ms(), process-wide, default 1000 ms. Kept for
    // layout only; nothing reads it.
    std::uint32_t     reprocess_ms{0};

    // Singleton
    static Settings& instance() {
        static Settings s;
        return s;
    }

    static constexpr bool extraDiagnosticsBuiltIn() {
#if DOTTALK_EXTRA_DIAGNOSTICS
        return true;
#else
        return false;
#endif
    }

    static bool devDiagnosticsEnabled() {
        return extraDiagnosticsBuiltIn();
    }

    static bool passiveDevDiagnosticsEnabled() {
        return instance().passive_dev_diagnostics_on.load();
    }

    static void setPassiveDevDiagnostics(bool on) {
        instance().passive_dev_diagnostics_on.store(on);
    }

    static bool verboseOn() { return instance().verbose_on.load(); }
    static void setVerbose(bool on) { instance().verbose_on.store(on); }
    static bool optimizeReportOn() { return instance().optimize_report_on.load(); }
    static bool optimizeOn() { return instance().optimize_on.load(); }

    // Convenience used elsewhere
    static bool deletedOn() { return instance().deleted_on.load(); }
    static void setDeleted(bool on) { instance().deleted_on.store(on); }

    // SET INDEXTXN -- transactional in-COMMIT index maintenance toggle.
    static bool indexTxnOn() { return instance().index_txn_on.load(); }
    static void setIndexTxn(bool on) { instance().index_txn_on.store(on); }

    // SET PARALLEL -- worker count for read-only SQLSEL scans (0 = OFF).
    static int parallelWorkers() { return instance().parallel_workers.load(); }
    static void setParallelWorkers(int n) {
        if (n < 0) n = 0;
        if (n > 64) n = 64;
        instance().parallel_workers.store(n);
    }

    // SET PARALLEL DEFAULT -- what the ON spelling resolves to (AIF-168 PERF-4).
    static int parallelOnWorkers() { return instance().parallel_on_workers.load(); }
    static void setParallelOnWorkers(int n) {
        if (n < 2) n = 2;
        if (n > 64) n = 64;
        instance().parallel_on_workers.store(n);
    }

    // SET COMMIT CHUNK. Callers validate the range and REFUSE outside it
    // (ruling C-b: refused with the limit named, never clamped silently).
    static long commitChunkRows() { return instance().commit_chunk_rows.load(); }
    static void setCommitChunkRows(long n, const char* source = "SET") {
        instance().commit_chunk_rows.store(n);
        instance().commit_chunk_source.store(source);
    }
    static const char* commitChunkSource() { return instance().commit_chunk_source.load(); }
    static long commitChunkRowsDefault() { return instance().commit_chunk_rows_default.load(); }
    static void setCommitChunkRowsDefault(long n) { instance().commit_chunk_rows_default.store(n); }
    static long commitChunkMb() { return instance().commit_chunk_mb.load(); }
    static void setCommitChunkMb(long n) { instance().commit_chunk_mb.store(n); }
};

} // namespace cli
