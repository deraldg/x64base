// @dottalk.file v1
// subsystem: xindex
// layer: header
// owns: the in-memory B+tree (BPlusTree) and its BPT2 stream format
// project: project.x64base.runtime
// lane:
// owner: member.derald
// status: supported
//
// Provenance: first committed by Derald Grimwood on 2025-08-16 (06ba79e93), with
// no source named; mostly rewritten from 2026-12-13 (55a1e4889). An earlier note
// here credited an open-source library from about 1992. No trace of one was found,
// and the owner agreed (2026-12-23) that the memory could have been of the book
// credited in the 1993 C index, "The C Toolbox" by William Hunt (CREDITS.md).
//
// CHANGES 2026-12-13 (owner ruling B-a: fix in place; step 1 of
// BPTREE_REUSE_IDX_MINIDB_SCOPING_V1). Each one fixes a defect measured by
// reading the 2025 version; the oracle test src/tests/test_bptree_oracle.cpp
// checks every one against std::set.
//   1. ORDERING UNIT IS (key, recno). Duplicate keys are ordered by record
//      number, the tie-break CNX's stable_sort produces, so every entry has one
//      place in the tree and erase finds it by descent. Before, duplicates were
//      unordered and an erase scanned only the first leaf it reached.
//   2. SEPARATOR DESCENT. A split copies the right leaf's first entry up, so an
//      entry equal to a separator lives in the RIGHT child; descent now uses
//      upper_bound. Before, lower_bound sent it left and erase of a separator key
//      failed without a word.
//   3. DELETE REBALANCES. Borrow from a sibling, else merge, at every level, and
//      the root collapses. Before, erase never merged, leaves went empty, and
//      seekGE (which looked one leaf ahead) could miss keys after deletes.
//   4. CURSOR. first/last/lowerBound with next/prev over a doubly linked leaf
//      chain. Before there was only seekGE returning one recno.
//   5. 64-BIT RECORD NUMBERS (xindex::RecNo), was int32.
//   6. COMPARATOR PARAMETER. BasicBPlusTree<Less>; BPlusTree uses byte order
//      (KeyLess). A counting comparator lets the EDU IDX lab report honest
//      comparison counts (step 2).
//   7. BPT2 STREAM. Big-endian like BPT1, with 64-bit recnos and prev links;
//      written compacted. load() still reads BPT1 (by re-inserting its leaf
//      entries) and refuses a damaged BPT2 rather than loading it.
//   8. struct Key REMOVED. It collided with xindex::Key in key_common.hpp, so
//      no translation unit could include both headers.
//   9. (step 2) KEY-TYPE PARAMETER. BasicBPlusTree<Less, K>; K defaults to the
//      byte key. The EDU IDX lab stores row positions (K = uint32_t) and
//      compares them through its one counted comparison. save()/load() are for
//      the byte key only. levels() gives a read-only view for IDX SHOW TREE.
//      Minimum order lowered from 8 to 4 so a lesson can show splits on a
//      handful of rows (fill rules hold from 4 up; the oracle test runs 4 and 5).
//
// Iterators (Cursor) are invalidated by insert, erase, clear and load.

#pragma once

#include "xindex/key_common.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <istream>
#include <iterator>
#include <optional>
#include <ostream>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

namespace xindex {

template <class Less = KeyLess, class K = Key>
class BasicBPlusTree {
public:
    static constexpr int kMinOrder = 4;
    static constexpr int kMaxOrder = 1 << 16;
    static constexpr std::uint32_t kMaxKeyBytes = 1u << 16;

    struct Stats {
        std::uint64_t splits = 0;
        std::uint64_t merges = 0;
        std::uint64_t borrows = 0;
    };

    explicit BasicBPlusTree(int order = 64, Less less = Less{})
        : order_(std::clamp(order, kMinOrder, kMaxOrder)), less_(std::move(less))
    {
        clear();
    }

    void clear()
    {
        nodes_.clear();
        free_.clear();
        size_ = 0;
        stats_ = Stats{};
        root_ = newNode_(true);
    }

