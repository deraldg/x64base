// @dottalk.file v1
// subsystem: edu
// layer: command
// owns: 
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

// @dottalk.usage v1
// owner: EDU|IDX_BACKEND
// command: IDX
// category: education-index-helper
// status: backend-helper
// noargs: n/a
// effect: in-memory-index-support
// mutates: in-memory-index-state
// usage-access: owned-by cmd_idx.cpp
// summary:
//   Backend/helper implementation for the educational memory-only IDX command.
//
// usage:
//   Runtime IDX command behavior and usage are owned by src/cli/cmd_idx.cpp.
//   This file provides dottalk::edu_idx support functions and should not define
//   a second command surface.
//
// notes:
//   Keep command dispatch and usage text centralized in cmd_idx.cpp to avoid
//   drift between the shell command and backend helper.
//   Key modes (2026-12-08, owner ruling "typed keys for lessons"): TYPED, the
//   default, derives each entry's key through xindex/sort_key.hpp, the same
//   ordering rules CNX uses; TEXT keeps the raw stored text for the lesson.
//   The KEYS TYPED|TEXT syntax itself is documented in cmd_idx.cpp.
//   Sort algorithms (IDX ... SORT <algo>): STD, BUBBLE, STABLE (also STABLESORT,
//   STABLE_SORT) and BPTREE (also BPLUSTREE, B+TREE; ORDER <n> applies to BPTREE
//   only). The table lives here; the syntax is documented in cmd_idx.cpp.
//
// risk:
//   mutates_table_data: no
//   mutates_in_memory_index_state: yes through backend API
//

#include "cli/edu_idx.hpp"

#include "xindex/bptree.hpp"
#include "xindex/null_key.hpp"
#include "xindex/sort_key.hpp"

