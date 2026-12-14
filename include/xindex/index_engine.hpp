// @dottalk.file v1
// subsystem: xindex
// layer: header
// owns: the session index-engine setting (SET INDEXENGINE TO SORTED|BPTREE)
// project: project.x64base.runtime
// lane:
// owner: member.derald
// status: candidate

#pragma once

#include <atomic>
#include <cctype>
#include <cstdlib>
#include <string>

// SET INDEXENGINE -- which in-memory structure maintains an index's ORDER for
// the session (B+tree reuse step 3, ruling B-i, owner card 2026-12-13).
//
//   SORTED  (default) the sorted permutation searched by binary search. This is
//           what CNX has always done; nothing changes for anyone who does not
//           ask for the tree.
//   BPTREE  a session B+tree (include/xindex/bptree.hpp) per tag, so an edit
//           costs O(log n) instead of an O(n) vector copy.
//
// WHAT THIS IS NOT. It is not a file format: the CNX container still holds a
// RUN1 permutation, and a save writes the tree's leaves out as exactly that.
// WHERE IT IS RECORDED (ruling B-j, 2026-12-14): a DTSCHEMA 4 posture writes
// `engine=` on every CNX AREA line, and WORKSPACE LOAD pins that area to it
// (IndexManager::pinCnxEngine). A pinned area ignores this session setting.
//
// The setting is read when an order is ATTACHED (open, tag select), not on
// every call, so one session can time the same table both ways.
//
// Scope today: CNX. Native CDX-V64 and LMDB keep their own structures.
namespace xindex::engine {

enum class IndexEngine { Sorted, Bptree };

// DOTTALK_INDEX_ENGINE=BPTREE at startup sets the initial value, so a whole
// regression suite can be run under the tree without editing any script (the
// same move DOTTALK_INDEX_TXN makes for SET INDEXTXN). Anything else, or
// unset, starts SORTED. SET INDEXENGINE still changes it at runtime.
inline IndexEngine startup_engine_() noexcept
{
    const char* v = std::getenv("DOTTALK_INDEX_ENGINE");
    if (!v) return IndexEngine::Sorted;
    std::string u(v);
    for (char& c : u) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return u == "BPTREE" ? IndexEngine::Bptree : IndexEngine::Sorted;
}

inline std::atomic<IndexEngine>& session_engine_slot_() noexcept
{
    static std::atomic<IndexEngine> slot{startup_engine_()};
    return slot;
}

inline IndexEngine get() noexcept { return session_engine_slot_().load(); }
inline void set(IndexEngine e) noexcept { session_engine_slot_().store(e); }

inline const char* name(IndexEngine e) noexcept
{
    return e == IndexEngine::Bptree ? "BPTREE" : "SORTED";
}

// Session B+tree order for index maintenance. Not user-tunable yet: the IDX lab
// (SORT BPTREE ORDER n) is where order is taught and measured.
inline constexpr int kSessionTreeOrder = 64;

} // namespace xindex::engine
