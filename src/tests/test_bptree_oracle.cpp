// @dottalk.file v1
// subsystem: tests
// layer: test
// owns:
// project: project.x64base.runtime
// lane: bptree_reuse
// owner: member.derald
// status: supported

// Step 1 of BPTREE_REUSE_IDX_MINIDB_SCOPING_V1 (owner ruling B-a, 2026-12-13).
// The in-memory B+tree in include/xindex/bptree.hpp checked against an
// independent reference, std::set<(key, recno)>, which orders entries the same
// way the tree claims to. After EVERY operation the tree must pass verify() and
// agree with the reference on size; periodically the whole forward and backward
// order and random lowerBound probes are compared too.
//
// Covers: duplicate keys across many leaves, erase of separator keys (the 2025
// defect), deletes down to empty, borrow/merge at every level, BPT2 save/load
// round trip, BPT1 (2025 stream) read, refusal of a damaged or truncated stream.
#include "xindex/bptree.hpp"

#include <cstdint>
#include <cstdio>
#include <random>
#include <set>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

using xindex::BPlusTree;
using xindex::Key;
using xindex::RecNo;
using Oracle = std::set<std::pair<Key, RecNo>>;

namespace {

int g_fail = 0;

void check(bool ok, const std::string& what)
{
    if (!ok) {
        ++g_fail;
        std::fprintf(stderr, "FAIL: %s\n", what.c_str());
    }
}

void checkTree(const BPlusTree& t, const std::string& ctx)
{
    std::string why;
    if (!t.verify(&why)) check(false, ctx + ": verify: " + why);
}

Key key(unsigned v, unsigned width)
{
    Key k(width);
    for (unsigned i = width; i-- > 0;) {
        k[i] = static_cast<std::uint8_t>(v & 0xFF);
        v >>= 8;
    }
    return k;
}

void compareAll(const BPlusTree& t, const Oracle& o, const std::string& ctx)
{
    check(t.size() == o.size(), ctx + ": size");
    auto it = o.begin();
    std::size_t n = 0;
    for (auto c = t.first(); c.valid(); c.next(), ++it, ++n) {
        if (it == o.end() || c.key() != it->first || c.value() != it->second) {
            check(false, ctx + ": forward order differs at " + std::to_string(n));
            return;
        }
    }
    check(it == o.end(), ctx + ": forward walk short");
    auto rit = o.rbegin();
    for (auto c = t.last(); c.valid(); c.prev(), ++rit) {
        if (rit == o.rend() || c.key() != rit->first || c.value() != rit->second) {
            check(false, ctx + ": backward order differs");
            return;
        }
    }
    check(rit == o.rend(), ctx + ": backward walk short");
}

void probe(const BPlusTree& t, const Oracle& o, const Key& target, const std::string& ctx)
{
    const auto want = o.lower_bound({target, 0});
    const auto c = t.lowerBound(target);
    if (want == o.end()) {
        check(!c.valid(), ctx + ": lowerBound past end should be invalid");
        check(!t.seekGE(target).has_value(), ctx + ": seekGE past end");
        return;
    }
    check(c.valid() && c.key() == want->first && c.value() == want->second, ctx + ": lowerBound");
    const auto s = t.seekGE(target);
    check(s.has_value() && *s == want->second, ctx + ": seekGE");
}

// Random inserts and erases over a small key space, so duplicates pile up.
void randomRun(int order, unsigned seed, int ops, unsigned keySpace, unsigned recSpace)
{
    const std::string ctx = "random order=" + std::to_string(order) + " seed=" + std::to_string(seed);
    BPlusTree t(order);
    Oracle o;
    std::mt19937 rng(seed);
    for (int i = 0; i < ops; ++i) {
        const Key k = key(static_cast<unsigned>(rng() % keySpace), 2);
        const RecNo v = rng() % recSpace;
        // Grow for the first 60% of the run, then shrink, so both halves of the
        // structure (split and merge) get a long workout.
        const bool doInsert = (rng() % 100) < (i < ops * 6 / 10 ? 70u : 25u);
        if (doInsert) {
            const bool fresh = o.insert({k, v}).second;
            check(t.insert(k, v) == fresh, ctx + ": insert return");
        } else {
            const bool had = o.erase({k, v}) == 1;
            check(t.erase(k, v) == had, ctx + ": erase return");
        }
        check(t.contains(k, v) == (o.count({k, v}) == 1), ctx + ": contains");
        checkTree(t, ctx + " op " + std::to_string(i));
        if (i % 97 == 0) {
            compareAll(t, o, ctx);
            probe(t, o, key(static_cast<unsigned>(rng() % (keySpace + 2)), 2), ctx);
        }
        if (g_fail) return;
    }
    compareAll(t, o, ctx + " end");
    // Drain to empty.
    while (!o.empty()) {
        const auto e = *o.begin();
        o.erase(o.begin());
        check(t.erase(e.first, e.second), ctx + ": drain erase");
        checkTree(t, ctx + " drain");
        if (g_fail) return;
    }
    check(t.empty() && t.height() == 1 && t.nodeCount() == 1, ctx + ": empty tree is one leaf");
    check(t.stats().splits > 0 && t.stats().merges > 0 && t.stats().borrows > 0,
          ctx + ": run split, merged and borrowed");
    check(!t.first().valid() && !t.last().valid(), ctx + ": empty cursors invalid");
}

// The 2025 defect: erase of a key equal to a separator went to the wrong child.
void separatorErase()
{
    for (int order : {4, 5, 8, 9, 16}) {
        BPlusTree t(order);
        const unsigned n = 2000;
        for (unsigned i = 0; i < n; ++i) t.insert(key(i, 4), i);
        checkTree(t, "separator build");
        check(t.height() >= 3, "separator build is at least three levels");
        for (unsigned i = 0; i < n; ++i) {
            if (!t.erase(key(i, 4), i)) {
                check(false, "separator erase of " + std::to_string(i) + " order " + std::to_string(order));
                return;
            }
        }
        checkTree(t, "separator drained");
        check(t.empty(), "separator drained empty");
        check(t.stats().merges > 0 && t.stats().splits > 0, "separator run split and merged");
    }
    // Descending deletes walk the tree from the right edge.
    BPlusTree t(8);
    for (unsigned i = 0; i < 500; ++i) t.insert(key(i, 4), i);
    for (unsigned i = 500; i-- > 0;) check(t.erase(key(i, 4), i), "descending erase");
    checkTree(t, "descending drained");
    check(t.empty(), "descending drained empty");
}

void roundTrip()
{
    BPlusTree t(16);
    Oracle o;
    std::mt19937 rng(7);
    for (int i = 0; i < 3000; ++i) {
        const Key k = key(static_cast<unsigned>(rng() % 400), 3);
        const RecNo v = (static_cast<RecNo>(rng()) << 20) ^ rng();  // above 2^32 too
        if (o.insert({k, v}).second) t.insert(k, v);
    }
    for (int i = 0; i < 1000; ++i) {  // leave freed slots, which save compacts
        const auto e = *o.begin();
        o.erase(o.begin());
        t.erase(e.first, e.second);
    }
    std::stringstream ss;
    t.save(ss);
    const std::string bytes = ss.str();
    check(bytes.substr(0, 4) == "BPT2", "BPT2 magic");

    BPlusTree u(64);
    std::istringstream in(bytes);
    u.load(in);
    checkTree(u, "BPT2 loaded");
    check(u.order() == 16, "BPT2 keeps order");
    check(u.nodeCount() <= t.nodeCount(), "BPT2 is compacted");
    compareAll(u, o, "BPT2 round trip");

    std::stringstream again;
    u.save(again);
    check(again.str() == bytes, "BPT2 save is deterministic");

    // A truncated stream is refused and leaves the target unchanged.
    for (std::size_t cut : {std::size_t{3}, std::size_t{10}, bytes.size() / 2, bytes.size() - 1}) {
        BPlusTree w(8);
        w.insert(key(1, 1), 1);
        std::istringstream bad(bytes.substr(0, cut));
        bool threw = false;
        try { w.load(bad); } catch (const std::exception&) { threw = true; }
        check(threw, "truncated BPT2 at " + std::to_string(cut) + " throws");
        check(w.size() == 1 && w.contains(key(1, 1), 1), "failed load leaves tree unchanged");
    }

    // A damaged child link is refused.
    std::string broken = bytes;
    // The root is node 0, written first after the 20-byte header. Flip a byte
    // inside it; whatever it hits, the result must not load as a valid tree
    // that differs from the original without a throw.
    broken[22] = static_cast<char>(broken[22] ^ 0x7F);
    BPlusTree w;
    std::istringstream bad(broken);
    bool threw = false;
    try { w.load(bad); } catch (const std::exception&) { threw = true; }
    check(threw, "damaged BPT2 throws");

    std::istringstream junk("NOPE....");
    threw = false;
    try { w.load(junk); } catch (const std::exception&) { threw = true; }
    check(threw, "bad magic throws");
}

// Writes the 2025 BPT1 layout by hand: i32 order, root, N; per node u8 leaf,
// i32 next, i32 keyCount, keys (i32 len + bytes), leaf values or i32 childCount
// + children. All big-endian.
void put32(std::string& s, std::int32_t v)
{
    const auto u = static_cast<std::uint32_t>(v);
    s += static_cast<char>((u >> 24) & 0xFF);
    s += static_cast<char>((u >> 16) & 0xFF);
    s += static_cast<char>((u >> 8) & 0xFF);
    s += static_cast<char>(u & 0xFF);
}

void bpt1Read()
{
    std::string s = "BPT1";
    put32(s, 8);  // order
    put32(s, 0);  // root = node 0 (internal)
    put32(s, 3);  // three nodes
    // node 0: internal, separator "M", children 1 and 2
    s += '\0'; put32(s, -1); put32(s, 1); put32(s, 1); s += 'M'; put32(s, 2); put32(s, 1); put32(s, 2);
    // node 1: leaf "A"->5, "C"->3, next 2
    s += '\1'; put32(s, 2); put32(s, 2);
    put32(s, 1); s += 'A'; put32(s, 1); s += 'C'; put32(s, 5); put32(s, 3);
    // node 2: leaf "M"->9, "M"->4 (2025 order: newest duplicate first), "Z"->1
    s += '\1'; put32(s, -1); put32(s, 3);
    put32(s, 1); s += 'M'; put32(s, 1); s += 'M'; put32(s, 1); s += 'Z'; put32(s, 9); put32(s, 4); put32(s, 1);

    BPlusTree t;
    std::istringstream in(s);
    t.load(in);
    checkTree(t, "BPT1 loaded");
    Oracle o{{Key{'A'}, 5}, {Key{'C'}, 3}, {Key{'M'}, 4}, {Key{'M'}, 9}, {Key{'Z'}, 1}};
    compareAll(t, o, "BPT1 read");
    check(t.erase(Key{'M'}, 4) && t.erase(Key{'M'}, 9), "BPT1 separator keys erase");
}

// Step 2 shape: positions as keys, compared through a stateful, counting
// comparator over an outside table (how the EDU IDX lab uses the tree).
void positionKeys()
{
    std::vector<std::string> names{"C", "A", "E", "B", "D", "A"};
    std::uint64_t calls = 0;
    struct PosLess {
        const std::vector<std::string>* v;
        std::uint64_t* calls;
        bool operator()(std::uint32_t a, std::uint32_t b) const
        {
            ++*calls;
            return (*v)[a] < (*v)[b];
        }
    };
    xindex::BasicBPlusTree<PosLess, std::uint32_t> t(4, PosLess{&names, &calls});
    for (std::uint32_t i = 0; i < names.size(); ++i) t.insert(i, i + 1);
    std::string why;
    check(t.verify(&why), "position keys verify: " + why);
    std::string order;
    std::vector<RecNo> recs;
    for (auto c = t.first(); c.valid(); c.next()) {
        order += names[c.key()];
        recs.push_back(c.value());
    }
    check(order == "AABCDE", "position keys order " + order);
    check(recs == std::vector<RecNo>{2, 6, 4, 1, 5, 3}, "position keys tie-break by recno");
    check(calls > 0, "comparator was called");
    check(t.height() == 2 && t.stats().splits == 1, "order 4 with 6 rows splits once");
    const auto lv = t.levels();
    check(lv.size() == 2 && lv[0].size() == 1 && !lv[0][0].leaf && lv[1].size() == 2, "levels view");
}

// BPTBULK: bottom-up build from sorted input. Every size from empty through
// several levels, at the smallest orders (where min fill bites hardest) and a
// working one. The loaded tree must verify, walk exactly like the oracle, and
// then survive random inserts and erases as a tree grown by insert() does.
void bulkLoads()
{
    for (int order : {4, 5, 6, 7, 16, 64}) {
        for (unsigned n = 0; n <= 700; n += (n < 140 ? 1 : 37)) {
            const std::string ctx = "bulk order " + std::to_string(order) + " n " + std::to_string(n);
            std::vector<std::pair<Key, RecNo>> in;
            Oracle o;
            for (unsigned i = 0; i < n; ++i) {
                in.emplace_back(key(i / 3, 2), i % 3 + 1);   // duplicate keys, recno tie-break
                o.insert(in.back());
            }
            BPlusTree t(order);
            check(t.bulkLoad(in), ctx + ": accepts sorted input");
            checkTree(t, ctx);
            compareAll(t, o, ctx);
            check(t.stats().splits == 0, ctx + ": no splits");
            if (n > 0) probe(t, o, key(n / 6, 2), ctx);
            if (g_fail) return;
            std::mt19937 rng(n * 31u + static_cast<unsigned>(order));
            for (int op = 0; op < 300; ++op) {
                const Key k = key(rng() % (n / 3 + 4), 2);
                const RecNo v = rng() % 4 + 1;
                if (rng() % 2) {
                    check(t.insert(k, v) == o.insert({k, v}).second, ctx + ": insert after bulk");
                } else {
                    check(t.erase(k, v) == (o.erase({k, v}) == 1), ctx + ": erase after bulk");
                }
                checkTree(t, ctx + " op " + std::to_string(op));
                if (g_fail) return;
            }
            compareAll(t, o, ctx + " after edits");
        }
    }

    // Refusals leave the tree exactly as it was.
    BPlusTree t(8);
    for (unsigned i = 0; i < 50; ++i) t.insert(key(i, 2), 1);
    const std::vector<std::pair<Key, RecNo>> unsorted{{key(2, 2), 1}, {key(1, 2), 1}};
    const std::vector<std::pair<Key, RecNo>> dup{{key(1, 2), 1}, {key(1, 2), 1}};
    const std::vector<std::pair<Key, RecNo>> recDesc{{key(1, 2), 2}, {key(1, 2), 1}};
    check(!t.bulkLoad(unsorted), "bulk refuses descending keys");
    check(!t.bulkLoad(dup), "bulk refuses a repeated (key, recno)");
    check(!t.bulkLoad(recDesc), "bulk refuses recnos out of order under one key");
    check(t.size() == 50 && t.contains(key(49, 2), 1), "refused bulk leaves tree unchanged");
    checkTree(t, "after refused bulk");

    // A bulk-loaded tree saves to BPT2 and loads back the same.
    std::vector<std::pair<Key, RecNo>> in;
    for (unsigned i = 0; i < 1000; ++i) in.emplace_back(key(i, 3), i + 1);
    BPlusTree b(16);
    check(b.bulkLoad(in), "bulk 1000");
    std::stringstream ss;
    b.save(ss);
    BPlusTree u(16);
    u.load(ss);
    checkTree(u, "bulk BPT2 reload");
    check(u.size() == 1000 && u.contains(key(999, 3), 1000), "bulk BPT2 reload content");
}

} // namespace

int main()
{
    separatorErase();
    for (int order : {4, 5, 8, 9, 16, 64}) {
        for (unsigned seed : {1u, 2u, 3u}) {
            randomRun(order, seed, 6000, 300, 40);
            if (g_fail) break;
        }
    }
    randomRun(8, 99, 4000, 3, 5000);  // few distinct keys: long duplicate runs
    roundTrip();
    bpt1Read();
    positionKeys();
    bulkLoads();
    if (g_fail) {
        std::fprintf(stderr, "test_bptree_oracle: %d failure(s)\n", g_fail);
        return 1;
    }
    std::printf("test_bptree_oracle: PASS\n");
    return 0;
}
