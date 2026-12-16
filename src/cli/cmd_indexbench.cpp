// @dottalk.file v1
// subsystem: cli
// layer: command
// owns: INDEXBENCH, the SORTED vs BPTREE index benchmark, and its IDXBENCH log
// project: project.x64base.runtime
// lane:
// owner: member.derald
// status: experimental

// src/cli/cmd_indexbench.cpp
//
// INDEXBENCH -- ruling B-k (owner, 2026-12-13: "b-k yes"). Times the CNX index
// under SET INDEXENGINE SORTED and BPTREE at several table sizes, plus a SQLSEL
// full scan under SET PARALLEL <n> workers (owner, same day: "dottalkpp can be
// configured to run with different processor numbers for testing too"), and
// writes one row per engine x size x operation into the x64 table IDXBENCH.
//
// WHAT IS TIMED, stated so nobody reads more into a number than it holds:
//   BUILD   REBUILD of the tag, plus building the session tree under BPTREE.
//   SEEK    one keyed lookup (CnxBackend::walkFrom: tree-direct under BPTREE) per op.
//   RANGE   a lookup, then 100 record numbers read off the order.
//   INSERT  the index half of an APPEND (CnxBackend::upsert).
//   UPDATE  the index half of a REPLACE that moves the key (erase + upsert).
//   DELETE  the index half of a DELETE (CnxBackend::erase).
//   MIXED   90% SEEK / 10% UPDATE, interleaved.
//   SKIP    one step to the next record in index order from a random record
//           (walkAfter under BPTREE; SORTED walks from the top until it sees the
//           record, the path SKIP takes there), a key moved every 10th op.
//   SCAN    SQLSEL COUNT(*) with a range WHERE over the whole table, under
//           SET PARALLEL <workers>. Engine-independent: SQLSEL does not seek CNX.
// The record writes themselves (set + writeCurrent) are NOT inside the timer,
// so the index ops compare the two engines and nothing else. That is the INDEX
// LAYER, not the command: a REPLACE at the prompt also pays parsing, the record
// write and trace output, the same under either engine.
//
// Only the K (character) tag is timed. The commit seam would maintain every
// tag; the benchmark calls the backend directly for the active one.
//
// A SLOWER RESULT IS A LESSON (owner rule, 2026-12-09). Every row where one
// engine loses to the other at the same size and op carries a NOTE saying why,
// and what could improve it.

// @dottalk.usage v1
// owner: DOT|INDEXBENCH
// command: INDEXBENCH
// category: education
// status: experimental
// noargs: run
// effect: mixed
// mutates: edu-idxbench-log scratch-table
// usage-access: INDEXBENCH USAGE
// summary:
//   Benchmark the CNX index under SET INDEXENGINE SORTED and BPTREE across table
//   sizes, plus a SQLSEL scan across SET PARALLEL worker counts, and log one row
//   per engine x size x operation into the x64 table IDXBENCH.
//
// usage:
//   INDEXBENCH
//   INDEXBENCH [ROWS n[,n...]] [OPS n] [ENGINES SORTED,BPTREE] [WORKERS n[,n...]] [SEED n] [LOGDIR dir] [NOLOG]
//   INDEXBENCH USAGE
//
// notes:
//   Defaults: ROWS 1000,10000,100000,1000000  OPS 1000  ENGINES SORTED,BPTREE
//   WORKERS 1  SEED 20261213. Run DO mem first to benchmark in RAM, as a minidb
//   holds it; otherwise the scratch table lives in the DBF slot on disk. The
//   STORAGE column says which. The scratch table IXBENCH is rebuilt per engine
//   and erased at the end. IDXBENCH lives at <DBF_X64>/edu/IDXBENCH.dbf.
//   LOGDIR <dir> writes IDXBENCH there instead (relative to the DBF slot, so
//   under DO mem it stays in RAM; the regression uses that).
//   SET INDEXENGINE and SET PARALLEL are restored afterwards.
//
// risk:
//   mutates_session_settings: no (restored)
//   mutates_table_data: scratch table only
//
// related:
//   SET INDEXENGINE
//   SET PARALLEL
//   IDX