    // Adds (k, v). False, and nothing changes, when that exact pair is present.
    bool insert(const K& k, RecNo v)
    {
        std::optional<Split> sp;
        if (!insertRec_(root_, k, v, sp)) return false;
        if (sp) {
            const int r = newNode_(false);
            Node& R = nodes_[static_cast<std::size_t>(r)];
            R.entries.push_back(std::move(sp->sep));
            R.children = {root_, sp->right};
            root_ = r;
        }
        ++size_;
        return true;
    }

    // Bottom-up build (BPTBULK, scoping doc section 13). Replaces the whole
    // tree with `sorted`, which must be STRICTLY ascending in this tree's own
    // (key, recno) order; otherwise returns false and the tree is unchanged.
    // One pass, no splits: leaves are cut into the fewest groups of at most
    // order_ entries and the entries spread evenly over them, so every
    // non-root node holds at least minFill_() and verify() holds as for a
    // tree grown by insert(). Each separator is the first entry of the
    // subtree to its right, the same convention splitLeaf_ uses.
    bool bulkLoad(const std::vector<std::pair<K, RecNo>>& sorted)
    {
        for (std::size_t i = 1; i < sorted.size(); ++i) {
            if (!entLess_(sorted[i - 1].first, sorted[i - 1].second,
                          sorted[i].first, sorted[i].second))
                return false;
        }
        clear();
        if (sorted.empty()) return true;

        const std::size_t cap = static_cast<std::size_t>(order_);
        // Group sizes for n items: fewest groups of <= cap, spread evenly.
        auto groups = [cap](std::size_t n) {
            const std::size_t g = (n + cap - 1) / cap;
            std::vector<std::size_t> sz(g, n / g);
            for (std::size_t i = 0; i < n % g; ++i) ++sz[i];
            return sz;
        };

        // Level 0: leaves. root_ from clear() is reused as the first leaf.
        std::vector<int> level;          // node ids, left to right
        std::vector<Entry> lowest;       // first entry of each node's subtree
        {
            std::size_t at = 0;
            int prev = -1;
            for (const std::size_t n : groups(sorted.size())) {
                const int id = level.empty() ? root_ : newNode_(true);
                Node& L = node_(id);
                L.entries.reserve(n);
                for (std::size_t j = 0; j < n; ++j, ++at)
                    L.entries.push_back(Entry{sorted[at].first, sorted[at].second});
                L.prev = prev;
                if (prev >= 0) node_(prev).next = id;
                prev = id;
                level.push_back(id);
                lowest.push_back(L.entries.front());
            }
        }

        // Internal levels until one node is left.
        while (level.size() > 1) {
            std::vector<int> up;
            std::vector<Entry> upLowest;
            std::size_t at = 0;
            for (const std::size_t n : groups(level.size())) {
                const int id = newNode_(false);
                Node& P = node_(id);
                P.children.assign(level.begin() + static_cast<std::ptrdiff_t>(at),
                                  level.begin() + static_cast<std::ptrdiff_t>(at + n));
                P.entries.reserve(n - 1);
                for (std::size_t j = 1; j < n; ++j) P.entries.push_back(lowest[at + j]);
                up.push_back(id);
                upLowest.push_back(lowest[at]);
                at += n;
            }
            level.swap(up);
            lowest.swap(upLowest);
        }
        root_ = level.front();
        size_ = sorted.size();
        return true;
    }

    // Removes (k, v). False when that exact pair is not present.
    bool erase(const K& k, RecNo v)
    {
        if (!eraseRec_(root_, k, v)) return false;
        --size_;
        Node& root = node_(root_);
        if (!root.leaf && root.children.size() == 1) {
            const int old = root_;
            root_ = root.children[0];
            freeNode_(old);
        }
        return true;
    }

    bool contains(const K& k, RecNo v) const
    {
        const Cursor c = lowerBoundEntry_(k, v);
        return c.valid() && !entLess_(k, v, c.key(), c.value());
    }

    // Record number of the first entry whose key is >= target, as in 2025.
    std::optional<RecNo> seekGE(const K& target) const
    {
        const Cursor c = lowerBound(target);
        if (!c.valid()) return std::nullopt;
        return c.value();
    }

