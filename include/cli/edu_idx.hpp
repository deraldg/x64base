// @dottalk.file v1
// subsystem: cli
// layer: header
// owns: EDU IDX teaching index lab: SORT [BPTREE [ORDER n] | STABLE], IDX SHOW <tag> TREE
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

#pragma once

#include "xbase.hpp"
#include "xindex/sort_key.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace dottalk::edu_idx {

// EDU IDX: memory-only educational index laboratory.
//
// This subsystem is orthogonal to persistent index families.
// It is a teaching cousin of INX/CNX/CDX, not a persistent backend.
//
// EDU IDX must not:
//   - write index files
//   - open INX/CNX/CDX files
//   - implement IIndexBackend
//   - register with IndexManager
//   - participate in SET ORDER, REINDEX, or WORKSPACE restore
//   - silently alter production table order
//
// It exists to teach sorting, searching, timing, and index concepts.

// ADDING A SORT ALGORITHM (the lab is meant to grow):
//   1. add a value here,
//   2. write a sort function in src/edu/edu_idx.cpp that compares ONLY through
//      less_entry and moves through counted_swap/counted_move (so the counts
//      are honest and KEYS TYPED/TEXT applies without the algorithm knowing),
//   3. add ONE row to kAlgorithms in src/edu/edu_idx.cpp.
// Parsing, IDX ALGOS, the run log and the IDXORACLE regression all read that
// table, so nothing else has to be taught the new name. IDXORACLE goes red
// until its script exercises the new algorithm; that is deliberate.
enum class SortAlgo {
    Std,
    Bubble,
    Stable,   // std::stable_sort: what INDEX ON, SORT, CNX and native CDX use
    Bptree    // insert every key into a B+tree, read the leaf chain (step 2)
};

// The B+tree order (fan-out) used by SORT BPTREE when IDX ON gives no ORDER <n>.
inline constexpr int kDefaultTreeOrder = 64;
inline constexpr int kMinTreeOrder = 4;
inline constexpr int kMaxTreeOrder = 4096;

struct AlgoInfo {
    SortAlgo algo;
    const char* name;      // canonical name: IDX ON ... SORT <name>
    const char* summary;   // one line for IDX ALGOS
};

enum class SortDirection {
    Asc,
    Desc
};

// How keys compare (owner ruling 2026-12-08, "1 typed keys for lessons").
//   Typed: the engine's own ordering rules, shared with CNX through
//          xindex/sort_key.hpp -- numbers as numbers, dates as dates, C keys
//          trimmed and case-blind, NULL first, then blank. The default.
//   Text:  the raw stored text compared byte for byte, the way IDX worked
//          before. Kept on purpose for the lesson: 9 sorts after 100.
enum class KeyMode {
    Typed,
    Text
};

struct Entry {
    std::string key;                  // the key as stored (TEXT compares this)
    uint32_t recno = 0;
    xindex::sortkey::Entry typed{};   // the derived key (TYPED compares this)
};

struct AlgoStats {
    std::string name;
    uint64_t comparisons = 0;
    uint64_t swaps = 0;
    uint64_t moves = 0;
    uint64_t elapsed_us = 0;
    // Tree methods only (tree_order == 0 for every other method).
    int tree_order = 0;
    int tree_height = 0;
    uint64_t tree_nodes = 0;
    uint64_t tree_splits = 0;
};

// IDX SHOW <tag> TREE: the tree as it stood after the build, root level
// first. Each node is the trimmed key text of its separators (internal) or of
// its entries with record numbers (leaf). Kept only for tree methods.
struct TreeLevel {
    bool leaf = false;
    std::vector<std::vector<std::string>> nodes;
};

struct BuildStats {
    int32_t records_scanned = 0;
    int32_t records_indexed = 0;
    int32_t deleted_skipped = 0;
    uint64_t elapsed_us = 0;   // total build: scan + normalize + sort + direction
    AlgoStats sort;            // sort-only timing/counters
};

struct MemoryIndex {
    std::string tag;
    std::string expr;
    std::vector<Entry> entries;

    uint16_t keylen = 0;
    char ftype = 0;
    int32_t rec_count_snapshot = 0;

    SortAlgo sort_algo = SortAlgo::Std;
    SortDirection direction = SortDirection::Asc;
    KeyMode key_mode = KeyMode::Typed;
    int tree_order = 0;               // SORT BPTREE only

    BuildStats build;
    std::vector<TreeLevel> tree;      // SORT BPTREE only
};

struct IndexSummary {
    std::string tag;
    std::string expr;
    std::string sort_algo;
    std::string direction;
    uint32_t entries = 0;
    uint64_t build_us = 0;
};

struct BuildRequest {
    std::string field_token;
    std::string tag;
    SortAlgo sort_algo = SortAlgo::Std;
    SortDirection direction = SortDirection::Asc;
    KeyMode key_mode = KeyMode::Typed;
    int tree_order = 0;               // ORDER <n>; 0 = default (tree methods only)
};

// True for the methods that take ORDER <n>.
bool is_tree_algo(SortAlgo algo);

struct BuildResult {
    bool ok = false;
    bool replaced = false;
    std::string message;
    std::string tag;
    BuildStats build;
};

// Every algorithm the lab knows, in IDX ALGOS order.
std::vector<AlgoInfo> algorithms();

std::string to_string(SortAlgo algo);
std::string to_string(SortDirection direction);
std::string to_string(KeyMode mode);

bool parse_sort_algo(const std::string& token, SortAlgo& out);
bool parse_direction(const std::string& token, SortDirection& out);
bool parse_key_mode(const std::string& token, KeyMode& out);

BuildResult build_and_store(xbase::DbArea& area, const BuildRequest& request);

const MemoryIndex* find_index(const std::string& tag);
std::vector<IndexSummary> list_indexes();

// The run log (IDXRUNS): one x64 row per successful IDX ON. Session state;
// ON by default. TO <dir> points it somewhere else for this session (the
// regression specs use the sandbox). Empty dir means the default:
// <DBF_X64 slot>/edu.
bool run_log_enabled();
void set_run_log_enabled(bool on);
std::string run_log_dir();
void set_run_log_dir(const std::string& dir);
std::string run_log_path();

// Append one row for `idx`, built over `table`. False with *err set when the
// row did not land; the build itself is unaffected.
bool append_run_log(const MemoryIndex& idx, const std::string& table, std::string* err);

bool drop_index(const std::string& tag);
void drop_all_indexes();

} // namespace dottalk::edu_idx