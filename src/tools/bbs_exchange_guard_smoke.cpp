// @dottalk.file v1
// subsystem: bbs
// layer: test
// owns: the AIF-176 exchange-guard smoke
// project: project.bbs.cooperation
// lane: AIF-176
// owner: member.derald
// status: supported
//
// AIF-176 Phase-0 G: drive a thread past the exchange cap and assert the engine
// closes it. Runs against a throwaway BBS store in the temp directory, never the
// live data root, so it is safe to run while dottalk_bbsd is serving.
//
// What it proves, in order:
//   1. board.games is seeded by ensure_bbs_tables.
//   2. Under the cap a reply lands and the thread stays open (NEGATIVE CONTROL:
//      a guard that fires early would fail here, not pass).
//   3. The post that reaches the cap lands, the engine appends one KIND=4 system
//      post, and the thread is STATE=2.
//   4. The next reply is refused, and the refusal says why.
//   5. A thread closed by BBS CLOSE also refuses replies (STATE=2 is enforced,
//      not just a label).
//   6. A body longer than SYSPOST.BODY is refused rather than cut off.
// Prints exactly one verdict line. Exit 0 = PASS, 1 = FAIL.

#include "bbs/bbs_store.hpp"

#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <string>
#include <system_error>
#include <vector>

namespace fs = std::filesystem;
using namespace dottalk::bbs;

namespace {

int g_fail = 0;
void check(bool ok, const std::string& what) {
    if (!ok) { ++g_fail; std::cout << "BBS-EXCHANGE-GUARD FAIL: " << what << "\n"; }
}

bool thread_view(const std::string& dir, std::uint64_t tid, Thread& t, std::vector<Post>& posts) {
    std::vector<Thread> th; std::string err;
    if (!read_board(dir, "board.games", tid, 0, th, posts, err)) return false;
    for (const auto& x : th) if (x.id == tid) { t = x; return true; }
    return false;
}

}  // namespace

int main() {
#if defined(_WIN32)
    _putenv_s("DOTTALK_BBS_EXCHANGE_CAP", "4");
#else
    setenv("DOTTALK_BBS_EXCHANGE_CAP", "4", 1);
#endif
    const fs::path root = fs::temp_directory_path() / ("bbs_exchange_guard_smoke_" + std::to_string(std::rand()));
    std::error_code ec;
    fs::remove_all(root, ec);
    fs::create_directories(root, ec);
    const std::string dir = root.string();
    std::string err;

    check(ensure_bbs_tables(dir, err), "ensure_bbs_tables: " + err);
    std::vector<Board> boards;
    check(list_boards(dir, boards, err), "list_boards: " + err);
    bool has_games = false;
    for (const auto& b : boards) if (b.bkey == "board.games") has_games = true;
    check(has_games, "board.games is not seeded");

    // Thread A: walk it to the cap of 4.
    std::uint64_t p1 = 0, p = 0;
    check(post_new(dir, "board.games", "hangman smoke-a", "START", 7, 2, p1, err), "post_new A: " + err);
    Thread t{}; std::vector<Post> posts;
    check(thread_view(dir, 1, t, posts), "read thread A");
    const std::uint64_t ta = t.id;

    check(reply_to(dir, p1, "move 2", 8, 2, p, err), "reply 2 under cap: " + err);
    check(reply_to(dir, p1, "move 3", 7, 2, p, err), "reply 3 under cap: " + err);
    check(thread_view(dir, ta, t, posts) && t.state != 2 && posts.size() == 3,
          "NEGATIVE CONTROL: thread closed or miscounted before the cap");

    check(reply_to(dir, p1, "move 4", 8, 2, p, err), "reply 4 (reaches cap) should land: " + err);
    check(thread_view(dir, ta, t, posts), "re-read thread A");
    check(posts.size() == 5, "expected 4 posts + 1 system post, got " + std::to_string(posts.size()));
    check(!posts.empty() && posts.back().kind == 4 && posts.back().author_id == 0,
          "last post is not the engine's KIND=4 system post");
    check(t.state == 2, "thread A not closed after reaching the cap");

    err.clear();
    const bool refused = !reply_to(dir, p1, "move 5", 7, 2, p, err);
    check(refused, "reply past the cap was accepted");
    check(err.find("closed") != std::string::npos, "refusal does not say the thread is closed: " + err);

    // Thread B: closed by hand, then a reply must be refused.
    std::uint64_t q1 = 0; err.clear();
    check(post_new(dir, "board.games", "hangman smoke-b", "START", 7, 2, q1, err), "post_new B: " + err);
    std::vector<Thread> th; std::vector<Post> all;
    check(read_board(dir, "board.games", std::nullopt, 0, th, all, err), "read board");
    std::uint64_t tb = 0;
    for (const auto& x : th) if (x.subject == "hangman smoke-b") tb = x.id;
    check(close_thread(dir, tb, err), "close_thread B: " + err);
    err.clear();
    check(!reply_to(dir, q1, "after close", 8, 2, p, err), "reply to a CLOSEd thread was accepted");

    // 6. An over-length body is refused, not silently truncated.
    err.clear();
    check(!post_new(dir, "board.games", "too long", std::string(241, 'x'), 7, 2, p, err) &&
          err.find("limit") != std::string::npos, "a 241-byte body was not refused: " + err);

    fs::remove_all(root, ec);
    if (g_fail == 0) { std::cout << "BBS-EXCHANGE-GUARD: PASS (cap=4, 6 groups, 0 failures)\n"; return 0; }
    std::cout << "BBS-EXCHANGE-GUARD: FAIL (" << g_fail << " failure(s))\n";
    return 1;
}