    std::size_t size() const noexcept { return size_; }
    bool empty() const noexcept { return size_ == 0; }
    int order() const noexcept { return order_; }
    std::size_t nodeCount() const noexcept { return nodes_.size() - free_.size(); }
    const Stats& stats() const noexcept { return stats_; }
    const Less& less() const noexcept { return less_; }

    int height() const
    {
        int h = 1;
        for (int n = root_; !node_(n).leaf; n = node_(n).children.front()) ++h;
        return h;
    }

    class Cursor {
    public:
        Cursor() = default;
        bool valid() const noexcept { return t_ != nullptr && leaf_ >= 0; }
        const K& key() const { return t_->node_(leaf_).entries[idx_].key; }
        RecNo value() const { return t_->node_(leaf_).entries[idx_].val; }

        void next()
        {
            if (!valid()) return;
            const Node& n = t_->node_(leaf_);
            if (++idx_ < n.entries.size()) return;
            leaf_ = n.next;
            idx_ = 0;
        }

        void prev()
        {
            if (!valid()) return;
            if (idx_ > 0) { --idx_; return; }
            leaf_ = t_->node_(leaf_).prev;
            if (leaf_ >= 0) idx_ = t_->node_(leaf_).entries.size() - 1;
        }

    private:
        friend class BasicBPlusTree;
        Cursor(const BasicBPlusTree* t, int leaf, std::size_t idx) : t_(t), leaf_(leaf), idx_(idx) {}
        const BasicBPlusTree* t_ = nullptr;
        int leaf_ = -1;
        std::size_t idx_ = 0;
    };

    Cursor first() const
    {
        int n = root_;
        while (!node_(n).leaf) n = node_(n).children.front();
        return node_(n).entries.empty() ? Cursor{} : Cursor(this, n, 0);
    }

    Cursor last() const
    {
        int n = root_;
        while (!node_(n).leaf) n = node_(n).children.back();
        const auto& E = node_(n).entries;
        return E.empty() ? Cursor{} : Cursor(this, n, E.size() - 1);
    }

    // First entry whose key is not below target (any record number).
    Cursor lowerBound(const K& target) const { return lowerBoundEntry_(target, 0); }
    // First entry not below the exact pair (k, v): the entry itself when it
    // is present (tree walk from a record, scoping doc section 16).
    Cursor lowerBound(const K& k, RecNo v) const { return lowerBoundEntry_(k, v); }

    // Read-only picture of the tree, root level first, nodes left to right.
    // An internal node lists its separators; a leaf lists its entries.
    struct NodeView {
        bool leaf = true;
        std::vector<const K*> keys;
        std::vector<RecNo> values;
    };
    std::vector<std::vector<NodeView>> levels() const
    {
        std::vector<std::vector<NodeView>> out;
        std::vector<int> cur{root_};
        while (!cur.empty()) {
            std::vector<NodeView> row;
            std::vector<int> nxt;
            for (int id : cur) {
                const Node& n = node_(id);
                NodeView v;
                v.leaf = n.leaf;
                for (const Entry& e : n.entries) {
                    v.keys.push_back(&e.key);
                    v.values.push_back(e.val);
                }
                nxt.insert(nxt.end(), n.children.begin(), n.children.end());
                row.push_back(std::move(v));
            }
            out.push_back(std::move(row));
            cur = std::move(nxt);
        }
        return out;
    }