#include <algorithm>
#include <chrono>
#include <cctype>
#include <cstdint>
#include <sstream>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace dottalk::edu_idx {
namespace {

using Clock = std::chrono::steady_clock;

std::unordered_map<std::string, MemoryIndex> g_indexes;

std::string upper_copy(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(),
        [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    return s;
}

std::string trim_copy(const std::string& s) {
    const std::string ws = " \t\r\n";
    const std::size_t b = s.find_first_not_of(ws);
    if (b == std::string::npos) return std::string();
    const std::size_t e = s.find_last_not_of(ws);
    return s.substr(b, e - b + 1);
}

std::string canon_tag(const std::string& tag) {
    return upper_copy(trim_copy(tag));
}

bool is_hashnum(const std::string& tok, int& out) {
    if (tok.size() < 2 || tok[0] != '#') return false;
    for (std::size_t i = 1; i < tok.size(); ++i) {
        if (!std::isdigit(static_cast<unsigned char>(tok[i]))) return false;
    }
    try {
        out = std::stoi(tok.substr(1));
    } catch (...) {
        return false;
    }
    return true;
}

int resolve_field_index(const xbase::DbArea& area, const std::string& tok) {
    int n = 0;
    if (is_hashnum(tok, n)) {
        return (n >= 1 && n <= area.fieldCount()) ? n : -1;
    }

    const std::string want = upper_copy(trim_copy(tok));
    const auto& fields = area.fields();
    for (std::size_t i = 0; i < fields.size(); ++i) {
        if (upper_copy(fields[i].name) == want) {
            return static_cast<int>(i + 1);
        }
    }
    return -1;
}

std::string normalize_key(std::string key, const xbase::FieldDef& fd) {
    if (fd.type == 'C' || fd.type == 'c') {
        key = upper_copy(std::move(key));
        const std::size_t want = static_cast<std::size_t>(fd.length);
        if (key.size() > want) {
            key.resize(want);
        } else if (key.size() < want) {
            key.append(want - key.size(), ' ');
        }
    }
    return key;
}

uint64_t elapsed_us(Clock::time_point a, Clock::time_point b) {
    return static_cast<uint64_t>(
        std::chrono::duration_cast<std::chrono::microseconds>(b - a).count());
}

class CursorGuard {
public:
    explicit CursorGuard(xbase::DbArea& area)
        : area_(&area) {
        try {
            saved_ = area.recno();
            active_ = area.isOpen() && saved_ >= 1 && saved_ <= area.recCount();
        } catch (...) {
            active_ = false;
        }
    }

    ~CursorGuard() {
        if (!active_ || !area_) return;
        try {
            if (area_->gotoRec(saved_)) {
                (void)area_->readCurrent();
            }
        } catch (...) {
        }
    }

    CursorGuard(const CursorGuard&) = delete;
    CursorGuard& operator=(const CursorGuard&) = delete;

private:
    xbase::DbArea* area_ = nullptr;
    int32_t saved_ = 0;
    bool active_ = false;
};

// THE ONE COMPARISON. Every algorithm calls this and nothing else to order two
// entries, so each call is one counted comparison and KEYS TYPED/TEXT is decided
// here, not in the algorithm. sort_entries sets the mode for the duration of
// one build; the lab is single-threaded, like the shell that drives it.
struct CompareMode {
    KeyMode mode = KeyMode::Typed;
    xindex::sortkey::Kind kind = xindex::sortkey::Kind::Other;
};
CompareMode g_compare;

bool less_entry(const Entry& a, const Entry& b, AlgoStats& stats) {
    ++stats.comparisons;
    if (g_compare.mode == KeyMode::Typed) {
        return xindex::sortkey::less(a.typed, b.typed, g_compare.kind);
    }
    if (a.key == b.key) return a.recno < b.recno;
    return a.key < b.key;
}

void counted_swap(Entry& a, Entry& b, AlgoStats& stats) {
    using std::swap;
    swap(a, b);
    ++stats.swaps;
}

void sort_std(std::vector<Entry>& entries, AlgoStats& stats) {
    std::sort(entries.begin(), entries.end(),
        [&stats](const Entry& a, const Entry& b) {
            return less_entry(a, b, stats);
        });
}

void sort_stable(std::vector<Entry>& entries, AlgoStats& stats) {
    std::stable_sort(entries.begin(), entries.end(),
        [&stats](const Entry& a, const Entry& b) {
            return less_entry(a, b, stats);
        });
}

void sort_bubble(std::vector<Entry>& entries, AlgoStats& stats) {
    const std::size_t n = entries.size();
    if (n < 2) return;

    for (std::size_t i = 0; i < n; ++i) {
        bool swapped = false;
        for (std::size_t j = 0; j + 1 < n - i; ++j) {
            if (less_entry(entries[j + 1], entries[j], stats)) {
                counted_swap(entries[j], entries[j + 1], stats);
                swapped = true;
            }
        }
        if (!swapped) break;
    }
}

// SORT BPTREE. The tree holds row POSITIONS (into entries) as keys and record
// numbers as values, and orders positions through less_entry, so every
// comparison the tree makes is counted and KEYS TYPED/TEXT apply unchanged.
// Equal keys fall back to record number inside the tree, the same tie-break
// CNX's stable_sort gives. Building is one insert per row in scan order; the
// sorted order is the leaf chain read left to right, which is n moves.
// g_tree_order is set by sort_entries for one build, like g_compare.
int g_tree_order = kDefaultTreeOrder;
std::vector<TreeLevel>* g_tree_out = nullptr;

struct PositionLess {
    const std::vector<Entry>* entries;
    AlgoStats* stats;
    bool operator()(std::uint32_t a, std::uint32_t b) const {
        return less_entry((*entries)[a], (*entries)[b], *stats);
    }
};

std::string trimmed_key(const std::string& k) {
    std::string t = k;
    while (!t.empty() && t.back() == ' ') t.pop_back();
    while (!t.empty() && t.front() == ' ') t.erase(t.begin());
    return t;
}

void sort_bptree(std::vector<Entry>& entries, AlgoStats& stats) {
    using Tree = xindex::BasicBPlusTree<PositionLess, std::uint32_t>;
    Tree tree(g_tree_order, PositionLess{&entries, &stats});
    for (std::size_t i = 0; i < entries.size(); ++i) {
        tree.insert(static_cast<std::uint32_t>(i), entries[i].recno);
    }

    stats.tree_order = tree.order();
    stats.tree_height = tree.height();
    stats.tree_nodes = tree.nodeCount();
    stats.tree_splits = tree.stats().splits;

    if (g_tree_out) {
        g_tree_out->clear();
        for (const auto& level : tree.levels()) {
            TreeLevel out;
            out.leaf = !level.empty() && level.front().leaf;
            for (const auto& node : level) {
                std::vector<std::string> keys;
                for (std::size_t j = 0; j < node.keys.size(); ++j) {
                    std::string text = trimmed_key(entries[*node.keys[j]].key);
                    if (node.leaf) text += "#" + std::to_string(node.values[j]);
                    keys.push_back(std::move(text));
                }
                out.nodes.push_back(std::move(keys));
            }
            g_tree_out->push_back(std::move(out));
        }
    }

    std::vector<Entry> sorted;
    sorted.reserve(entries.size());
    for (auto c = tree.first(); c.valid(); c.next()) {
        sorted.push_back(std::move(entries[c.key()]));
        ++stats.moves;
    }
    entries = std::move(sorted);
}

// THE ALGORITHM TABLE. One row per algorithm; parsing, IDX ALGOS, the run log
// and the IDXORACLE regression all read it. Aliases are extra spellings
// accepted by IDX ON ... SORT; the canonical name is always accepted too.
using SortFn = void (*)(std::vector<Entry>&, AlgoStats&);

struct AlgoRow {
    SortAlgo algo;
    const char* name;
    const char* aliases[4];
    SortFn sort;
    const char* summary;
};

const AlgoRow kAlgorithms[] = {
    { SortAlgo::Std,    "STD",    { "STDSORT", "STD_SORT", "STANDARD", nullptr },
      sort_std,    "C++ std::sort baseline (counts vary by compiler)" },
    { SortAlgo::Bubble, "BUBBLE", { "BUBBLESORT", "BUBBLE_SORT", nullptr, nullptr },
      sort_bubble, "classroom bubble sort, stops early when a pass makes no swap" },
    { SortAlgo::Stable, "STABLE", { "STABLESORT", "STABLE_SORT", nullptr, nullptr },
      sort_stable, "C++ std::stable_sort, what INDEX ON, SORT and CNX use (counts vary by compiler)" },
    { SortAlgo::Bptree, "BPTREE", { "BPLUSTREE", "B+TREE", nullptr, nullptr },
      sort_bptree, "insert each key into a B+tree, read the leaves; ORDER <n> sets fan-out" },
};

const AlgoRow* find_algo(SortAlgo algo) {
    for (const auto& row : kAlgorithms) {
        if (row.algo == algo) return &row;
    }
    return nullptr;
}

void sort_entries(std::vector<Entry>& entries, SortAlgo algo, KeyMode mode,
                  xindex::sortkey::Kind kind, int tree_order,
                  std::vector<TreeLevel>* tree_out, BuildStats& build) {
    g_compare = CompareMode{mode, kind};
    g_tree_order = tree_order > 0 ? tree_order : kDefaultTreeOrder;
    g_tree_out = tree_out;
    build.sort = AlgoStats{};
    build.sort.name = to_string(algo);

    const AlgoRow* row = find_algo(algo);
    if (!row) row = &kAlgorithms[0];

    const auto t0 = Clock::now();
    row->sort(entries, build.sort);
    const auto t1 = Clock::now();
    build.sort.elapsed_us = elapsed_us(t0, t1);
    g_tree_out = nullptr;
}

std::string unknown_field_message(const xbase::DbArea& area, const std::string& tok) {
    std::ostringstream out;
    out << "IDX: unknown field '" << tok << "'.";
    if (!area.fields().empty()) {
        out << " Available:";
        for (const auto& fd : area.fields()) {
            out << ' ' << fd.name;
        }
    }
    return out.str();
}

} // namespace

std::vector<AlgoInfo> algorithms() {
    std::vector<AlgoInfo> out;
    for (const auto& row : kAlgorithms) {
        out.push_back(AlgoInfo{row.algo, row.name, row.summary});
    }
    return out;
}

std::string to_string(SortAlgo algo) {
    const AlgoRow* row = find_algo(algo);
    return row ? row->name : "STD";
}

bool is_tree_algo(SortAlgo algo) {
    return algo == SortAlgo::Bptree;
}

std::string to_string(KeyMode mode) {
    return mode == KeyMode::Text ? "TEXT" : "TYPED";
}

bool parse_key_mode(const std::string& token, KeyMode& out) {
    const std::string t = upper_copy(trim_copy(token));
    if (t == "TYPED") { out = KeyMode::Typed; return true; }
    if (t == "TEXT")  { out = KeyMode::Text;  return true; }
    return false;
}

std::string to_string(SortDirection direction) {
    switch (direction) {
        case SortDirection::Desc: return "DESC";
        case SortDirection::Asc:
        default: return "ASC";
    }
}

bool parse_sort_algo(const std::string& token, SortAlgo& out) {
    const std::string t = upper_copy(trim_copy(token));
    for (const auto& row : kAlgorithms) {
        bool hit = (t == row.name);
        for (const char* alias : row.aliases) {
            if (alias && t == alias) hit = true;
        }
        if (hit) {
            out = row.algo;
            return true;
        }
    }
    return false;
}

bool parse_direction(const std::string& token, SortDirection& out) {
    const std::string t = upper_copy(trim_copy(token));
    if (t == "ASC" || t == "ASCEND" || t == "ASCENDING") {
        out = SortDirection::Asc;
        return true;
    }
    if (t == "DESC" || t == "DESCEND" || t == "DESCENDING") {
        out = SortDirection::Desc;
        return true;
    }
    return false;
}

BuildResult build_and_store(xbase::DbArea& area, const BuildRequest& request) {
    BuildResult result{};

    if (!area.isOpen()) {
        result.message = "IDX: no table open.";
        return result;
    }

    if (trim_copy(request.field_token).empty()) {
        result.message = "IDX: missing field token.";
        return result;
    }

    if (trim_copy(request.tag).empty()) {
        result.message = "IDX: missing TAG name.";
        return result;
    }

    const int fld = resolve_field_index(area, request.field_token);
    if (fld < 1) {
        result.message = unknown_field_message(area, request.field_token);
        return result;
    }

    const auto& fields = area.fields();
    const auto& fd = fields[static_cast<std::size_t>(fld - 1)];

    CursorGuard restore(area);

    MemoryIndex idx{};
    idx.tag = trim_copy(request.tag);
    idx.expr = request.field_token;
    idx.keylen = static_cast<uint16_t>(fd.length);
    idx.ftype = fd.type;
    idx.rec_count_snapshot = area.recCount();
    idx.sort_algo = request.sort_algo;
    idx.direction = request.direction;
    idx.key_mode = request.key_mode;
    if (is_tree_algo(request.sort_algo)) {
        idx.tree_order = request.tree_order > 0 ? request.tree_order : kDefaultTreeOrder;
    } else if (request.tree_order > 0) {
        result.message = "ORDER applies to SORT BPTREE only.";
        return result;
    }
    const xindex::sortkey::Kind kind = xindex::sortkey::kind_for_field_type(fd.type);

    const auto build_t0 = Clock::now();

    const int32_t total = area.recCount();
    idx.build.records_scanned = total;
    if (total > 0) {
        idx.entries.reserve(static_cast<std::size_t>(total));
    }

    for (int32_t rn = 1; rn <= total; ++rn) {
        if (!area.gotoRec(rn)) continue;
        if (!area.readCurrent()) continue;

        if (area.isDeleted()) {
            ++idx.build.deleted_skipped;
            continue;
        }

        std::string raw = area.get(fld);
        Entry e{};
        e.recno = static_cast<uint32_t>(rn);
        e.typed = xindex::sortkey::derive(raw, kind, static_cast<std::uint64_t>(rn),
                                          xindex::nullkey::cell_is_null(area, fld));
        e.key = normalize_key(std::move(raw), fd);
        idx.entries.push_back(std::move(e));
    }

    idx.build.records_indexed = static_cast<int32_t>(idx.entries.size());

    sort_entries(idx.entries, request.sort_algo, request.key_mode, kind, idx.tree_order,
                 is_tree_algo(request.sort_algo) ? &idx.tree : nullptr, idx.build);

    if (request.direction == SortDirection::Desc) {
        std::reverse(idx.entries.begin(), idx.entries.end());
    }

    const auto build_t1 = Clock::now();
    idx.build.elapsed_us = elapsed_us(build_t0, build_t1);

    const std::string key = canon_tag(idx.tag);
    result.replaced = (g_indexes.find(key) != g_indexes.end());

    result.tag = idx.tag;
    result.build = idx.build;

    g_indexes[key] = std::move(idx);

    result.ok = true;
    result.message = result.replaced ? "IDX: memory index replaced." : "IDX: memory index created.";
    return result;
}

const MemoryIndex* find_index(const std::string& tag) {
    const auto it = g_indexes.find(canon_tag(tag));
    if (it == g_indexes.end()) return nullptr;
    return &it->second;
}

std::vector<IndexSummary> list_indexes() {
    std::vector<IndexSummary> out;
    out.reserve(g_indexes.size());

    for (const auto& kv : g_indexes) {
        const MemoryIndex& idx = kv.second;
        IndexSummary s{};
        s.tag = idx.tag;
        s.expr = idx.expr;
        s.sort_algo = to_string(idx.sort_algo);
        s.direction = to_string(idx.direction);
        s.entries = static_cast<uint32_t>(idx.entries.size());
        s.build_us = idx.build.elapsed_us;
        out.push_back(std::move(s));
    }

    std::sort(out.begin(), out.end(),
        [](const IndexSummary& a, const IndexSummary& b) {
            return upper_copy(a.tag) < upper_copy(b.tag);
        });

    return out;
}

bool drop_index(const std::string& tag) {
    return g_indexes.erase(canon_tag(tag)) != 0;
}

void drop_all_indexes() {
    g_indexes.clear();
}

} // namespace dottalk::edu_idx