#include "cli/append_fence.hpp"
#include "cli/command_output.hpp"
#include "cli/settings.hpp"
#include "cnx/cnx.hpp"
#include "cnx/cnx_backend.hpp"
#include "common/path_state.hpp"
#include "dottalk/build_stamp.hpp"
#include "shell_api.hpp"
#include "workarea_util.hpp"
#include "workareas.hpp"
#include "xbase.hpp"
#include "xbase/dbf_create.hpp"
#include "xbase/ramfs.hpp"
#include "xindex/index_engine.hpp"

#include <algorithm>
#include <chrono>
#include <cctype>
#include <cstdint>
#include <ctime>
#include <filesystem>
#include <iomanip>
#include <iostream>
#include <map>
#include <random>
#include <sstream>
#include <string>
#include <system_error>
#include <thread>
#include <vector>

namespace fs = std::filesystem;

namespace {

using Clock = std::chrono::steady_clock;
using xindex::engine::IndexEngine;

struct BenchConfig {
    std::vector<std::uint64_t> rows{1000, 10000, 100000, 1000000};
    std::uint64_t ops{1000};
    std::vector<IndexEngine> engines{IndexEngine::Sorted, IndexEngine::Bptree};
    std::vector<int> workers{1};
    std::uint64_t seed{20261213};
    bool log{true};
    std::string log_dir;   // LOGDIR: relative paths resolve under the DBF slot
};

std::string g_log_dir;   // set per run from BenchConfig::log_dir

struct BenchRow {
    std::string engine;     // SORTED / BPTREE / SQLSEL
    std::uint64_t rows{0};
    std::string op;
    std::uint64_t n_ops{0};
    double us_total{0};
    int height{0};
    std::uint64_t nodes{0};
    int workers{1};
    std::string note;
};

std::string upper(std::string s)
{
    for (char& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return s;
}

double us_since(Clock::time_point t0)
{
    return std::chrono::duration<double, std::micro>(Clock::now() - t0).count();
}

bool parse_u64_list(const std::string& tok, std::vector<std::uint64_t>& out)
{
    out.clear();
    std::stringstream ss(tok);
    std::string part;
    while (std::getline(ss, part, ',')) {
        if (part.empty()) return false;
        std::uint64_t n = 0;
        for (char c : part) {
            if (c < '0' || c > '9') return false;
            n = n * 10 + static_cast<std::uint64_t>(c - '0');
            if (n > 100000000ULL) return false;
        }
        if (n == 0) return false;
        out.push_back(n);
    }
    return !out.empty();
}

void print_usage()
{
    cli::cmdout::print_line(
        "Usage: INDEXBENCH [ROWS n[,n...]] [OPS n] [ENGINES SORTED,BPTREE] "
        "[WORKERS n[,n...]] [SEED n] [LOGDIR dir] [NOLOG]");
    cli::cmdout::print_line(
        "  Defaults: ROWS 1000,10000,100000,1000000  OPS 1000  ENGINES SORTED,BPTREE  "
        "WORKERS 1  SEED 20261213. Run DO mem first to benchmark in RAM.");
}

bool parse_args(std::istringstream& in, BenchConfig& cfg, bool& usage)
{
    usage = false;
    std::string tok;
    while (in >> tok) {
        const std::string u = upper(tok);
        if (u == "USAGE" || u == "HELP" || u == "?") { usage = true; return true; }
        if (u == "NOLOG") { cfg.log = false; continue; }
        std::string val;
        if (!(in >> val)) return false;
        if (u == "LOGDIR") {
            cfg.log_dir = val;
        } else if (u == "ROWS") {
            if (!parse_u64_list(val, cfg.rows)) return false;
        } else if (u == "OPS") {
            std::vector<std::uint64_t> v;
            if (!parse_u64_list(val, v) || v.size() != 1) return false;
            cfg.ops = v[0];
        } else if (u == "SEED") {
            std::vector<std::uint64_t> v;
            if (!parse_u64_list(val, v) || v.size() != 1) return false;
            cfg.seed = v[0];
        } else if (u == "WORKERS") {
            std::vector<std::uint64_t> v;
            if (!parse_u64_list(val, v)) return false;
            cfg.workers.clear();
            for (auto w : v) {
                if (w > 64) return false;
                cfg.workers.push_back(static_cast<int>(w));
            }
        } else if (u == "ENGINES") {
            cfg.engines.clear();
            std::stringstream ss(upper(val));
            std::string e;
            while (std::getline(ss, e, ',')) {
                if (e == "SORTED") cfg.engines.push_back(IndexEngine::Sorted);
                else if (e == "BPTREE") cfg.engines.push_back(IndexEngine::Bptree);
                else return false;
            }
            if (cfg.engines.empty()) return false;
        } else {
            return false;
        }
    }
    return true;
}

bool path_exists(const std::string& p)
{
    if (xbase::ramfs::is_virtual(p)) return xbase::ramfs::exists(p);
    std::error_code ec;
    return fs::exists(p, ec);
}

void remove_path(const std::string& p)
{
    if (xbase::ramfs::is_virtual(p)) { (void)xbase::ramfs::erase(p); return; }
    std::error_code ec;
    fs::remove(p, ec);
}

std::string random_key(std::mt19937_64& rng)
{
    // Eight letters from a 12-letter alphabet: enough ties to matter, few
    // enough that a SEEK of a drawn value lands on a run of duplicates.
    static const char kAlpha[] = "ABCDEFGHIJKL";
    std::string k(8, 'A');
    for (char& c : k) c = kAlpha[rng() % 12];
    return k;
}

// The scratch table: RID N(10), K C(12), N N(12). Loaded with the bulk append
// (OI-088), so loading is fast and never touches an index.
bool make_scratch(const std::string& dbf, std::uint64_t n, std::uint64_t seed,
                  std::string& err)
{
    remove_path(dbf);
    std::vector<xbase::dbf_create::FieldSpec> f;
    auto add = [&](const char* name, char type, std::uint32_t len) {
        xbase::dbf_create::FieldSpec s;
        s.name = name;
        s.type = type;
        s.len = len;
        s.dec = 0;
        f.push_back(s);
    };
    add("RID", 'N', 10);
    add("K", 'C', 12);
    add("N", 'N', 12);
    if (!xbase::dbf_create::create_dbf(dbf, f, xbase::dbf_create::Flavor::X64, err)) return false;

    xbase::DbArea a;
    try { a.open(dbf); } catch (const std::exception& e) { err = e.what(); return false; }
    if (!a.isOpen()) { err = "scratch table would not open"; return false; }

    std::mt19937_64 rng(seed);
    bool ok = a.bulkAppendBegin();
    for (std::uint64_t i = 1; ok && i <= n; ++i) {
        ok = a.bulkAppendStageRow()
          && a.set(1, std::to_string(i))
          && a.set(2, random_key(rng))
          && a.set(3, std::to_string(rng() % n))
          && a.bulkAppendCommitRow();
    }
    if (!a.bulkAppendEnd()) ok = false;
    a.close();
    if (!ok) err = "bulk load of the scratch table failed";
    return ok;
}

bool make_cnx(const std::string& cnx, std::string& err)
{
    remove_path(cnx);
    cnxfile::CNXHandle* h = nullptr;
    if (!cnxfile::open(cnx, h) || !h) { err = "cannot create " + cnx; return false; }
    const bool ok = cnxfile::add_tag(h, "K") && cnxfile::add_tag(h, "N");
    cnxfile::close(h);
    if (!ok) err = "cannot add tags to " + cnx;
    return ok;
}

// Quiets the REBUILD/SAVE trace lines the CNX backend prints on std::cout, so
// a million-row run does not drown its own result table.
class CoutMute {
public:
    CoutMute() : old_(std::cout.rdbuf(sink_.rdbuf())) {}
    ~CoutMute() { std::cout.rdbuf(old_); }
    std::string text() const { return sink_.str(); }
private:
    std::ostringstream sink_;
    std::streambuf* old_;
};

bool time_engine(IndexEngine eng, const std::string& dbf, const std::string& cnx,
                 std::uint64_t n, const BenchConfig& cfg,
                 std::vector<BenchRow>& out, std::string& err)
{
    if (!make_scratch(dbf, n, cfg.seed, err)) return false;
    if (!make_cnx(cnx, err)) return false;

    xbase::DbArea a;
    try { a.open(dbf); } catch (const std::exception& e) { err = e.what(); return false; }
    if (!a.isOpen()) { err = "scratch table would not open"; return false; }

    xindex::engine::set(eng);
    const std::string ename = xindex::engine::name(eng);
    std::mt19937_64 rng(cfg.seed ^ 0x9e3779b97f4a7c15ULL);
    auto pick = [&](std::uint64_t hi) { return 1 + rng() % hi; };

    bool ok = true;
    {
        CoutMute mute;
        xindex::CnxBackend be(a, cnx, "K");
        if (!be.open(cnx)) { err = "CNX open failed"; return false; }
        (void)be.selectTag("K");

        auto row = [&](const char* op, std::uint64_t n_ops, double us) {
            BenchRow r;
            r.engine = ename;
            r.rows = n;
            r.op = op;
            r.n_ops = n_ops;
            r.us_total = us;
            std::size_t nodes = 0;
            if (be.treeStats(r.height, nodes)) r.nodes = nodes;
            out.push_back(r);
        };
        auto key_of_rec = [&](std::uint64_t rec) {
            (void)a.gotoRec(static_cast<int>(rec));
            return a.get(2);
        };
        auto edit_key = [&](std::uint64_t rec) {
            (void)a.gotoRec(static_cast<int>(rec));
            (void)a.readCurrent();
            (void)a.set(2, random_key(rng));
            (void)a.writeCurrent();
        };

        // BUILD
        auto t0 = Clock::now();
        try { be.rebuild(); } catch (const std::exception& e) { err = e.what(); return false; }
        (void)be.selectTag("K");
        if (!be.prepareEngine()) { err = "session tree build failed"; return false; }
        row("BUILD", 1, us_since(t0));

        const std::uint64_t m = cfg.ops;
        std::uint64_t live = n;

        // SEEK
        {
            double us = 0;
            for (std::uint64_t i = 0; i < m; ++i) {
                const std::string k = key_of_rec(pick(live));
                auto t = Clock::now();
                (void)be.walkFrom(k, false, [](xindex::RecNo) { return false; });
                us += us_since(t);
            }
            row("SEEK", m, us);
        }
        // RANGE
        {
            double us = 0;
            for (std::uint64_t i = 0; i < m; ++i) {
                const std::string k = key_of_rec(pick(live));
                std::size_t seen = 0;
                auto t = Clock::now();
                (void)be.walkFrom(k, false, [&](xindex::RecNo) { return ++seen < 100; });
                us += us_since(t);
            }
            row("RANGE", m, us);
        }
        // INSERT
        {
            double us = 0;
            for (std::uint64_t i = 0; i < m && ok; ++i) {
                ok = a.appendBlank() && a.readCurrent()
                  && a.set(1, std::to_string(live + 1))
                  && a.set(2, random_key(rng))
                  && a.set(3, std::to_string(rng() % n))
                  && a.writeCurrent();
                if (!ok) break;
                ++live;
                auto t = Clock::now();
                be.upsert(xindex::Key{}, static_cast<xindex::RecNo>(live));
                us += us_since(t);
            }
            row("INSERT", m, us);
        }
        // UPDATE
        {
            double us = 0;
            for (std::uint64_t i = 0; i < m; ++i) {
                const std::uint64_t rec = pick(live);
                auto t = Clock::now();
                be.erase(xindex::Key{}, static_cast<xindex::RecNo>(rec));
                us += us_since(t);
                edit_key(rec);
                t = Clock::now();
                be.upsert(xindex::Key{}, static_cast<xindex::RecNo>(rec));
                us += us_since(t);
            }
            row("UPDATE", m, us);
        }
        // MIXED: 90% SEEK, 10% UPDATE
        {
            double us = 0;
            for (std::uint64_t i = 0; i < m; ++i) {
                const std::uint64_t rec = pick(live);
                if (i % 10 == 9) {
                    auto t = Clock::now();
                    be.erase(xindex::Key{}, static_cast<xindex::RecNo>(rec));
                    us += us_since(t);
                    edit_key(rec);
                    t = Clock::now();
                    be.upsert(xindex::Key{}, static_cast<xindex::RecNo>(rec));
                    us += us_since(t);
                } else {
                    const std::string k = key_of_rec(rec);
                    auto t = Clock::now();
                    (void)be.walkFrom(k, false, [](xindex::RecNo) { return false; });
                    us += us_since(t);
                }
            }
            row("MIXED", m, us);
        }
        // SKIP: one step to the next record in index order, from a random
        // record, the way SKIP does it at the prompt. BPTREE positions on the
        // record in its session tree (walkAfter, O(log n)) and steps once.
        // SORTED has no position lookup (walkAfter is Unsupported), so it
        // takes the fallback SKIP always took: walk the order from the top
        // until the record is seen, then take the next one (O(position)).
        // Every 10th op first moves a key (untimed), so the step runs on an
        // index that is being edited, with no rebuild.
        {
            double us = 0;
            for (std::uint64_t i = 0; i < m; ++i) {
                if (i % 10 == 0) {
                    const std::uint64_t er = pick(live);
                    be.erase(xindex::Key{}, static_cast<xindex::RecNo>(er));
                    edit_key(er);
                    be.upsert(xindex::Key{}, static_cast<xindex::RecNo>(er));
                }
                const auto from = static_cast<xindex::RecNo>(pick(live));
                xindex::RecNo next = 0;
                auto t = Clock::now();
                auto w = be.walkAfter(from, xindex::Key{}, false, [&](xindex::RecNo r) { next = r; return false; });
                if (w != xindex::IIndexBackend::ValueWalk::Walked) {
                    bool seen = false;
                    (void)be.walkAll(false, [&](xindex::RecNo r) {
                        if (seen) { next = r; return false; }
                        if (r == from) seen = true;
                        return true;
                    });
                }
                us += us_since(t);
                (void)next;
            }
            row("SKIP", m, us);
        }
        // DELETE (the index half only; distinct records, so each erase finds one)
        {
            std::vector<std::uint64_t> recs;
            recs.reserve(live);
            for (std::uint64_t r = 1; r <= live; ++r) recs.push_back(r);
            std::shuffle(recs.begin(), recs.end(), rng);
            const std::uint64_t dm = std::min<std::uint64_t>(m, live);
            double us = 0;
            for (std::uint64_t i = 0; i < dm; ++i) {
                auto t = Clock::now();
                be.erase(xindex::Key{}, static_cast<xindex::RecNo>(recs[i]));
                us += us_since(t);
            }
            row("DELETE", dm, us);
        }
        if (be.wasStale()) {
            err = "the index went stale during the run; the numbers are not comparable";
            ok = false;
        }
        be.close();
    }
    a.close();
    remove_path(cnx);
    if (!ok && err.empty()) err = "a scratch record write failed";
    return ok;
}

// SQLSEL scan under SET PARALLEL <w>. Opens the scratch table in a free work
// area so SQLSEL can name it, and closes it again.
bool time_scan(xbase::DbArea& A, const std::string& dbf, std::uint64_t n,
               const BenchConfig& cfg, std::vector<BenchRow>& out, std::string& err)
{
    if (!make_scratch(dbf, n, cfg.seed, err)) return false;
    auto* eng = workareas::shell_engine();
    if (!eng) { err = "no shell engine for the SQLSEL scan"; return false; }
    bool broke = false;
    const int slot = cli::find_free_area_for_current_workspace(broke);
    if (slot < 0) { err = "no free work area for the SQLSEL scan"; return false; }
    xbase::DbArea& sa = eng->area(slot);
    try { sa.open(dbf); } catch (const std::exception& e) { err = e.what(); return false; }
    if (!sa.isOpen()) { err = "scratch table would not open for the scan"; return false; }

    auto& S = cli::Settings::instance();
    const int saved = S.parallel_workers.load();
    const std::uint64_t reps = 5;
    for (int w : cfg.workers) {
        S.parallel_workers.store(w <= 1 ? 0 : w);
        double us = 0;
        std::string seen;
        {
            CoutMute mute;
            for (std::uint64_t i = 0; i < reps; ++i) {
                auto t = Clock::now();
                (void)shell_dispatch_line(
                    A, "SQLSEL SELECT COUNT(*) FROM IXBENCH WHERE K >= 'C' AND K < 'F'");
                us += us_since(t);
            }
            seen = mute.text();
        }
        // A refused statement is fast and would time as a "win". Only a scan
        // that answered counts.
        if (seen.find("not open") != std::string::npos ||
            seen.find("rror") != std::string::npos) {
            S.parallel_workers.store(saved);
            sa.close();
            err = "the SQLSEL scan did not run: " + seen.substr(0, 200);
            return false;
        }
        BenchRow r;
        r.engine = "SQLSEL";
        r.rows = n;
        r.op = "SCAN";
        r.n_ops = reps;
        r.us_total = us;
        r.workers = w <= 1 ? 1 : w;
        out.push_back(r);
    }
    S.parallel_workers.store(saved);
    sa.close();
    return true;
}

// A slower result is a lesson: say why, and what could improve it.
std::string loss_note(const std::string& loser, const std::string& op)
{
    if (loser == "BPTREE") {
        if (op == "BUILD")  return "the tree is bulk-loaded from the sorted order (BPTBULK), but it still reads every record once for its keys on top of the sort; keeping keys in the file would remove those reads";
        if (op == "SEEK" || op == "RANGE")
            return "the tree walks pointer-linked nodes; at this size a flat array's cache locality can still win, and a larger ORDER (fewer, wider nodes) is the lever";
        if (op == "MIXED")  return "the tree pays its edit cost on the 10% writes; check UPDATE at this size for which part of the tree is slow";
        if (op == "SKIP")   return "the tree pays one recno->key lookup and an O(log n) descent per step; at this size walking a short flat array from the top can still be cheaper";
        return "the tree pays node splits/merges and a recno->key map per edit; a larger ORDER or pooled nodes can help at this size";
    }
    if (op == "INSERT" || op == "UPDATE" || op == "DELETE" || op == "MIXED")
        return "the sorted permutation copies the whole array on every edit, O(n); this is the cost the B+tree exists to remove";
    if (op == "SKIP")
        return "the sorted index cannot find a record's place in its order without walking it from the top, so each step is O(position); the tree finds it in O(log n) and steps to the neighbour";
    if (op == "BUILD") return "both engines sort the same way; the difference here is noise or the tree build being skipped";
    if (op == "SEEK" || op == "RANGE")
        return "the sorted index stores no keys, so each probe of its binary search reads a record (about log2(n) reads); the tree keeps its keys in memory";
    return "binary search over a flat array is cache-friendly; at this size it is hard to beat";
}

void add_notes(std::vector<BenchRow>& rows)
{
    std::map<std::pair<std::uint64_t, std::string>, std::vector<BenchRow*>> by;
    for (auto& r : rows) {
        if (r.engine == "SORTED" || r.engine == "BPTREE") by[{r.rows, r.op}].push_back(&r);
    }
    for (auto& kv : by) {
        if (kv.second.size() != 2) continue;
        BenchRow* a = kv.second[0];
        BenchRow* b = kv.second[1];
        const double pa = a->n_ops ? a->us_total / static_cast<double>(a->n_ops) : 0;
        const double pb = b->n_ops ? b->us_total / static_cast<double>(b->n_ops) : 0;
        BenchRow* loser = pa > pb ? a : (pb > pa ? b : nullptr);
        if (loser) loser->note = loss_note(loser->engine, loser->op);
    }
}

std::string stamp_utc()
{
    const std::time_t tt = std::time(nullptr);
    std::tm tm_buf{};
#if defined(_WIN32)
    if (gmtime_s(&tm_buf, &tt) != 0) return {};
#else
    if (gmtime_r(&tt, &tm_buf) == nullptr) return {};
#endif
    std::ostringstream oss;
    oss << std::put_time(&tm_buf, "%Y-%m-%dT%H:%M:%SZ");
    return oss.str();
}

std::string platform_name()
{
#if defined(_WIN32)
    std::string p = "Windows";
#elif defined(__APPLE__)
    std::string p = "macOS";
#else
    std::string p = "Linux";
#endif
#if defined(_MSC_VER)
    p += " MSVC";
#elif defined(__clang__)
    p += " clang";
#elif defined(__GNUC__)
    p += " g++";
#endif
    return p;
}

std::string bench_log_path()
{
    if (!g_log_dir.empty()) {
        fs::path d(g_log_dir);
        if (d.is_relative()) {
            fs::path dbf;
            try { dbf = dottalk::paths::get_slot(dottalk::paths::Slot::DBF); } catch (...) {}
            if (dbf.empty()) return {};
            d = dbf / d;
        }
        return fs::absolute(d / "IDXBENCH.dbf").lexically_normal().string();
    }
    fs::path x64;
    try { x64 = dottalk::paths::get_slot(dottalk::paths::Slot::DBF_X64); }
    catch (...) { return {}; }
    if (x64.empty()) return {};
    return (x64 / "edu" / "IDXBENCH.dbf").string();
}

bool ensure_bench_log(const std::string& p, std::string& err)
{
    if (path_exists(p)) return true;
    if (!xbase::ramfs::is_virtual(p)) {
        std::error_code ec;
        fs::create_directories(fs::path(p).parent_path(), ec);
    }
    std::vector<xbase::dbf_create::FieldSpec> f;
    auto add = [&](const char* name, char type, std::uint32_t len, std::uint8_t dec = 0) {
        xbase::dbf_create::FieldSpec s;
        s.name = name;
        s.type = type;
        s.len = len;
        s.dec = dec;
        f.push_back(s);
    };
    add("RUN_AT", 'C', 20);
    add("ENGINE", 'C', 8);
    add("ROWS", 'N', 12);
    add("OP", 'C', 8);
    add("N_OPS", 'N', 12);
    add("US_TOTAL", 'N', 16, 1);
    add("US_PER_OP", 'N', 14, 3);
    add("HEIGHT", 'N', 4);
    add("NODES", 'N', 12);
    add("WORKERS", 'N', 4);
    add("HWTHREADS", 'N', 4);
    add("STORAGE", 'C', 4);
    add("PLATFORM", 'C', 16);
    add("BUILD", 'C', 40);
    add("NOTE", 'C', 160);
    return xbase::dbf_create::create_dbf(p, f, xbase::dbf_create::Flavor::X64, err);
}

std::string fixed(double v, int dec)
{
    std::ostringstream o;
    o << std::fixed << std::setprecision(dec) << v;
    return o.str();
}

bool write_rows(const std::vector<BenchRow>& rows, const std::string& storage,
                std::string& err)
{
    const std::string p = bench_log_path();
    if (p.empty()) { err = "the DBF_X64 path slot is not set"; return false; }
    if (!ensure_bench_log(p, err)) return false;
    xbase::DbArea a;
    try { a.open(p); } catch (const std::exception& e) { err = e.what(); return false; }
    if (!a.isOpen()) { err = "IDXBENCH would not open"; return false; }
    cli::fence::TableFence fence(a);
    if (!fence.ready) { err = "IDXBENCH locked (" + fence.error + ")"; a.close(); return false; }

    const std::string at = stamp_utc();
    const std::string hw = std::to_string(std::thread::hardware_concurrency());
    const std::string plat = platform_name();
    std::string build = dottalk::build_stamp();
    if (build.size() > 40) build.resize(40);
    bool ok = true;
    for (const auto& r : rows) {
        const double per = r.n_ops ? r.us_total / static_cast<double>(r.n_ops) : 0;
        std::string note = r.note;
        if (note.size() > 160) note.resize(160);
        ok = cli::fence::append_fenced(a) != 0 && a.readCurrent()
          && a.set(1, at) && a.set(2, r.engine) && a.set(3, std::to_string(r.rows))
          && a.set(4, r.op) && a.set(5, std::to_string(r.n_ops))
          && a.set(6, fixed(r.us_total, 1)) && a.set(7, fixed(per, 3))
          && a.set(8, std::to_string(r.height)) && a.set(9, std::to_string(r.nodes))
          && a.set(10, std::to_string(r.workers)) && a.set(11, hw)
          && a.set(12, storage) && a.set(13, plat) && a.set(14, build)
          && a.set(15, note) && a.writeCurrent();
        if (!ok) break;
    }
    a.close();
    if (!ok) err = "an IDXBENCH row did not write";
    return ok;
}

} // namespace

void cmd_INDEXBENCH(xbase::DbArea& A, std::istringstream& in)
{
    BenchConfig cfg;
    bool usage = false;
    if (!parse_args(in, cfg, usage)) { print_usage(); return; }
    if (usage) { print_usage(); return; }
    g_log_dir = cfg.log_dir;

    fs::path dbf_dir, idx_dir;
    try {
        dbf_dir = dottalk::paths::get_slot(dottalk::paths::Slot::DBF);
        idx_dir = dottalk::paths::get_slot(dottalk::paths::Slot::INDEXES);
    } catch (...) {}
    if (dbf_dir.empty() || idx_dir.empty()) {
        cli::cmdout::print_info("INDEXBENCH", "the DBF and INDEXES path slots must be set");
        return;
    }
    const std::string dbf = fs::absolute(dbf_dir / "IXBENCH.dbf").lexically_normal().string();
    const std::string cnx = fs::absolute(idx_dir / "IXBENCH.cnx").lexically_normal().string();
    const std::string storage = xbase::ramfs::is_virtual(dbf) ? "RAM" : "DISK";

    const IndexEngine saved_engine = xindex::engine::get();
    std::vector<BenchRow> rows;
    std::string err;
    bool ok = true;

    cli::cmdout::print_line("INDEXBENCH: storage " + storage + ", " +
                            std::to_string(cfg.ops) + " ops per measurement, seed " +
                            std::to_string(cfg.seed));
    for (std::uint64_t n : cfg.rows) {
        for (IndexEngine e : cfg.engines) {
            cli::cmdout::print_line("INDEXBENCH: " + std::to_string(n) + " rows, " +
                                    xindex::engine::name(e));
            if (!time_engine(e, dbf, cnx, n, cfg, rows, err)) { ok = false; break; }
        }
        if (!ok) break;
        cli::cmdout::print_line("INDEXBENCH: " + std::to_string(n) + " rows, SQLSEL scan");
        if (!time_scan(A, dbf, n, cfg, rows, err)) { ok = false; break; }
    }
    xindex::engine::set(saved_engine);
    remove_path(dbf);
    remove_path(cnx);

    if (!ok) {
        cli::cmdout::print_info("INDEXBENCH", "stopped: " + err);
        return;
    }

    add_notes(rows);

    std::ostringstream hdr;
    hdr << std::left << std::setw(8) << "ENGINE" << std::right << std::setw(10) << "ROWS"
        << "  " << std::left << std::setw(7) << "OP" << std::right << std::setw(8) << "N_OPS"
        << std::setw(14) << "US/OP" << std::setw(7) << "HEIGHT" << std::setw(8) << "WORKERS"
        << "  NOTE";
    cli::cmdout::print_line(hdr.str());
    for (const auto& r : rows) {
        const double per = r.n_ops ? r.us_total / static_cast<double>(r.n_ops) : 0;
        std::ostringstream o;
        o << std::left << std::setw(8) << r.engine << std::right << std::setw(10) << r.rows
          << "  " << std::left << std::setw(7) << r.op << std::right << std::setw(8) << r.n_ops
          << std::setw(14) << fixed(per, 3) << std::setw(7) << r.height
          << std::setw(8) << r.workers << "  " << (r.note.empty() ? "" : "*");
        cli::cmdout::print_line(o.str());
    }
    cli::cmdout::print_line("  * = this engine lost here; the NOTE column in IDXBENCH says why.");

    if (cfg.log) {
        std::string werr;
        if (write_rows(rows, storage, werr)) {
            cli::cmdout::print_line("INDEXBENCH: " + std::to_string(rows.size()) +
                                    " row(s) written to " + bench_log_path());
        } else {
            cli::cmdout::print_info("INDEXBENCH", "results printed but not logged: " + werr);
        }
    }
}