    // Full structural check: ordering and separator bounds, node fill, equal leaf
    // depth, the leaf chain both ways, entry count, and no leaked or shared node.
    bool verify(std::string* why = nullptr) const
    {
        auto fail = [&](const char* msg) {
            if (why) *why = msg;
            return false;
        };
        if (root_ < 0 || static_cast<std::size_t>(root_) >= nodes_.size() || !node_(root_).live)
            return fail("root id out of range or freed");

        std::vector<char> seen(nodes_.size(), 0);
        std::vector<int> leaves;
        std::size_t counted = 0;
        std::size_t reached = 0;
        int leafDepth = -1;
        const char* err = nullptr;

        struct Frame { int id; const Entry* lo; const Entry* hi; int depth; };
        std::vector<Frame> stack{{root_, nullptr, nullptr, 1}};
        while (!stack.empty() && !err) {
            const Frame f = stack.back();
            stack.pop_back();
            if (f.id < 0 || static_cast<std::size_t>(f.id) >= nodes_.size()) { err = "child id out of range"; break; }
            if (seen[static_cast<std::size_t>(f.id)]) { err = "node reached twice"; break; }
            seen[static_cast<std::size_t>(f.id)] = 1;
            ++reached;
            const Node& n = node_(f.id);
            if (!n.live) { err = "freed node is reachable"; break; }
            const bool isRoot = (f.id == root_);
            for (std::size_t i = 0; i < n.entries.size(); ++i) {
                const Entry& e = n.entries[i];
                if (i > 0 && !entLess_(n.entries[i - 1], e)) { err = "entries out of order"; break; }
                if (f.lo && entLess_(e, *f.lo)) { err = "entry below its lower separator"; break; }
                if (f.hi && !entLess_(e, *f.hi)) { err = "entry not below its upper separator"; break; }
            }
            if (err) break;
            if (n.leaf) {
                if (!n.children.empty()) { err = "leaf has children"; break; }
                if (n.entries.size() > static_cast<std::size_t>(order_)) { err = "leaf over order"; break; }
                if (!isRoot && n.entries.size() < minFill_()) { err = "leaf under minimum fill"; break; }
                if (leafDepth < 0) leafDepth = f.depth;
                else if (leafDepth != f.depth) { err = "leaves at different depths"; break; }
                counted += n.entries.size();
                leaves.push_back(f.id);
            } else {
                if (n.children.size() != n.entries.size() + 1) { err = "child count is not separators + 1"; break; }
                if (n.children.size() > static_cast<std::size_t>(order_)) { err = "internal node over order"; break; }
                if (n.children.size() < (isRoot ? 2u : minFill_())) { err = "internal node under minimum fill"; break; }
                // Push right to left so leaves are collected left to right.
                for (std::size_t i = n.children.size(); i-- > 0;) {
                    const Entry* lo = (i == 0) ? f.lo : &n.entries[i - 1];
                    const Entry* hi = (i == n.entries.size()) ? f.hi : &n.entries[i];
                    stack.push_back(Frame{n.children[i], lo, hi, f.depth + 1});
                }
            }
        }
        if (err) return fail(err);
        if (counted != size_) return fail("entry count does not match size()");
        if (reached != nodeCount()) return fail("unreachable live node (leak)");
        for (std::size_t i = 0; i < leaves.size(); ++i) {
            const Node& L = node_(leaves[i]);
            const int wantPrev = (i == 0) ? -1 : leaves[i - 1];
            const int wantNext = (i + 1 == leaves.size()) ? -1 : leaves[i + 1];
            if (L.prev != wantPrev || L.next != wantNext) return fail("leaf chain does not match tree order");
        }
        return true;
    }

    // BPT2: every integer big-endian, byte by byte, so the stream is the same on
    // every host. Nodes are renumbered in breadth-first order (root = 0), so a
    // saved tree carries no freed slots.
    //   u32 'BPT2' | u32 order | u64 size | u32 nodeCount
    //   per node: u8 leaf | u32 entryCount | entries: u32 keyLen, key, u64 recno
    //             leaf: i32 next, i32 prev | internal: entryCount+1 x i32 child
    void save(std::ostream& os) const
    {
        static_assert(std::is_same_v<K, Key>, "BPT2 streams carry byte keys only");
        std::vector<int> order;
        std::vector<int> newId(nodes_.size(), -1);
        order.push_back(root_);
        newId[static_cast<std::size_t>(root_)] = 0;
        for (std::size_t i = 0; i < order.size(); ++i) {
            for (int c : node_(order[i]).children) {
                newId[static_cast<std::size_t>(c)] = static_cast<int>(order.size());
                order.push_back(c);
            }
        }
        auto remap = [&](int id) { return id < 0 ? -1 : newId[static_cast<std::size_t>(id)]; };

        putU32_(os, kMagicBpt2);
        putU32_(os, static_cast<std::uint32_t>(order_));
        putU64_(os, size_);
        putU32_(os, static_cast<std::uint32_t>(order.size()));
        for (int id : order) {
            const Node& n = node_(id);
            os.put(static_cast<char>(n.leaf ? 1 : 0));
            putU32_(os, static_cast<std::uint32_t>(n.entries.size()));
            for (const Entry& e : n.entries) {
                putU32_(os, static_cast<std::uint32_t>(e.key.size()));
                if (!e.key.empty())
                    os.write(reinterpret_cast<const char*>(e.key.data()),
                             static_cast<std::streamsize>(e.key.size()));
                putU64_(os, e.val);
            }
            if (n.leaf) {
                putU32_(os, static_cast<std::uint32_t>(remap(n.next)));
                putU32_(os, static_cast<std::uint32_t>(remap(n.prev)));
            } else {
                for (int c : n.children) putU32_(os, static_cast<std::uint32_t>(remap(c)));
            }
        }
    }

