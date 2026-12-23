// @dottalk.file v1
// subsystem: cli
// layer: helper
// owns: the one engine memory budget (SET MEMORY, DOTTALK_MEMORY_MB)
// project: project.x64base.runtime
// lane: DQ-0260
// owner: member.derald
// status: experimental

// src/cli/memory_budget.cpp
// Memory budget phase B3: the number, its source and the STATUS report.
// Reporting only -- see cli/memory_budget.hpp.

#include "cli/memory_budget.hpp"

#include "cli/bulk_source.hpp"      // RowSource::kDefaultBlockBytes (M-j: fixed, reported)
#include "cli/settings.hpp"         // SET COMMIT CHUNK state
#include "cli/vdisk_config.hpp"     // the one physical-RAM probe (G8) + VDISK budget (M-i)
#include "dottalk/build_vectors.hpp"  // table buffer cap (AIF-044)

#include <cctype>
#include <cstdlib>
#include <mutex>

namespace cli::membudget {
namespace {

constexpr std::uint64_t MB = 1024ull * 1024ull;
constexpr std::uint64_t kMaxMbUnknownRam = 1024ull * 1024ull;   // 1 TB when RAM can't be read

struct State {
    bool          auto_mode    = true;
    std::uint64_t mb           = 0;
    const char*   source       = "DEFAULT";
    bool          default_auto = true;
    std::uint64_t default_mb   = 0;
    const char*   default_source = "DEFAULT";
    std::string   env_note;
};

std::mutex& mu() { static std::mutex m; return m; }

bool parse_mb(const std::string& s, std::uint64_t& out) {
    if (s.empty() || s.size() > 9) return false;
    std::uint64_t n = 0;
    for (char c : s) {
        if (c < '0' || c > '9') return false;
        n = n * 10 + static_cast<std::uint64_t>(c - '0');
    }
    out = n;
    return true;
}

std::string range_text() {
    return std::to_string(kMinMb) + ".." + std::to_string(max_mb()) + " MB";
}

// DOTTALK_MEMORY_MB=<MB>|AUTO, read once at first use (process start in practice,
// like DOTTALK_PARALLEL_ON). A bad value is ignored and said so in STATUS.
State initial_state() {
    State st;
    const char* raw = std::getenv("DOTTALK_MEMORY_MB");
    if (!raw || !*raw) return st;
    std::string v(raw);
    std::string up;
    for (char c : v) up.push_back(static_cast<char>(std::toupper(static_cast<unsigned char>(c))));
    if (up == "AUTO") {
        st.source = st.default_source = "ENV";
        return st;
    }
    std::uint64_t n = 0;
    if (!parse_mb(v, n)) {
        st.env_note = "DOTTALK_MEMORY_MB='" + v + "' ignored: not a number of MB or AUTO";
        return st;
    }
    if (n < kMinMb || n > max_mb()) {
        st.env_note = "DOTTALK_MEMORY_MB=" + v + " ignored: must be " + range_text() + " or AUTO";
        return st;
    }
    st.auto_mode = st.default_auto = false;
    st.mb = st.default_mb = n;
    st.source = st.default_source = "ENV";
    return st;
}

State& state() { static State s = initial_state(); return s; }

std::string with_commas(std::uint64_t n) {
    std::string s = std::to_string(n);
    for (int i = static_cast<int>(s.size()) - 3; i > 0; i -= 3) s.insert(static_cast<std::size_t>(i), ",");
    return s;
}

bool check_mb(std::uint64_t mb, std::string& why) {
    if (mb < kMinMb || mb > max_mb()) {
        why = "SET MEMORY: refused -- size must be " + range_text() +
              " (or AUTO); the setting is unchanged";
        return false;
    }
    return true;
}

} // namespace

std::uint64_t max_mb() {
    const std::uint64_t ram = dottalk::vdisk::physical_ram_bytes();
    return ram ? ram / MB : kMaxMbUnknownRam;
}

std::uint64_t auto_bytes(std::uint64_t ram) {
    if (ram == 0) return kMinMb * MB;
    std::uint64_t b = ram / 100 * kAutoPercent;
    if (b < kMinMb * MB) b = kMinMb * MB;
    if (b > ram / 2) b = ram / 2;   // never starve the host (the VDISK rule)
    return b;
}

Snapshot snapshot() {
    std::lock_guard<std::mutex> lock(mu());
    const State& st = state();
    Snapshot s;
    s.ram_bytes    = dottalk::vdisk::physical_ram_bytes();
    s.auto_mode    = st.auto_mode;
    s.budget_bytes = st.auto_mode ? auto_bytes(s.ram_bytes) : st.mb * MB;
    s.source       = st.source;
    s.default_auto = st.default_auto;
    s.default_mb   = st.default_mb;
    s.env_note     = st.env_note;
    return s;
}

std::uint64_t budget_bytes() { return snapshot().budget_bytes; }
std::uint64_t share_bytes(unsigned pct) { return budget_bytes() / 100 * pct; }

bool set_mb(std::uint64_t mb, std::string& why) {
    if (!check_mb(mb, why)) return false;
    std::lock_guard<std::mutex> lock(mu());
    State& st = state();
    st.auto_mode = false;
    st.mb = mb;
    st.source = "SET";
    return true;
}

void set_auto() {
    std::lock_guard<std::mutex> lock(mu());
    State& st = state();
    st.auto_mode = true;
    st.mb = 0;
    st.source = "SET";
}

void restore_default() {
    std::lock_guard<std::mutex> lock(mu());
    State& st = state();
    st.auto_mode = st.default_auto;
    st.mb = st.default_mb;
    st.source = st.default_source;
}

bool set_default_mb(std::uint64_t mb, std::string& why) {
    if (!check_mb(mb, why)) return false;
    std::lock_guard<std::mutex> lock(mu());
    State& st = state();
    st.default_auto = false;
    st.default_mb = mb;
    st.default_source = "SET";
    st.auto_mode = false;
    st.mb = mb;
    st.source = "SET";
    return true;
}

void set_default_auto() {
    std::lock_guard<std::mutex> lock(mu());
    State& st = state();
    st.default_auto = true;
    st.default_mb = 0;
    st.default_source = "SET";
    st.auto_mode = true;
    st.mb = 0;
    st.source = "SET";
}

std::string fmt_mb(std::uint64_t bytes) { return with_commas(bytes / MB) + " MB"; }

std::string summary_line() {
    const Snapshot s = snapshot();
    std::string line = "SET MEMORY: ";
    if (s.auto_mode) {
        line += "AUTO = " + fmt_mb(s.budget_bytes);
        line += s.ram_bytes ? " (" + std::to_string(kAutoPercent) + "% of " + fmt_mb(s.ram_bytes) + " RAM"
                            : std::string(" (RAM unknown: the floor");
    } else {
        line += fmt_mb(s.budget_bytes);
        line += s.ram_bytes ? " (" + fmt_mb(s.ram_bytes) + " RAM" : std::string(" (RAM unknown");
    }
    line += "; source " + std::string(s.source) + "; reporting only)";
    return line;
}

std::vector<std::string> status_lines() {
    const Snapshot s = snapshot();
    std::vector<std::string> out;
    out.push_back(summary_line());
    if (!s.env_note.empty()) out.push_back("  note    : " + s.env_note);
    if (!s.auto_mode && s.ram_bytes && s.budget_bytes > s.ram_bytes / 2)
        out.push_back("  note    : more than half of physical RAM (AUTO never goes past half)");
    const auto share = [&](unsigned pct) { return fmt_mb(s.budget_bytes / 100 * pct); };
    out.push_back("  shares  : work " + share(kWorkPct) + " (" + std::to_string(kWorkPct) + "%), staging " +
                  share(kStagingPct) + " (" + std::to_string(kStagingPct) + "%), buffer " +
                  share(kBufferPct) + " (" + std::to_string(kBufferPct) + "%), reserve " +
                  share(kReservePct) + " (" + std::to_string(kReservePct) + "%)");
    out.push_back("  enforced: no -- the limits below are still fixed; later steps apply the shares");
    out.push_back("  default : " + (s.default_auto ? std::string("AUTO") : with_commas(s.default_mb) + " MB") +
                  " (SET MEMORY DEFAULT restores it)");

    const long chunk = cli::Settings::commitChunkRows();
    out.push_back("  table buffer cap : " + with_commas(dottalk::build::table_buffer::max_changes) +
                  " records (build vector)");
    out.push_back("  COMMIT chunk     : " +
                  (chunk == 0 ? std::string("OFF") : with_commas(static_cast<std::uint64_t>(chunk)) + " rows") +
                  " (source " + std::string(cli::Settings::commitChunkSource()) + ")");
    out.push_back("  read block       : " + fmt_mb(cli::bulk::RowSource::kDefaultBlockBytes) +
                  " (bulk reader, fixed)");

    const auto vcfg = dottalk::vdisk::load_vdisk_config(dottalk::vdisk::default_ini_path());
    if (!vcfg.present || !vcfg.enabled) {
        out.push_back("  VDISK            : not configured (its own budget when it is)");
    } else {
        const std::uint64_t v = dottalk::vdisk::recommended_budget_bytes(vcfg);
        out.push_back("  VDISK            : " + fmt_mb(v) + " (its own budget, not a share)");
        if (s.ram_bytes && (s.budget_bytes + v) > s.ram_bytes / 100 * 60)
            out.push_back("  warning : SET MEMORY + VDISK = " + fmt_mb(s.budget_bytes + v) +
                          ", more than 60% of physical RAM");
    }
    return out;
}

} // namespace cli::membudget
