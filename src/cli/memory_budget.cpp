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

#include "cli/command_output.hpp"
#include "cli/bulk_source.hpp"      // RowSource::kDefaultBlockBytes (M-j: fixed, reported)
#include "cli/settings.hpp"         // SET COMMIT CHUNK state
#include "cli/vdisk_config.hpp"     // the one physical-RAM probe (G8) + VDISK budget (M-i)
#include "dottalk/build_vectors.hpp"  // table buffer cap (AIF-044)

#include <cctype>
#include <cstdlib>
#include <mutex>

namespace cli::membudget {
using dottalk::helpdata::MessageId;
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
    std::string   ignored_value;
    bool          invalid_number = false;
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
        st.ignored_value = v;
        st.invalid_number = true;
        return st;
    }
    if (n < kMinMb || n > max_mb()) {
        st.ignored_value = v;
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
        why = cli::cmdout::message_text(MessageId::SetMemoryRefused, {{"range", range_text()}});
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
    if (!st.ignored_value.empty()) {
        s.env_note = st.invalid_number
            ? cli::cmdout::message_text(MessageId::SetMemoryEnvInvalid, {{"value", st.ignored_value}})
            : cli::cmdout::message_text(MessageId::SetMemoryEnvRange,
                                        {{"value", st.ignored_value}, {"range", range_text()}});
    }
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
    const auto budget = (s.auto_mode ? "AUTO = " : "") + fmt_mb(s.budget_bytes);
    const auto ram = !s.ram_bytes
        ? cli::cmdout::message_text(s.auto_mode ? MessageId::SetMemoryFloor : MessageId::SetMemoryUnknown)
        : s.auto_mode
            ? cli::cmdout::message_text(MessageId::SetMemoryRatio,
                  {{"pct", std::to_string(kAutoPercent)}, {"ram", fmt_mb(s.ram_bytes)}})
            : cli::cmdout::message_text(MessageId::SetMemoryRam, {{"ram", fmt_mb(s.ram_bytes)}});
    return cli::cmdout::message_text(MessageId::SetMemorySummary,
        {{"budget", budget}, {"ram", ram}, {"source", s.source}});
}

std::vector<std::string> status_lines() {
    const Snapshot s = snapshot();
    std::vector<std::string> out;
    out.push_back(summary_line());
    if (!s.env_note.empty()) out.push_back(cli::cmdout::message_text(MessageId::SetMemoryNote,
        {{"note", s.env_note}}));
    if (!s.auto_mode && s.ram_bytes && s.budget_bytes > s.ram_bytes / 2)
        out.push_back(cli::cmdout::message_text(MessageId::SetMemoryHalf));
    const auto share = [&](unsigned pct) {
        return fmt_mb(s.budget_bytes / 100 * pct) + " (" + std::to_string(pct) + "%)";
    };
    out.push_back(cli::cmdout::message_text(MessageId::SetMemoryShares,
        {{"work", share(kWorkPct)},
         {"stage", share(kStagingPct)},
         {"buffer", share(kBufferPct)},
         {"reserve", share(kReservePct)}}));
    out.push_back(cli::cmdout::message_text(MessageId::SetMemoryLimits));
    out.push_back(cli::cmdout::message_text(MessageId::SetMemoryDefault,
        {{"size", s.default_auto ? std::string("AUTO") : with_commas(s.default_mb) + " MB"}}));

    const long chunk = cli::Settings::commitChunkRows();
    out.push_back(cli::cmdout::message_text(MessageId::SetMemoryBuffer,
        {{"count", with_commas(dottalk::build::table_buffer::max_changes)}}));
    const auto chunk_size = chunk == 0 ? "OFF" : cli::cmdout::message_text(
        MessageId::SetChunkRows, {{"rows", with_commas(static_cast<std::uint64_t>(chunk))}});
    out.push_back(cli::cmdout::message_text(MessageId::SetMemoryChunk,
        {{"size", chunk_size}, {"source", cli::Settings::commitChunkSource()}}));
    out.push_back(cli::cmdout::message_text(MessageId::SetMemoryBlock,
        {{"size", fmt_mb(cli::bulk::RowSource::kDefaultBlockBytes)}}));

    const auto vcfg = dottalk::vdisk::load_vdisk_config(dottalk::vdisk::default_ini_path());
    if (!vcfg.present || !vcfg.enabled) {
        out.push_back(cli::cmdout::message_text(MessageId::SetMemoryVdiskOff));
    } else {
        const std::uint64_t v = dottalk::vdisk::recommended_budget_bytes(vcfg);
        out.push_back(cli::cmdout::message_text(MessageId::SetMemoryVdisk, {{"size", fmt_mb(v)}}));
        if (s.ram_bytes && (s.budget_bytes + v) > s.ram_bytes / 100 * 60)
            out.push_back(cli::cmdout::message_text(MessageId::SetMemoryWarning,
                {{"size", fmt_mb(s.budget_bytes + v)}}));
    }
    return out;
}

} // namespace cli::membudget