    // Reads BPT2, or the 2025 BPT1 stream. Strong guarantee: on any throw the
    // tree is unchanged.
    void load(std::istream& is)
    {
        static_assert(std::is_same_v<K, Key>, "BPT2 streams carry byte keys only");
        const std::uint32_t magic = getU32_(is);
        BasicBPlusTree t(order_, less_);
        if (magic == kMagicBpt1) t.loadBpt1_(is);
        else if (magic == kMagicBpt2) t.loadBpt2_(is);
        else throw std::runtime_error("BPlusTree: bad magic");
        swap_(t);
    }

private:
    static constexpr std::uint32_t kMagicBpt1 = 0x42505431u;  // "BPT1"
    static constexpr std::uint32_t kMagicBpt2 = 0x42505432u;  // "BPT2"

    struct Entry {
        K key;
        RecNo val = 0;
    };

    struct Node {
        bool leaf = true;
        bool live = true;
        std::vector<Entry> entries;   // leaf: the data; internal: separators
        std::vector<int> children;    // internal only: entries.size() + 1
        int next = -1;                // leaf chain
        int prev = -1;
    };

    struct Split {
        Entry sep;
        int right;
    };

    int order_;
    Less less_;
    std::vector<Node> nodes_;
    std::vector<int> free_;
    int root_ = -1;
    std::size_t size_ = 0;
    Stats stats_{};

    std::size_t minFill_() const noexcept { return static_cast<std::size_t>(order_ / 2); }

    Node& node_(int id) { return nodes_[static_cast<std::size_t>(id)]; }
    const Node& node_(int id) const { return nodes_[static_cast<std::size_t>(id)]; }

    bool entLess_(const K& ak, RecNo av, const K& bk, RecNo bv) const
    {
        if (less_(ak, bk)) return true;
        if (less_(bk, ak)) return false;
        return av < bv;
    }
    bool entLess_(const Entry& a, const Entry& b) const { return entLess_(a.key, a.val, b.key, b.val); }

    // Child that holds (k, v): the number of separators <= (k, v).
    std::size_t childIndex_(const Node& n, const K& k, RecNo v) const
    {
        auto it = std::upper_bound(n.entries.begin(), n.entries.end(), 0,
            [&](int, const Entry& s) { return entLess_(k, v, s.key, s.val); });
        return static_cast<std::size_t>(it - n.entries.begin());
    }

    // First leaf entry not below (k, v).
    std::size_t leafLower_(const Node& n, const K& k, RecNo v) const
    {
        auto it = std::lower_bound(n.entries.begin(), n.entries.end(), 0,
            [&](const Entry& e, int) { return entLess_(e.key, e.val, k, v); });
        return static_cast<std::size_t>(it - n.entries.begin());
    }

    Cursor lowerBoundEntry_(const K& k, RecNo v) const
    {
        int n = root_;
        while (!node_(n).leaf) n = node_(n).children[childIndex_(node_(n), k, v)];
        const std::size_t i = leafLower_(node_(n), k, v);
        if (i < node_(n).entries.size()) return Cursor(this, n, i);
        // Past this leaf's end: the answer is the next leaf's first entry. No
        // non-root leaf is ever empty, so one step is enough.
        const int nx = node_(n).next;
        return nx < 0 ? Cursor{} : Cursor(this, nx, 0);
    }

    int newNode_(bool leaf)
    {
        int id;
        if (!free_.empty()) {
            id = free_.back();
            free_.pop_back();
            node_(id) = Node{};
        } else {
            id = static_cast<int>(nodes_.size());
            nodes_.emplace_back();
        }
        node_(id).leaf = leaf;
        return id;
    }

    void freeNode_(int id)
    {
        node_(id) = Node{};
        node_(id).live = false;
        free_.push_back(id);
    }

    // nodes_ may reallocate inside newNode_, so no Node& is held across one.
    bool insertRec_(int id, const K& k, RecNo v, std::optional<Split>& out)
    {
        if (node_(id).leaf) {
            auto& E = node_(id).entries;
            const std::size_t i = leafLower_(node_(id), k, v);
            if (i < E.size() && !entLess_(k, v, E[i].key, E[i].val)) return false;
            E.insert(E.begin() + static_cast<std::ptrdiff_t>(i), Entry{k, v});
            if (E.size() > static_cast<std::size_t>(order_)) out = splitLeaf_(id);
            return true;
        }
        const std::size_t ci = childIndex_(node_(id), k, v);
        std::optional<Split> sub;
        if (!insertRec_(node_(id).children[ci], k, v, sub)) return false;
        if (sub) {
            Node& n = node_(id);
            n.entries.insert(n.entries.begin() + static_cast<std::ptrdiff_t>(ci), std::move(sub->sep));
            n.children.insert(n.children.begin() + static_cast<std::ptrdiff_t>(ci + 1), sub->right);
            if (n.children.size() > static_cast<std::size_t>(order_)) out = splitInternal_(id);
        }
        return true;
    }

    Split splitLeaf_(int id)
    {
        const int r = newNode_(true);
        Node& L = node_(id);
        Node& R = node_(r);
        const std::size_t mid = L.entries.size() / 2;
        R.entries.assign(std::make_move_iterator(L.entries.begin() + static_cast<std::ptrdiff_t>(mid)),
                         std::make_move_iterator(L.entries.end()));
        L.entries.resize(mid);
        R.next = L.next;
        R.prev = id;
        if (L.next >= 0) node_(L.next).prev = r;
        L.next = r;
        ++stats_.splits;
        return Split{R.entries.front(), r};
    }

    Split splitInternal_(int id)
    {
        const int r = newNode_(false);
        Node& P = node_(id);
        Node& R = node_(r);
        const std::size_t keep = P.children.size() / 2;  // children left behind
        Entry up = std::move(P.entries[keep - 1]);
        R.entries.assign(std::make_move_iterator(P.entries.begin() + static_cast<std::ptrdiff_t>(keep)),
                         std::make_move_iterator(P.entries.end()));
        R.children.assign(P.children.begin() + static_cast<std::ptrdiff_t>(keep), P.children.end());
        P.entries.resize(keep - 1);
        P.children.resize(keep);
        ++stats_.splits;
        return Split{std::move(up), r};
    }

    bool underfull_(int id) const
    {
        const Node& n = node_(id);
        return (n.leaf ? n.entries.size() : n.children.size()) < minFill_();
    }

    // A separator left behind by an erase still partitions correctly (everything
    // left stays below it, everything right stays at or above it), so erase only
    // touches separators when it borrows or merges.
    bool eraseRec_(int id, const K& k, RecNo v)
    {
        if (node_(id).leaf) {
            auto& E = node_(id).entries;
            const std::size_t i = leafLower_(node_(id), k, v);
            if (i >= E.size() || entLess_(k, v, E[i].key, E[i].val)) return false;
            E.erase(E.begin() + static_cast<std::ptrdiff_t>(i));
            return true;
        }
        const std::size_t ci = childIndex_(node_(id), k, v);
        const int child = node_(id).children[ci];
        if (!eraseRec_(child, k, v)) return false;
        if (underfull_(child)) fixChild_(id, ci);
        return true;
    }

    void fixChild_(int pid, std::size_t ci)
    {
        Node& P = node_(pid);
        const int c = P.children[ci];
        const int left = ci > 0 ? P.children[ci - 1] : -1;
        const int right = ci + 1 < P.children.size() ? P.children[ci + 1] : -1;
        const bool leaf = node_(c).leaf;
        auto fill = [&](int id) { return leaf ? node_(id).entries.size() : node_(id).children.size(); };

        if (left >= 0 && fill(left) > minFill_()) {
            Node& C = node_(c);
            Node& L = node_(left);
            if (leaf) {
                C.entries.insert(C.entries.begin(), std::move(L.entries.back()));
                L.entries.pop_back();
                P.entries[ci - 1] = C.entries.front();
            } else {
                C.entries.insert(C.entries.begin(), std::move(P.entries[ci - 1]));
                C.children.insert(C.children.begin(), L.children.back());
                P.entries[ci - 1] = std::move(L.entries.back());
                L.entries.pop_back();
                L.children.pop_back();
            }
            ++stats_.borrows;
        } else if (right >= 0 && fill(right) > minFill_()) {
            Node& C = node_(c);
            Node& R = node_(right);
            if (leaf) {
                C.entries.push_back(std::move(R.entries.front()));
                R.entries.erase(R.entries.begin());
                P.entries[ci] = R.entries.front();
            } else {
                C.entries.push_back(std::move(P.entries[ci]));
                C.children.push_back(R.children.front());
                P.entries[ci] = std::move(R.entries.front());
                R.entries.erase(R.entries.begin());
                R.children.erase(R.children.begin());
            }
            ++stats_.borrows;
        } else if (left >= 0) {
            merge_(pid, ci - 1);
        } else {
            merge_(pid, ci);
        }
    }

    // Folds children[i + 1] into children[i] and drops separator i.
    void merge_(int pid, std::size_t i)
    {
        Node& P = node_(pid);
        const int li = P.children[i];
        const int ri = P.children[i + 1];
        Node& L = node_(li);
        Node& R = node_(ri);
        if (L.leaf) {
            for (auto& e : R.entries) L.entries.push_back(std::move(e));
            L.next = R.next;
            if (R.next >= 0) node_(R.next).prev = li;
        } else {
            L.entries.push_back(std::move(P.entries[i]));
            for (auto& e : R.entries) L.entries.push_back(std::move(e));
            L.children.insert(L.children.end(), R.children.begin(), R.children.end());
        }
        P.entries.erase(P.entries.begin() + static_cast<std::ptrdiff_t>(i));
        P.children.erase(P.children.begin() + static_cast<std::ptrdiff_t>(i + 1));
        freeNode_(ri);
        ++stats_.merges;
    }

    void swap_(BasicBPlusTree& o) noexcept
    {
        std::swap(order_, o.order_);
        std::swap(nodes_, o.nodes_);
        std::swap(free_, o.free_);
        std::swap(root_, o.root_);
        std::swap(size_, o.size_);
        std::swap(stats_, o.stats_);
    }

    [[noreturn]] static void damaged_() { throw std::runtime_error("BPlusTree: damaged node table"); }

    static Key getKey_(std::istream& is, std::uint32_t len)
    {
        if (len > kMaxKeyBytes) throw std::runtime_error("BPlusTree: bad key length");
        Key k(len);
        if (len) {
            is.read(reinterpret_cast<char*>(k.data()), static_cast<std::streamsize>(len));
            if (!is) eof_();
        }
        return k;
    }

    // 2025 layout: i32 order, i32 root, i32 N; per node u8 leaf, i32 next,
    // i32 keyCount, keys (i32 len + bytes), then leaf: keyCount x i32 value,
    // internal: i32 childCount + children. Its internal links followed the old
    // (defective) separator rule and it kept orphaned nodes after a root
    // collapse, so only the leaf entries are trusted: they are re-inserted.
    void loadBpt1_(std::istream& is)
    {
        const std::int32_t ord = static_cast<std::int32_t>(getU32_(is));
        (void)getU32_(is);  // root id: not needed, see above
        const std::int32_t n = static_cast<std::int32_t>(getU32_(is));
        if (ord < 1 || n < 0) damaged_();
        BasicBPlusTree t(ord, less_);
        for (std::int32_t i = 0; i < n; ++i) {
            const bool leaf = getU8_(is) != 0;
            (void)getU32_(is);  // next
            const std::int32_t kc = static_cast<std::int32_t>(getU32_(is));
            if (kc < 0) damaged_();
            std::vector<Key> keys;
            for (std::int32_t j = 0; j < kc; ++j) {
                const std::int32_t len = static_cast<std::int32_t>(getU32_(is));
                if (len < 0) throw std::runtime_error("BPlusTree: bad key length");
                keys.push_back(getKey_(is, static_cast<std::uint32_t>(len)));
            }
            if (leaf) {
                for (std::int32_t j = 0; j < kc; ++j) {
                    const std::int32_t val = static_cast<std::int32_t>(getU32_(is));
                    if (val < 0) damaged_();
                    t.insert(keys[static_cast<std::size_t>(j)], static_cast<RecNo>(val));
                }
            } else {
                const std::int32_t cc = static_cast<std::int32_t>(getU32_(is));
                if (cc < 0) damaged_();
                for (std::int32_t j = 0; j < cc; ++j) (void)getU32_(is);
            }
        }
        swap_(t);
    }

    void loadBpt2_(std::istream& is)
    {
        const std::uint32_t ord = getU32_(is);
        if (ord < static_cast<std::uint32_t>(kMinOrder) || ord > static_cast<std::uint32_t>(kMaxOrder)) damaged_();
        const std::uint64_t sz = getU64_(is);
        const std::uint32_t n = getU32_(is);
        if (n == 0) damaged_();
        order_ = static_cast<int>(ord);
        nodes_.clear();
        free_.clear();
        auto link = [&](std::uint32_t raw) {
            const std::int32_t id = static_cast<std::int32_t>(raw);
            if (id < -1 || id >= static_cast<std::int64_t>(n)) damaged_();
            return static_cast<int>(id);
        };
        for (std::uint32_t i = 0; i < n; ++i) {
            Node nd;
            nd.leaf = getU8_(is) != 0;
            const std::uint32_t ec = getU32_(is);
            if (ec > ord) damaged_();
            for (std::uint32_t j = 0; j < ec; ++j) {
                Entry e;
                e.key = getKey_(is, getU32_(is));
                e.val = getU64_(is);
                nd.entries.push_back(std::move(e));
            }
            if (nd.leaf) {
                nd.next = link(getU32_(is));
                nd.prev = link(getU32_(is));
            } else {
                for (std::uint32_t j = 0; j <= ec; ++j) {
                    const int c = link(getU32_(is));
                    if (c < 0) damaged_();
                    nd.children.push_back(c);
                }
            }
            nodes_.push_back(std::move(nd));
        }
        root_ = 0;
        size_ = static_cast<std::size_t>(sz);
        if (!verify()) damaged_();
    }

    static void putU32_(std::ostream& os, std::uint32_t v)
    {
        const char b[4] = {static_cast<char>((v >> 24) & 0xFF), static_cast<char>((v >> 16) & 0xFF),
                           static_cast<char>((v >> 8) & 0xFF), static_cast<char>(v & 0xFF)};
        os.write(b, 4);
    }
    static void putU64_(std::ostream& os, std::uint64_t v)
    {
        putU32_(os, static_cast<std::uint32_t>(v >> 32));
        putU32_(os, static_cast<std::uint32_t>(v & 0xFFFFFFFFu));
    }

    [[noreturn]] static void eof_() { throw std::runtime_error("BPlusTree: unexpected end of stream"); }

    static std::uint8_t getU8_(std::istream& is)
    {
        const int c = is.get();
        if (c == std::char_traits<char>::eof()) eof_();
        return static_cast<std::uint8_t>(c);
    }
    static std::uint32_t getU32_(std::istream& is)
    {
        unsigned char b[4];
        is.read(reinterpret_cast<char*>(b), 4);
        if (!is) eof_();
        return (static_cast<std::uint32_t>(b[0]) << 24) | (static_cast<std::uint32_t>(b[1]) << 16) |
               (static_cast<std::uint32_t>(b[2]) << 8) | static_cast<std::uint32_t>(b[3]);
    }
    static std::uint64_t getU64_(std::istream& is)
    {
        const std::uint64_t hi = getU32_(is);
        return (hi << 32) | getU32_(is);
    }
};

using BPlusTree = BasicBPlusTree<>;

} // namespace xindex
